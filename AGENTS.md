# AGENTS.md

Contributor and coding-agent guide for the InfeKt-FM1 plugin repository. The
player-facing documentation is in [MANUAL.md](MANUAL.md); provenance and
licences are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and the
`LICENSE*` files.

## Project layout

| Path | Purpose |
|---|---|
| `src/engine/` | Per-instance C99 InfeKt-FM1 1.26.0 engine (oscillators, filters, envelopes, LFOs, matrix, arp, effects, reverb/shimmer). GPL-3.0-only, not AGPL. |
| `src/host/` | `EngineHost`: owns one `sy_synth`, resampler, patch/param/MIDI queues, host-BPM adapter, look-ahead limiter and output meter. Framework-independent C++17. |
| `src/patch/` | 256-byte patch model, shimmer extension, `.syx` parse/write, factory-bank loader and embedded bank data, version-1 project-state codec. |
| `src/plugin/` | Generated parameter metadata (`param_meta.h`) and `init_patch.h` (init patch, from upstream). |
| `src/juce/` | JUCE `AudioProcessor` wrapper (`PluginProcessor.*`): VST3/CLAP/Standalone target, APVTS parameters, state save/load, latency reporting. |
| `src/gui/` | JUCE editor: generated layout tables, `LayoutEngine`, controls, panels, meters, patch browser, bank import, settings, theme/LookAndFeel. |
| `tests/` | Plain-binaries unit/integration tests, JUCE processor test, and `tests/oracle/` upstream comparison/sanitizer/benchmark tooling. |
| `tools/` | Generators for `ui_layout.h`, `param_meta.h`, `factory_data.cpp`, parameter/layout source data, and the `tinyhost` screenshot utility. |
| `resources/` | UI layout JSON, factory banks, Manrope fonts, ELF export version scripts. |
| `.github/` | Linux (Ubuntu 20.04 container) and Windows 10 1607 clang-cl CI scripts/workflows. Manual `workflow_dispatch` only. |

## Architecture and invariants

### Engine (`src/engine/`)

- Portable C99, single-precision float, no heap allocation and no libm in the
  render path. `SY_BLOCK` is 128 frames.
- The sources are the upstream 1.26.0 engine from
  `https://github.com/j0kerpack/InfeKt-FM1` (commit
  `2b777c51f5ad9d3e492b02414d5b18299b7b9b5c`), with one structural change:
  mutable file-scope/function-local state was moved into the per-instance
  `sy_synth` and entry points take that instance explicitly. The FM-1 app layer
  (sequencer, drum machine, pattern launcher, panel UI, patch manager) is not
  included.
- **Do not introduce mutable statics** in the engine. Any number of plugin
  instances must share nothing mutable. `tests/oracle/audit_statics.sh` checks
  `libinfekt_engine.a` for mutable `.data`/`.bss`/common symbols and known
  forbidden statics.
- Engine arithmetic and tables must stay compatible with the 1.26 oracle
  (`tests/oracle/run_oracle.sh`). Do not change DSP, tables or floating-point
  behaviour unless you deliberately update and verify the oracle baseline.
- Plugin runtime options: `OSC CLEAN`, `REV FULL`, `FILT SMOOTH`, `MAX VOICES`;
  the plugin sets `sy_synth.opt = 0` (no reference two-block note latency).
- Build definitions (`CMakeLists.txt`): `HYB_RV_BITS=32`, `SY_MAX_VOICES=128`,
  `SY_DELAY_FRAMES=32768`, `SY_UNI_CAP`. Determinism flags:
  `-ffp-contract=off -fno-fast-math -fno-math-errno -fno-strict-aliasing` for
  the engine (the oracle targets use the public flags plus `-fno-math-errno`
  without `-fno-strict-aliasing`); on clang-cl pass them through
  `/clang:-ffp-contract=off` and `/clang:-fno-fast-math`.

### Host (`src/host/`)

- `EngineHost` allocates the engine and resampler kernels in `prepare()`;
  `process()` must not allocate, lock, or do file I/O. Patch bytes, shimmer
  values/routes, engine switches and host tempo cross threads through atomics
  and are applied by the audio thread.
- The engine runs at 44.1 kHz with a selectable sinc resampler
  (`ResamplerMode` 0 Off, 1 Low, 2 Medium, 3 High; default High). At 44.1 kHz
  no conversion happens; with resampling Off the engine runs at the host rate
  (so reverb/shimmer timing changes by design).
- Reported latency includes one engine block plus resampler look-ahead, and the
  limiter look-ahead only while `LIMITER` is on (on-demand PDC).
- External MIDI is queued lock-free; host events that overflow the engine queue
  are drained from an audio-thread-only overflow buffer. Non-critical events
  may be dropped; note-offs/panic-style events are preserved.
- MIDI controllers 0..119 write patch bytes; controller 7 (`PART VOL`) is
  deliberately ignored (byte 7 is preserved opaque data, part volume stays at
  unity). `controllerEdits()` lets the GUI mirror CC changes.
- Output meter is passive, measured at host rate after the resampler and
  limiter; peak/level/hold/clip are published via atomics. No hard clipping in
  the signal path; the optional look-ahead limiter is at the very end before
  the meter.

### Patch and state (`src/patch/`)

- Canonical patch: 256 bytes plus shimmer extension (8 values, 12 route bytes,
  `wGlide`). Parsing supports single/multi `.syx` dumps and raw patches;
  preserve all 256 bytes exactly, including unnamed/opaque bytes, on round trips.
- `PatchFile::parse` accepts `.syx` or raw concatenated 256-byte patches;
  `writeSingle`/`writeBank` export classic dumps (with optional extension
  frame). `FactoryBank` validates 128 unique programs and checksums; factory A/B
  are embedded read-only data.
- `PatchStateCodec` is pre-stable version 1 (`magic "IFM1"`). The layout may
  gain globals by appending; keep the minimum-size decode path and legacy
  global defaults (`{0,0,0,32,0,0,0}` for reverbFull, oscClean,
  filterSmooth, maxVoices, resampling, hostBpm, limiter). Decode masks patch
  bytes and shimmer values to 7 bits and clamps routes. Do not break old state
  loading.

### JUCE processor and settings (`src/juce/`, `src/gui/AppSettings.*`)

- APVTS IDs: `p000`..`p255` (patch bytes), `s0`..`s7` (shimmer), `wglide`,
  `r0`..`r11` (shimmer routes), plus `reverbFull`, `oscClean`, `filterSmooth`,
  `limiter`, `maxVoices`, `resampler`, `hostBpm`, `bypass`. Limiter, resampler
  and host BPM sync are non-automatable. Parameter changes and MIDI CC edits
  are mirrored into the patch/state.
- One processor instance owns one `EngineHost` and one factory bank; no shared
  mutable state between plugin instances.
- Settings live in `settings.json` under the per-platform config directory
  (`~/.config/InfeKt-FM1/` via `XDG_CONFIG_HOME` on Linux, `%APPDATA%`/
  user application data on Windows, `Application Support` on macOS). User
  patches live under the matching data directory in `Patches/`
  (`~/.local/share/InfeKt-FM1/Patches` on Linux).
- Defaults: `uiScale: "auto"`, `gui: "tactile"`, `chrome: "frameless-cards"`,
  `colorway: "cobalt"`, `showRawPatchBytes: false`, `resamplerDefault: 3`,
  `reverbFullDefault: true`, `oscCleanDefault: true`,
  `filterSmoothDefault: true`, `limiterDefault: false`.
- Writes preserve unknown keys, replace known keys, and are atomic. Missing or
  invalid values fall back to defaults in memory; an unreadable file is left
  untouched. `ensureSettingsFile()` runs on first editor open, never from the
  processor constructor or plugin scan. Tests use `setPathsForTesting()` to
  isolate config/data directories.

### GUI and theme (`src/gui/`)

- Fixed 1120x620 canvas, scaled as a whole; zoom is session-global (`auto` or
  percent). Five pages come from `resources/ui/layout.json`: OSC / FILTER,
  LFO / MATRIX, EFFECTS, ARP / SETTINGS, and RAW BYTES. RAW BYTES is hidden by
  default and requires the warning gate (`showRawPatchBytes`); page index 4 is
  unreachable until confirmed.
- Layout tables in `src/gui/ui_layout.h` are generated from
  `resources/ui/layout.json` by `tools/gen_ui_layout.py` (validated against
  `tools/params.json`); `LayoutEngine.cpp` performs the shared rectangle
  arithmetic. Never hand-edit `ui_layout.h`; edit the JSON and regenerate.
- `ui_layout.h` also contains a legacy generated `namespace theme`; only the
  fixed `meter*` colours are consumed (by `Theme.cpp`). The rest are dead
  duplicates of the old flat palette—do not rely on them, and do not delete the
  block without updating the generator and checking references.
- Runtime appearance is built in C++ in `src/gui/Theme.cpp`, no theme JSON
  files. `Palette` (~50 tokens), `SectionChrome` presets (`quiet-frames`,
  `frameless-cards`, `hairlines`), `Skin` (`flat`/`tactile`), `ModalStyle` and
  `ModalTheme`; fixed semantic meter colours are skin/colorway-independent.
  `resolveAppearance()` defaults to tactile / frameless-cards / cobalt.
  Flat colorways are cobalt and virus-red; tactile uses a neutral charcoal
  ramp with the colorway applied only to accents/LED/selection and category
  colours mapped to the accent.
- `activeAppearance()` is global storage shared by custom painters via
  `palette()`/`modalTheme()`/`isTactileSkin()`, while `InfektLookAndFeel` holds
  its own `Appearance` copy. The editor updates both on open and appearance
  change; keep them in sync. Hand-authored `InfektLookAndFeel.h` is the runtime
  LAF; custom-paint code still contains hand-tuned tactile/style constants and
  overlays (not all colours are Palette tokens). Preserve exact existing theme
  values when refactoring; the snapshot matrix in `tests/juce_processor_test.cpp`
  covers the flat/tactile and cobalt/virus-red combinations.
- Custom paint lives mainly in `Controls.cpp` (controls, picker overlays,
  envelope editor, filter response/routing/scope drawing), `Panels.cpp`,
  `Meters.cpp`, `PatchBrowser.cpp` and `InfektEditor.cpp`. `FilterResponse.*`
  computes ideal filter-response curves from the engine laws; `BankImport.*`
  handles multi-patch `.syx` import into user folders; `ParamFormat.*` formats
  parameter values.
- Generated layout/theme tables must stay in sync with `tools/gen_ui_layout.py`;
  palette edits belong in `src/gui/Theme.cpp` (and mirrored where tests/docs
  require).

### Generated files (never hand-edit)

| Generated file | Source | Regenerate/verify |
|---|---|---|
| `src/gui/ui_layout.h` | `resources/ui/layout.json` + `tools/params.json` | `python3 tools/gen_ui_layout.py` |
| `src/plugin/param_meta.h` | `tools/params.json` + `src/plugin/init_patch.h` | `python3 tools/gen_param_meta.py` |
| `src/patch/factory_data.cpp` | `resources/factory/*.syx` (SHA-256 checked) | `python3 tools/embed_factory_banks.py`; verify with `--check` |

`src/patch/factory_data.h` is the hand-maintained declaration header for the
generated arrays.

`tools/params.json` comes from the upstream firmware UI table; `tools/extract_factory_banks.py`
is a one-shot provenance/update tool that expects a sibling `app.html` and is
not part of the build. `tools/tinyhost.cpp` is the headless editor renderer
(`--page`, `--scale`, `--gui`, `--colorway`, `--raw`, `--browser`, `--demo`,
`--show`).

## Build

Linux is the primary target. Windows 10 1607+ x64 is supported with **clang-cl,
not MSVC** (the engine uses GNU attributes/builtins and `restrict`).

### Linux

Prerequisites: CMake 3.25+, Ninja (optional; omit `-G Ninja` for Makefiles),
GCC/Clang, and initialized submodules.

```sh
git submodule update --init --recursive
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)" -- -k 0
```

The `-- -k 0` suffix (use `-- -k` with Makefiles) keeps going after errors so
one build reports all failures. Delete `build/` if changing compilers (CMake
caches it).
On Ubuntu/Debian install JUCE's dependencies:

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

Older distributions may need `libwebkit2gtk-4.0-dev` and `libfreetype6-dev`
instead. WebKit is only for the JUCE editor, not engine tests/the oracle.

Useful CMake options: `-DINFEKT_JUCE=OFF` (engine/patch tests and oracle only),
`-DINFEKT_CLAP=OFF`, `-DINFEKT_JUCE_DIR=...`, `-DINFEKT_CLAP_EXT_DIR=...`,
`-DINFEKT_ENGINE_DIR=...`.

Outputs under `build/infekt-fm1-juce_artefacts/Release/`:

```text
VST3/InfeKt-FM1.vst3
CLAP/InfeKt-FM1.clap
Standalone/InfeKt-FM1
```

Single targets while iterating: `infekt-fm1-juce_VST3`,
`infekt-fm1-juce_All` (VST3 + Standalone), `infekt-fm1-juce_CLAP`, `validator`,
or one test binary. On Linux the plugin modules use version scripts
(`resources/vst3.map` exports only `GetPluginFactory`, `ModuleEntry`,
`ModuleExit`; `resources/clap.map` exports only `clap_entry`) and statically
link libstdc++/libgcc when supported (`ldd` should not list `libstdc++.so` or
`libgcc_s.so` for the modules).

Submodule pins:

- `third_party/vst3sdk` — `3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96` (`v3.8.1_build_84`)
- `third_party/JUCE` — `91ad83ae34a81e0833b1a2b0866f54846370ae53` (8.0.15)
- `third_party/clap-juce-extensions` — `55525c9858d4b25687be7759a5e0f70eccef218e`

No network access is needed after submodules are initialized.

### Windows 10 1607+ x64

Target is Windows 10 1607 x64 (JUCE 8's deployment target), running on Windows
10/11. Prerequisites: Visual Studio 2022 Build Tools with the Desktop C++
workload, LLVM/clang-cl (VS component or LLVM installer), CMake 3.25+, Ninja,
initialized submodules.

From an x64 Developer Command Prompt:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release ^
      -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
cmake --build build -j
cmake --build build --target infekt-fm1-juce_All infekt-fm1-juce_CLAP validator
```

Targets define `_WIN32_WINNT=0x0A00`, `WINVER=0x0A00`, `NTDDI_VERSION=0x0A000002`
and use the static CRT (`/MT`, `SMTG_USE_STATIC_CRT=ON`). Outputs are the same
paths with `InfeKt-FM1.exe` for Standalone. DLL export audit: JUCE VST3 must
expose only `GetPluginFactory`, `InitDll`, `ExitDll`; CLAP only `clap_entry`.
Settings live in `%APPDATA%\InfeKt-FM1\settings.json`, patches in
`%APPDATA%\InfeKt-FM1\Patches`. The Windows CI runner is `windows-2022`
(Windows Server 2022), not a real 1607 machine; smoke-test the target machine
separately.

CI workflows are manual (`workflow_dispatch`): Linux runs the Ubuntu 20.04
container script `.github/scripts/linux-ci-20.04.sh`; Windows runs
`.github/scripts/windows-ci.ps1`. Both build/test and upload artifacts; the
Linux job also strips deliverables before validation.

## Tests and validation

All test binaries are plain executables (no CTest registration):

```sh
for t in state_extension patch factory_render \
         voices input multi_instance concurrent_instance host_path allocation \
         events resampler robustness; do
    echo "== infekt_${t}_test"
    ./build/infekt_${t}_test || echo "FAILED: $t"
done
```

JUCE processor test (instantiates the processor, runs audio, renders editor
snapshots; uses isolated temp config/data and writes PNGs to
`<system temp>/infekt-gui/`, e.g. `/tmp/infekt-gui/` on Linux):

```sh
./build/infekt-juce-processor-test_artefacts/Release/infekt-juce-processor-test
```

It covers render parity, state round-trip, settings schema/defaults/unknown-key
preservation, flat/tactile and both colorways, resampling defaults/Off restore,
zoom session memory and `SAVE DEFAULTS`, patch browser load/USER navigation,
bank import/collision naming, raw-bytes warning gate, and snapshot pages
(including Raw Bytes) at 90/100/150% scale and the appearance matrix.

Tinyhost (open/render editor without a DAW or audio device):

```sh
./build/infekt-tinyhost_artefacts/Release/infekt-tinyhost --show
./build/infekt-tinyhost_artefacts/Release/infekt-tinyhost --out /tmp/ui.png \
  --scale 1.35 --gui flat --colorway cobalt --page 0
```

`--page` is 0–4, `--raw` exposes the hidden RAW BYTES page, `--browser` opens
the patch browser, `--demo` loads demo state. Screenshots in the repository
history were 150% renders.

VST3 validation:

```sh
./build/bin/Release/validator build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3
```

Static audit and sanitizers:

```sh
bash tests/oracle/audit_statics.sh
tests/oracle/run_tsan.sh       # concurrent instance test under TSan
tests/oracle/run_asan.sh       # needs the oracle corpus generated first
```

Manual sanity checks when touching host/DSP settings: 48 kHz session reports
engine 44.1 kHz / host 48 kHz and latency 216 frames with High resampling
(128 with resampling off); reverb length/colour stays consistent at 48 kHz
with resampling on; old projects saved before resampling load with resampling
off; MIDI CC to a patch byte updates the control and saves with the project.

## Oracle and performance harness (`tests/oracle/`)

The oracle compares the plugin engine (`src/engine/`) against the read-only
upstream 1.26 engine, sample for sample, using the same scenario files. The
upstream sources are **never modified**.

Prerequisite: an upstream firmware checkout with `firmware/cleaner/engine/`
present. By default the script looks at `$ROOT/../InfeKt-FM1`; override with
`INFEKT_FW=/path/to/InfeKt-FM1`. Without it `run_oracle.sh` exits with
`upstream engine not found`.

```sh
# Build plugin CLI/corpus generator, compile upstream oracle, generate corpus, run all cases
tests/oracle/run_oracle.sh

# Re-run existing corpus without rebuilding
tests/oracle/run_oracle.sh --no-build

# One family/pattern of cases
tests/oracle/run_oracle.sh --no-build --case arp

# Strict flag comparison: plugin engine built with SY_OSC_CLEAN=0
PLUGIN_CLI=build/infekt_oracle_cli_osc0 tests/oracle/run_oracle.sh --no-build
```

The script compiles the upstream engine into `build/oracle/engine_upstream`
with `SY_OSC_CLEAN=0`, `SY_MAX_VOICES=128`, `SY_DELAY_FRAMES=32768`, `SY_UNI_CAP`,
`HYB_RV_BITS=32` and deterministic FP flags; `make_corpus.cpp` generates INIT,
all 256 factory A/B patches with extensions, targeted oscillator/FM/LFO/matrix/
filter/pan/split/patch-version/arp/host-clock/reverb/chorus/envelope/unison
scenarios and MIDI sequences (chords, legato, portamento, arp hold/swing/chord/
random, host-BPM changes). Scenario files are documented in `engine_cli.c`.
Results and per-case hashes go to `build/oracle/results/` (`hashes.tsv`); the
script exits non-zero on any difference. Both the release CLI and
`infekt_oracle_cli_osc0` are bit-identical to upstream for the corpus.

`tests/oracle/bench_engine.c` is a relative CPU regression check (same machine,
same compiler/flags), not an absolute benchmark. Build plugin engine:

```sh
cc -O2 -std=c99 -ffp-contract=off -fno-fast-math -fno-math-errno \
  -DSY_MAX_VOICES=128 -DSY_DELAY_FRAMES=32768 -DSY_UNI_CAP \
  -DHYB_RV_BITS=32 -DSY_OSC_CLEAN=0 -I src/engine \
  -o build/bench_plugin tests/oracle/bench_engine.c src/engine/*.c -lm
```

Build the upstream comparison with `-DBENCH_UPSTREAM` against the upstream
sources using the same flags. Run with a 256-byte patch, blocks, note flag
(`1` = note-on, `0` = idle) and BPM:

```sh
./build/bench_plugin patch.syx 2000 1 120
```

Gate: active patches match upstream within measurement noise; idle cost must
not increase. Useful cases: `rv_shimmer` (note-on/idle), `chord_unison`,
`dist9` (note-on/idle), `init`.

## Licensing and repository hygiene

- Plugin source is **AGPL-3.0-only** (`LICENSE`); keep SPDX headers on new
  files. `src/engine/` is **GPL-3.0-only** by J0KERPACK with the additional
  permission in `LICENSE-ADDITIONAL-PERMISSION.md` (`LICENSE-GPL-3.0` has the
  GPL text); do not relicense engine files. JUCE 8 is AGPLv3 or commercial;
  VST3 SDK and clap-juce-extensions are MIT; Manrope fonts are SIL OFL;
  factory bank data is redistributed under separate permission (see
  `resources/factory/CREDITS.txt`). Full details: `THIRD_PARTY_NOTICES.md`.
- Do not commit `build/`, build outputs (`*.vst3`, `*.clap`, `*.so`, etc.),
  local review bundles (`.review/`), or other scratch files. `.opencode/` is
  an ignored local harness directory. Check `git status` before finishing and
  do not push or commit unless asked.
- Generated files (`src/gui/ui_layout.h`, `src/plugin/param_meta.h`,
  `src/patch/factory_data.cpp`) are updated only through their tools; review
  generator diffs and keep them in sync with source data.
