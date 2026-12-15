# Building

Linux is the primary target; Windows 10 1607+ x64 is supported with clang-cl
(see section 9). The rest of this document describes the Linux build.

The build is CMake-based and has been built with GCC 11 on Ubuntu 20.04 and with
newer GCC on current distributions. Clang works too. You need CMake 3.25 or
newer; Ninja is optional (without it, drop `-G Ninja` and CMake uses Makefiles).

## 1. Dependencies

Ubuntu/Debian package names (JUCE 8's list; skip what is already installed):

```sh
sudo apt update
sudo apt install build-essential git ninja-build pkg-config \
    libasound2-dev libjack-jackd2-dev ladspa-sdk libcurl4-openssl-dev \
    libfreetype-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
    libxrandr-dev libxrender-dev \
    libwebkit2gtk-4.1-dev \
    libglu1-mesa-dev mesa-common-dev
```

On older distributions use `libwebkit2gtk-4.0-dev` and `libfreetype6-dev`
instead; JUCE 8 falls back to WebKit 4.0 when 4.1 is absent. The WebKit packages
are only needed for the JUCE editor, not for the raw VST3 or the tests.

## 2. Submodules

The VST3 SDK, JUCE and `clap-juce-extensions` are pinned Git submodules under
`third_party/`. Initialize them recursively before configuring:

```sh
git submodule update --init --recursive
```

Pinned revisions:
- `third_party/vst3sdk` — `3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96`
- `third_party/JUCE` — `91ad83ae34a81e0833b1a2b0866f54846370ae53` (8.0.15)
- `third_party/clap-juce-extensions` — `55525c9858d4b25687be7759a5e0f70eccef218e`

No network access is needed after the submodules are initialized.

## 3. Configure and build

Full build (raw VST3, JUCE VST3/CLAP/Standalone and the tests):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)" -- -k 0
```

Pick a compiler explicitly if the default is not the one you want:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_COMPILER=gcc-11 -DCMAKE_CXX_COMPILER=g++-11
```

`-- -k 0` keeps Ninja going after an error so one build reports all of them
(with Makefiles use `-- -k`). If you change compiler later, delete `build/`
first: CMake caches the compiler.

Useful options:

| Option | Effect |
|---|---|
| `-DINFEKT_JUCE=OFF` | raw VST3, tests and the validator target only — no JUCE, no editor |
| `-DINFEKT_CLAP=OFF` | JUCE VST3 and Standalone, without CLAP |
| `-DINFEKT_JUCE_DIR=/path/to/JUCE` | override the JUCE submodule path |
| `-DINFEKT_CLAP_EXT_DIR=/path/to/clap-juce-extensions` | override the clap-juce-extensions submodule path |

On Linux/ELF, the shared modules are linked with version scripts:
`resources/vst3.map` exports only `GetPluginFactory`, `ModuleEntry` and
`ModuleExit`; `resources/clap.map` exports only `clap_entry`. Engine, JUCE and
parser symbols stay local. The raw VST3 target and the JUCE VST3/CLAP targets
use the same maps.

The Linux plugin modules, CLAP and Standalone also link `libstdc++` and
`libgcc_s` statically (`-static-libstdc++ -static-libgcc`) when the compiler
supports it. This avoids requiring the build host's newer C++ runtime on the
target machine. Verify with `ldd` after building: the plugin module should not
list `libstdc++.so` or `libgcc_s.so`.

## 4. Outputs

```text
build/VST3/Release/InfeKt-FM1.vst3
build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3
build/infekt-fm1-juce_artefacts/Release/CLAP/InfeKt-FM1.clap
build/infekt-fm1-juce_artefacts/Release/Standalone/InfeKt-FM1
```

Building a single target is faster while iterating:

```sh
cmake --build build --target infekt-fm1              # raw VST3
cmake --build build --target infekt-fm1-juce_VST3    # JUCE VST3
cmake --build build --target infekt_resampler_test   # one test binary
```

## 5. Tests

The tests are plain binaries; there is no CTest registration, so run them
directly:

```sh
for t in render state state_extension ab_plugin midi patch factory_render \
         factory_plugin voices input multi_instance concurrent_instance host_path allocation \
         events resampler robustness; do
    echo "== infekt_${t}_test"
    ./build/infekt_${t}_test || echo "FAILED: $t"
done
```

The oracle harness renders the plugin engine and the read-only upstream 1.26
engine from the same scenarios and compares raw float samples:

```sh
tests/oracle/run_oracle.sh
```

The multi-instance tests also run under ThreadSanitizer with
`tests/oracle/run_tsan.sh`.

With the JUCE build there is also a processor test that instantiates the plugin,
runs audio through it and renders the editor:

```sh
./build/infekt-juce-processor-test_artefacts/Release/infekt-juce-processor-test
```

It uses isolated temporary config/data directories, so the real
`settings.json` and `Patches` are not touched. Besides render parity and the
state round-trip, it covers the settings schema/defaults/unknown-key
preservation, the flat and tactile GUIs in both colorways, resampling default
seeding and Off/Low state restore, UI zoom session memory and `SAVE DEFAULTS`,
the patch browser's single-click load and USER folder navigation, bank
split/import and collision naming, and the raw-bytes warning gate. It writes PNG
snapshots of every editor page (including RAW BYTES), three scales, the flat and
tactile appearances, the raw warning and the patch browser to
`/tmp/infekt-gui/`. They can be compared with the HTML mockups by opening
`mockup/index.html`, `mockup/index-alt-cobalt.html` or
`mockup/index-alt-red.html` in a browser.

There is also a tiny host that instantiates the processor and opens the editor
without a DAW or an audio device:

```sh
./build/infekt-tinyhost_artefacts/Release/infekt-tinyhost --show
```

It can render a page to a PNG headlessly as well (`--page` is 0–4, `--scale`
is the UI zoom, `--raw` exposes the hidden RAW BYTES page, and `--browser`
opens the patch browser):

```sh
./build/infekt-tinyhost_artefacts/Release/infekt-tinyhost --out /tmp/ui.png \
  --scale 1.35 --gui flat --colorway cobalt --page 0
```

The `screenshots/` set is 150% renders of the tactile Cobalt and tactile Virus
Red skins and the flat Cobalt and Virus Red skins, made with `--scale 1.5`
(`--browser` for the patch-browser shot).

## 6. Validate the VST3 builds

```sh
./build/bin/Release/validator build/VST3/Release/InfeKt-FM1.vst3
./build/bin/Release/validator build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3
```

Both should pass 47/47 tests.

## 7. Install and try

```sh
./build/infekt-fm1-juce_artefacts/Release/Standalone/InfeKt-FM1

mkdir -p ~/.vst3 ~/.clap
cp -r build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3 ~/.vst3/
cp build/infekt-fm1-juce_artefacts/Release/CLAP/InfeKt-FM1.clap ~/.clap/
```

The raw SDK build does not create a link in `~/.vst3`; install the built bundle
yourself if you want the host to find it.

## 8. Things to check by hand

- The engine runs at 44.1 kHz with resampling on; `RESAMPLING` is on the
  ARP / SETTINGS page under ENGINE. At a 48 kHz host the status line reads
  ENGINE 44.1 kHz / HOST 48 kHz and the reported latency is 216 frames with the
  default (High) converter, 128 with resampling off.
- The reverb's length and colour are the same in a 48 kHz session as at
  44.1 kHz while resampling is on. With it off, the reverb runs fast — that is
  the documented behaviour, not a fault (see the manual).
- A fast passage of short notes does not drop notes, whatever the host buffer
  size.
- A MIDI CC mapped to a patch byte (for example CC 40 to cutoff) moves the
  control and is saved with the project.
- A project state saved before resampling existed loads with resampling off.

## 9. Windows 10 1607+ x64

The Windows build targets Windows 10 1607 x64 (JUCE 8's deployment target) and
runs on Windows 10 and 11. It is built with **clang-cl, not MSVC**: the engine
uses GNU attributes/builtins and `restrict`, which clang-cl accepts and MSVC
does not. The modules use the static CRT (`/MT`), so no VC++ redistributable is
required on the target machine.

Prerequisites:

- Visual Studio 2022 Build Tools with the Desktop C++ workload.
- LLVM/clang-cl (the VS "C++ Clang tools for Windows" component or the LLVM
  installer).
- CMake 3.25+, Ninja.
- Initialized submodules (`git submodule update --init --recursive`).

From an x64 Developer Command Prompt:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release ^
      -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
cmake --build build -j
cmake --build build --target infekt-fm1 infekt-fm1-juce_All infekt-fm1-juce_CLAP validator
```

Outputs:

```text
build/VST3/Release/InfeKt-FM1.vst3
build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3
build/infekt-fm1-juce_artefacts/Release/CLAP/InfeKt-FM1.clap
build/infekt-fm1-juce_artefacts/Release/Standalone/InfeKt-FM1.exe
```

Tests and validation (PowerShell, from the repository root):

```powershell
foreach ($t in @('render','state','state_extension','ab_plugin','midi','patch',
                 'factory_render','factory_plugin','voices','input','multi_instance',
                 'concurrent_instance','host_path','allocation','events','resampler',
                 'robustness')) {
    & ".\build\infekt_${t}_test.exe"
}
.\build\infekt-juce-processor-test_artefacts\Release\infekt-juce-processor-test.exe
.\build\bin\Release\validator.exe .\build\VST3\Release\InfeKt-FM1.vst3
.\build\bin\Release\validator.exe .\build\infekt-fm1-juce_artefacts\Release\VST3\InfeKt-FM1.vst3
```

The target is set in `CMakeLists.txt` with `_WIN32_WINNT=0x0A00`,
`WINVER=0x0A00` and `NTDDI_VERSION=0x0A000002` (1607), and
`CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` (`/MT`). The engine keeps
`-ffp-contract=off` through `/clang:-ffp-contract=off`, because clang-cl
ignores the plain flag and would otherwise keep FMA contraction on.

The Windows editor and test paths use the platform's temporary directory; the
settings live in `%APPDATA%\InfeKt-FM1\settings.json` and the patches in
`%APPDATA%\InfeKt-FM1\Patches` (JUCE's `userApplicationDataDirectory`).

CI runs the same build and tests on `windows-2022` (Windows Server 2022, the
Windows 10 21H2 kernel) in `.github/workflows/windows-ci.yml`. That runner is
not a real Windows 10 1607 machine; a smoke test on the target machine is still
needed. The packaged `.vst3`/`.clap`/`.exe` are uploaded as a CI artifact.

The CI also audits the DLL export tables: the raw and JUCE VST3 DLLs must expose
only `GetPluginFactory`, `InitDll` and `ExitDll`, and the CLAP DLL only
`clap_entry`. This is the Windows equivalent of the Linux
`resources/vst3.map` and `resources/clap.map` version scripts.
