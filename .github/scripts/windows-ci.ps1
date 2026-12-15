# SPDX-License-Identifier: AGPL-3.0-only
# Build and test the Windows 10 1607+ x64 target with clang-cl.
$ErrorActionPreference = 'Stop'
$repoRoot = (Get-Location).Path

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "vswhere not found at $vswhere" }
$vsPath = & $vswhere -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -property installationPath | Select-Object -First 1
if (-not $vsPath) { throw 'Visual Studio with the C++ workload not found' }
$vsPath = $vsPath.Trim()

Import-Module (Join-Path $vsPath 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation `
    -DevCmdArguments '-arch=x64 -host_arch=x64'
Set-Location $repoRoot

if (-not (Get-Command clang-cl -ErrorAction SilentlyContinue)) {
    $llvmCandidates = @(
        (Join-Path $vsPath 'VC\Tools\Llvm\x64\bin'),
        "${env:ProgramFiles}\LLVM\bin"
    )
    foreach ($dir in $llvmCandidates) {
        if (Test-Path (Join-Path $dir 'clang-cl.exe')) {
            $env:PATH = "$dir;$env:PATH"
            break
        }
    }
    if (-not (Get-Command clang-cl -ErrorAction SilentlyContinue)) {
        throw 'clang-cl not found (install the LLVM/clang-cl tools)'
    }
}
if (-not (Get-Command ninja -ErrorAction SilentlyContinue)) { throw 'ninja not found' }

Write-Host '== tools'
clang-cl --version
cmake --version
ninja --version

$jobs = [Environment]::ProcessorCount

Write-Host '== configure (Windows 10 1607 x64, clang-cl, static CRT)'
& cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== build'
& cmake --build build -j $jobs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== build deliverables'
& cmake --build build --target infekt-fm1 infekt-fm1-juce_All infekt-fm1-juce_CLAP validator -j $jobs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$tests = @(
    'render', 'state', 'state_extension', 'ab_plugin', 'midi', 'patch',
    'factory_render', 'factory_plugin', 'voices', 'input', 'multi_instance',
    'concurrent_instance', 'host_path', 'allocation', 'events', 'resampler',
    'robustness'
)
foreach ($t in $tests) {
    Write-Host "== infekt_${t}_test"
    & ".\build\infekt_${t}_test.exe"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host '== infekt-juce-processor-test'
& '.\build\infekt-juce-processor-test_artefacts\Release\infekt-juce-processor-test.exe'
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$validator = @(
    '.\build\bin\Release\validator.exe',
    '.\build\bin\validator.exe'
) | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $validator) { throw 'validator.exe not found' }

Write-Host '== validator (raw VST3)'
& $validator '.\build\VST3\Release\InfeKt-FM1.vst3'
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host '== validator (JUCE VST3)'
& $validator '.\build\infekt-fm1-juce_artefacts\Release\VST3\InfeKt-FM1.vst3'
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# The Linux job's nm-based audit; the source-level half is portable.
Write-Host '== static audit (source)'
$bad = Select-String -Path (Join-Path $PWD 'src\engine\*') `
    -Pattern '^\s*static\s+(volatile\s+)?(float|double|int|unsigned|uint[0-9]+_t|int[0-9]+_t)\s+(blepx_k|rv_bpm|sy_xclk_ul|sy_fx_why|sy_fx_wakes|hyb_rv_why)\b'
if ($bad) {
    $bad | ForEach-Object { Write-Host $_.ToString() }
    exit 1
}

# Win10 import audit: print the imported DLLs and PE versions so an accidental
# newer API set is visible in the job log.
$vst3Bundle = 'build\infekt-fm1-juce_artefacts\Release\VST3\InfeKt-FM1.vst3'
$vst3 = $null
if (Test-Path $vst3Bundle) {
    $vst3 = Get-ChildItem $vst3Bundle -Recurse -File |
        Where-Object { $_.Name -like '*.vst3' } | Select-Object -First 1
}
if ($vst3 -and (Get-Command dumpbin -ErrorAction SilentlyContinue)) {
    Write-Host "== imports: $($vst3.FullName)"
    & dumpbin /imports $vst3.FullName | Select-String -Pattern '\.dll' |
        ForEach-Object { $_.Line.Trim() } | Sort-Object -Unique
    Write-Host '== PE versions'
    & dumpbin /headers $vst3.FullName |
        Select-String 'operating system version|subsystem version'
}

# Export-table audit: the Windows DLLs must expose only the host entry points,
# matching what the Linux version scripts pin (GetPluginFactory/ModuleEntry/
# ModuleExit and clap_entry).  On Windows the VST3 module entry points are
# InitDll/ExitDll instead of ModuleEntry/ModuleExit; nothing else is allowed.
function Get-Exports([string] $path) {
    $reader = Get-Command llvm-readobj -ErrorAction SilentlyContinue
    if ($reader) {
        $lines = @(& $reader.Source --coff-exports $path)
        foreach ($line in $lines) {
            $m = [regex]::Match($line, '^\s*Name:\s*(\S+)\s*$')
            if ($m.Success) { $m.Groups[1].Value }
        }
        return
    }
    $dumpbin = Get-Command dumpbin -ErrorAction SilentlyContinue
    if (-not $dumpbin) { throw 'neither llvm-readobj nor dumpbin found' }
    $lines = @(& $dumpbin.Source /nologo /exports $path)
    foreach ($line in $lines) {
        $m = [regex]::Match($line, '^\s*\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)\s*$')
        if ($m.Success) { $m.Groups[1].Value }
    }
}

function Find-PluginDll([string] $label, [string] $path) {
    if (-not (Test-Path -LiteralPath $path)) { throw "$label not found at $path" }
    $item = Get-Item -LiteralPath $path
    if (-not $item.PSIsContainer) {
        Write-Host "== $label file: $($item.FullName)"
        return $item
    }
    $dll = Get-ChildItem -LiteralPath $path -Recurse -File -Force |
        Where-Object { $_.Extension -ieq '.vst3' } | Select-Object -First 1
    if (-not $dll) { throw "${label}: no .vst3 DLL under $path" }
    Write-Host "== $label file: $($dll.FullName)"
    return $dll
}

function Assert-Exports([string] $label, $file, [string[]] $expected) {
    if (-not $file) { throw "$label DLL not found" }
    $actual = @(Get-Exports $file.FullName | Sort-Object -Unique)
    Write-Host "== exports ($label): $($actual -join ', ')"
    $unexpected = @($actual | Where-Object { $_ -notin $expected })
    $missing = @($expected | Where-Object { $_ -notin $actual })
    if ($unexpected.Count -gt 0) {
        throw "$label has unexpected exports: $($unexpected -join ', ')"
    }
    if ($missing.Count -gt 0) {
        throw "$label is missing exports: $($missing -join ', ')"
    }
}

if ((Get-Command llvm-readobj -ErrorAction SilentlyContinue) -or (Get-Command dumpbin -ErrorAction SilentlyContinue)) {
    $rawVst3 = Find-PluginDll 'raw VST3' 'build\VST3\Release\InfeKt-FM1.vst3'
    $juceVst3 = Find-PluginDll 'JUCE VST3' 'build\infekt-fm1-juce_artefacts\Release\VST3\InfeKt-FM1.vst3'
    $clap = Find-PluginDll 'CLAP' 'build\infekt-fm1-juce_artefacts\Release\CLAP\InfeKt-FM1.clap'
    Assert-Exports 'raw VST3' $rawVst3 @('GetPluginFactory', 'InitDll', 'ExitDll')
    Assert-Exports 'JUCE VST3' $juceVst3 @('GetPluginFactory', 'InitDll', 'ExitDll')
    Assert-Exports 'CLAP' $clap @('clap_entry')
} else {
    Write-Warning 'neither llvm-readobj nor dumpbin found; skipping the export audit'
}

$distRoot = Join-Path $PWD 'dist'
$dist = Join-Path $distRoot 'InfeKt-FM1'
if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
New-Item -ItemType Directory -Force -Path $dist | Out-Null
Copy-Item -Recurse -Force 'build\infekt-fm1-juce_artefacts\Release\VST3\InfeKt-FM1.vst3' $dist
Copy-Item -Force 'build\infekt-fm1-juce_artefacts\Release\CLAP\InfeKt-FM1.clap' $dist
Copy-Item -Force 'build\infekt-fm1-juce_artefacts\Release\Standalone\InfeKt-FM1.exe' $dist
Compress-Archive -Path $dist `
    -DestinationPath (Join-Path $distRoot 'InfeKt-FM1-windows-x64.zip') -Force
Write-Host '== packaged dist\InfeKt-FM1-windows-x64.zip'
