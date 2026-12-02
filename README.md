# InfeKt-FM1 VST3

A VST3/CLAP instrument built on the **InfeKt-FM1** synthesizer engine, with a custom JUCE editor.

The engine is used as-is. Each plugin instance gets its own complete engine and FX chain (distortion, chorus, phaser, EQ, delay, reverb, shimmer). There is no multitimbrality and no sharing between instances.

For a player's guide to the instrument — oscillators, filters, routings, effects and every control — see **[MANUAL.md](MANUAL.md)**.

## Status

This is the first working cut:

- VST3 instrument, stereo out, stereo in (one main input bus)
- 256 raw patch-byte parameters plus the shimmer extension and a few engine switches
- MIDI note on/off, CC, pitch bend and aftertouch
- original `.syx` patch parser and read-only factory bank A/B embedded in the plugin
- plugin starts on Init Saw; factory patches load through the same patch model
- shimmer extension values, routes and W GLIDE applied to the engine
- JUCE shell: VST3, CLAP and Standalone
- custom 1120x620 editor in five pages (Osirus-style), fixed UI scaling, generated from one layout file shared with an HTML mockup; built-in chrome/colorway settings
- one complete, independent engine per plugin instance (no instance cap)
- voice pool bound 128, MAX VOICES 1..128 (default 32); MAX VOICES 1 is true mono
- UNISON MAX 12 == MONO UNI MAX 12, STEAL on
- 32-bit float reverb ring
- the engine runs at the hardware's 44.1 kHz at any host rate, through a selectable sinc resampler (Off / Low / Medium / High); see [Sample rate](#sample-rate)
- state save/load
- Steinberg VST3 validator: 47/47 tests pass
- two-instance (VST3), 64-instance (EngineHost) and state round-trip tests pass

Not yet:

- host transport/bar-phase sync (host BPM tempo following is implemented)
- Windows/macOS packaging

## Engine reuse

`src/engine/` is a copy of `firmware/cleaner/engine` from the upstream InfeKt-FM1 source. The DSP arithmetic is not changed; the sources were restructured so all mutable state lives in the instance (below).

The engine is compiled **once**. Every mutable engine value lives in the instance
(`sy_synth`): the voices, the effects, the reverb's and shimmer's whole state, the
block scratch and the control caches. `EngineHost` owns one heap-allocated
`sy_synth` per plugin instance, allocated in `prepare()`. There are no mutable
file-scope or function-local statics left in the engine, so instances share only
immutable data (code, constant tables, the factory-bank bytes). Any number of
instances can exist; nothing is assigned to a fixed slot.

Public entry points take the instance explicitly (`sy_render(s, ...)`,
`hyb_rv_run(s, ...)`). The upstream sources stay untouched in the repository, and
the engine copy here keeps the upstream arithmetic; the only additions are the
instance context and `sy_set_max_voices` (see below).

## Sample rate

The engine's reverb and shimmer count time in frames: delay lines, decay and
filter coefficients, modulation and grains are all fixed in frames (designed at
46,875 Hz, the reference hardware's rate). The FM-1 runs the engine at 44.1
kHz, so that is how the reverb sounds on the instrument. Run at another rate,
the reverb plays like tape at another speed: at 48 kHz about 8% shorter and 1.5
semitones brighter, at 88.2/96 kHz half as long and an octave brighter. The rest
of the engine (oscillators, filters, envelopes, LFOs, chorus, delay, phaser, EQ)
follows the rate.

So the plugin runs the engine at 44.1 kHz and converts to and from the host
rate. `RESAMPLING` (parameter 404, ARP | SETTINGS page) selects the converter:

| Mode | Pass band at 44.1 kHz | Rejection | Kernel (44.1 -> 48 kHz) | Latency at 48 kHz |
|---|---|---|---|---|
| Off | (the engine runs at the host rate, as before) | | | 128 |
| Low | 0..16.8 kHz | 60 dB | 18 taps | 158 |
| Medium | 0..18.5 kHz | 80 dB | 34 taps | 176 |
| High (default) | 0..20 kHz | 100 dB | 70 taps | 216 |

The converter is a Kaiser-windowed sinc, tabulated at 512 points per sample
(`src/host/resampler.h`). Its images and aliases land above the pass band of the
lower rate. At 44.1 kHz nothing is converted in any mode: the output is
bit-identical to the host-rate engine. The reported latency is one engine block
(the input path's block delay) plus both converters' look-ahead. A change of
mode restarts the engine (it is not automatable); a state saved before the
setting existed loads with resampling off, as it played then.

## Build

Prerequisites: CMake 3.25+, Ninja, GCC or Clang, and the VST3 SDK.
The default build also fetches JUCE 8.0.15 and `clap-juce-extensions` for the
JUCE VST3/CLAP/Standalone shell. Raw-only build:
`-DINFEKT_JUCE=OFF`.

```sh
./tools/fetch_vst3sdk.sh

cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build --target infekt-fm1 -j            # raw regression/validator VST3
cmake --build build --target infekt-fm1-juce_All -j   # JUCE VST3 + Standalone
cmake --build build --target infekt-fm1-juce_CLAP -j  # JUCE CLAP
```

For an offline/local JUCE checkout, pass
`-DINFEKT_JUCE_DIR=/path/to/JUCE` and optionally
`-DINFEKT_CLAP_EXT_DIR=/path/to/clap-juce-extensions`.

Outputs:

```text
build/VST3/Release/InfeKt-FM1.vst3
build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3
build/infekt-fm1-juce_artefacts/Release/CLAP/InfeKt-FM1.clap
build/infekt-fm1-juce_artefacts/Release/Standalone/InfeKt-FM1
```

The raw SDK build also creates a symlink at `~/.vst3/InfeKt-FM1.vst3` when
`SMTG_CREATE_PLUGIN_LINK` is enabled. The JUCE target does not copy itself.

`INFEKT_SLOT_COUNT` is gone: instances are created on demand. The engine has one
code copy, so the binary no longer grows with an instance cap.

Full Linux instructions — dependencies, build options, the test binaries and the validator: [BUILDING.md](BUILDING.md).

## Tests

```sh
cmake --build build --target infekt_render_test infekt_state_test infekt_state_extension_test infekt_ab_plugin_test infekt_midi_test infekt_patch_test infekt_factory_render_test infekt_factory_plugin_test infekt_voices_test infekt_input_test infekt_multi_instance_test infekt_events_test infekt_resampler_test infekt_render_cli -j
./build/infekt_render_test
./build/infekt_state_test
./build/infekt_state_extension_test
./build/infekt_ab_plugin_test
./build/infekt_midi_test
./build/infekt_patch_test
./build/infekt_factory_render_test
./build/infekt_factory_plugin_test
./build/infekt_voices_test
./build/infekt_input_test
./build/infekt_multi_instance_test
./build/infekt_events_test
./build/infekt_resampler_test
./build/infekt_render_cli out.wav 60 128
```

`infekt_render_test` creates two plugin instances at the same time and checks that both produce signal and differ.
`infekt_state_test` saves and restores plugin state and compares the rendered output.
`infekt_state_extension_test` checks that the version-1 state carries the shimmer routes, W GLIDE, the MAX VOICES, RESAMPLING and HOST BPM globals and source hint, that MAX VOICES 128 encodes, that legacy three- and four-global states decode (MAX VOICES 32, resampling off) through the codec and the raw plugin, and that a shorter state fails.
`infekt_ab_plugin_test` compares the VST3 process path against `EngineHost` sample for sample.
`infekt_midi_test` checks the MIDI mapping, semantic formatting/parsing and pitch-bend / CC rendering.
`infekt_patch_test` parses both factory banks, checks A001's shimmer extension, and round-trips every factory patch through the `.syx` writer/parser.
`infekt_factory_render_test` renders A001 with and without its LFO 3 → SHIM MOD route and checks that the route reaches the engine.
`infekt_factory_plugin_test` checks that a fresh plugin starts on Init Saw, loads A001 through the plugin API, and renders it exactly like `EngineHost` with the same extension.
`infekt_voices_test` checks the voice limit: the clamp 1..128, MAX VOICES 1 forcing true mono (legato, the note stack, the KEY MODE byte never written) and poly stealing at a lower limit.
`infekt_input_test` checks that the stereo input bus reaches the engine: IN MODE 0 ignores it, 1/2/3 use it, IN SELECT picks the side and IN RING modulates it, including 64-frame host calls.
`infekt_events_test` checks that MIDI events reach the engine at any offset of any call size (an event after the call's last 128-frame render used to be dropped) and that a controller 0..119 is mirrored into the patch bytes.
`infekt_resampler_test` checks the sinc converter on sines at each quality and direction (44.1 -> 48/96 kHz, 48/96 -> 44.1 kHz), the reported latency, that 44.1 kHz renders bit-identically with resampling on and off, that a converted 48 kHz render does not depend on the host's call sizes, that the input bus is converted, and switching the mode while running.

The JUCE processor test also covers the settings file, all six appearance combinations,
resampling default seeding and state restore, UI zoom session memory and
`SAVE DEFAULTS`, the patch browser's single-click/folder navigation and outside
close, bank split/import/collision handling, and the raw-bytes gate:

```sh
cmake --build build --target infekt-juce-processor-test -j
./build/infekt-juce-processor-test_artefacts/Release/infekt-juce-processor-test
```

It loads A001, compares the JUCE render sample for sample with `EngineHost`, round-trips the version-1 state, and writes PNG snapshots of the editor (each page including RAW BYTES, three scales, the raw warning and the patch browser) to `<temp>/infekt-gui/`.

Both VST3 targets can be checked with the SDK validator:

```sh
./build/bin/Release/validator build/VST3/Release/InfeKt-FM1.vst3
./build/bin/Release/validator build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3
```

The engine arithmetic is bit-identical to the upstream single-part build with the same flags for the INIT patch and the reverb path (A001 at default settings included). The plugin intentionally applies UNISON MAX 12 / MONO UNI MAX 12 / STEAL on and MAX VOICES 32 by default, so a patch that exceeds those caps differs from a lab run without caps. The A/B reference was:

```sh
cc -O3 -std=c99 -ffp-contract=off -fno-fast-math \
  -DHYB_RV_BITS=32 -DSY_MAX_VOICES=32 \
  -DSY_DELAY_FRAMES=32768 -DSY_UNI_CAP \
  -I src/engine -o lab_engine \
  <upstream>/firmware/cleaner/host/lab_engine.c src/engine/*.c -lm

SY_FS=44100 SY_OPT=0 SY_RVQ=0 ./lab_engine ref.wav preset init.raw on 60 100 run 128
```

The plugin and `EngineHost` render the same PCM for the INIT patch, including the reverb path.

## Parameters

- `0..255`: the 256-byte patch, each parameter raw `0..127`, with semantic names, units and value formatting from the firmware UI table for display
- `300..307`: shimmer values (AMOUNT, LAYERS, GRAIN, TONE, MOD, WIDTH, TAIL, SWELL)
- `400`: Reverb Full
- `401`: Osc Clean
- `402`: Filter Smooth
- `403`: Max Voices, 1..128 (default 32); 1 forces true mono
- `404`: Resampling: Off, Low, Medium, High (default High); not automatable
- `405`: Host BPM Sync (default off); not automatable
- `1000`: Bypass
- `2000 + N`: MIDI mapping targets for CC 0..119, CC 120, CC 123, aftertouch and pitch bend

The semantic table is generated by `tools/gen_param_meta.py` from `tools/params.json` (the upstream `make_params.py` output). It gives the host meaningful names such as `OSC 1 SHAPE` and enum text such as `SAW` or `OFF`, while the 256 raw patch bytes remain the canonical state. The parameter range is always `0..127`; semantic maxima are display metadata only. A real factory value outside the current display range is shown as `RAW n` and is never clamped or rewritten. Mode-dependent/shared controller bytes keep a combined name rather than pretending to be separate parameters.

VST3 MIDI mapping is implemented through `IMidiMapping`. The engine's default CC behaviour is preserved: controllers 0..119 act on their patch byte, CC 1 is the matrix mod wheel, CC 64 the sustain pedal, and CC 120/123 are all-sound/all-notes off. Pitch bend and channel aftertouch are mapped as well. The mapping parameters are non-automatable and will appear in a host's generic parameter list.

## GUI

The JUCE editor is a fixed **1120x620** canvas (it fits a 720p screen with a
host's window frame at 100%), in five pages after the Osirus layout: every
section of a page is on screen at once, nothing is nested in tabs. The RAW
BYTES page is hidden until it is explicitly enabled.

```text
header:  logo, < patch display >, BROWSE INIT SAVE SAVE-AS IMPORT EXPORT, UI scale,
         and the status line above them (version, engine/host rate, latency, voices)
pages:   OSC / FILTER    oscillators 1-3, unison/phase, mixer, voice, filters, both envelopes
         LFO / MATRIX    LFO 1-3 with their direct targets, the 9-slot matrix, velocity
         EFFECTS         input, distortion, chorus, delay/reverb, shimmer, signal flow,
                         output, phaser, EQ
         ARP / SETTINGS  arpeggiator, engine (RESAMPLING, REVERB FULL, OSC CLEAN,
                         FILTER SMOOTH, BYPASS, HOST BPM), patch name/info,
                         PROJECT / GLOBAL, DEFAULTS (SAVE DEFAULTS, SHOW RAW PATCH
                         BYTES, current defaults)
         RAW BYTES       the 60 unnamed patch bytes, 15 columns, gated and off by default
```

The patch display shows the source (A001, B012, INIT, USER) and name, EDITED
when the patch differs from its source, and the parameter being touched with
its value. A knob shows its value in its label while touched; knobs whose values
are names (the oscillator SHAPE and WAVE, unison VOICES, KEY BASE, ARP OCTAVES
and TEMPO, reverb ROOM) show it beside them all the time. The delay/reverb
controls relabel themselves in a reverb mode (TIME / RATE / DEPTH become
PREDELAY / DECAY / ROOM), and controls that belong to the other mode are dimmed
(the delay's LFO SHAPE; the shimmer and REVERB FULL outside a reverb). Combos for
a byte that can carry a shimmer destination offer SHIM AMT / SHIM MOD. The patch
name is edited on the ARP / SETTINGS page (bytes 240..249).

The layout is data: `resources/ui/layout.json` describes the pages, sections and
controls, and `tools/gen_ui_layout.py` turns it (with the metrics and the default
Cobalt theme used by the mockup) into `src/gui/ui_layout.h` for the editor and
`mockup/layout.js` for the HTML mockup (`mockup/index.html`), which runs the same
layout arithmetic. Edit the JSON, run the script, and both follow. The generator
checks every control against the firmware's parameter table; the RAW BYTES page
lists every patch byte no other page names.

### Changing the appearance

The look is built in and settings-only: there is no in-plugin theme picker in
this version, and no theme JSON files, `appearance.json` or `Themes/` directory.
Appearance is controlled by two keys in `settings.json`:

```json
{
  "chrome": "frameless-cards",
  "colorway": "cobalt"
}
```

- `chrome`: `quiet-frames`, `frameless-cards`, `hairlines`
- `colorway`: `cobalt`, `virus-red`

The defaults are `frameless-cards` and `cobalt`; the six cross-combinations are
the curated set. If an older `settings.json` does not have the two keys yet, add
them to the existing object — do not delete the other keys. For the crimson
look, for example:

```json
"chrome": "frameless-cards",
"colorway": "virus-red"
```

Save the file and **fully close and reopen the plugin editor** (or restart the
host); the appearance is read when the editor is constructed. The palette and
chrome tables live in `src/gui/Theme.cpp`.

Scaling: `AUTO`, `90%`, `100%`, `110%`, `125%`, `150%`, `200%`, with custom
percent sizes allowed by the host or the combo. UI zoom is global, not per
project. It is remembered for the session by the processor and saved as a
default only by `SAVE DEFAULTS`; `SAVE DEFAULTS` also stores the current
resampling mode as the default for new instances. A project always carries its
own resampling setting.

`HOST BPM` in the ENGINE section follows the DAW tempo when the host supplies
one; with it off, or with no host BPM available, the patch's `TEMPO` sets the
internal clock. It affects the arpeggiator, LFO 1–3 and clocked FX. This is
tempo following only — arp steps and LFO phase are not locked to the DAW bar.
The switch is saved with the project.

- Linux settings: `~/.config/InfeKt-FM1/settings.json`
- Linux user patches: `~/.local/share/InfeKt-FM1/Patches`
- macOS: `~/Library/Application Support/InfeKt-FM1`
- Windows: `%APPDATA%\InfeKt-FM1`

`settings.json` keys and defaults:

```json
{
  "uiScale": "auto",
  "chrome": "frameless-cards",
  "colorway": "cobalt",
  "showRawPatchBytes": false,
  "resamplerDefault": 3
}
```

Missing or invalid values fall back to those defaults. The file is created on
the first editor open, written atomically, and unknown keys are preserved.
`showRawPatchBytes` is written only when the raw gate is confirmed or turned
off. `resamplerDefault` is 0..3 (Off..High). The processor reads it for new
instances but never writes settings.

`BROWSE` opens the factory/init/user patch browser. Factory A and B are
read-only. Single-clicking a row loads a patch; the dimmed area outside the
panel closes the browser. The USER tab is a folder view below the user patch
directory: imported bank folders first, then loose `.syx` files, with a count on
each folder, a `BACK` row and a breadcrumb when inside one. `SAVE` silently
overwrites the current user `.syx`; `SAVE AS`, `IMPORT` and `EXPORT` use JUCE's
native file chooser (kdialog/zenity on Linux when available, JUCE's own picker
otherwise). User files are the original `.syx` format, written with an atomic
temp-file + rename.

`IMPORT` of a single-patch `.syx` loads it as before. Importing a multi-patch
bank (concatenated single-program frames with extension frames, or raw
concatenated 256-byte patches) creates `Patches/<bank file stem>/` with
individual `001 <name>.syx`, `002 ...` files, uses a numbered suffix instead of
merging into an existing folder, refreshes the browser and loads the first
patch. A `0x11` multi-program dump is detected and reported as unsupported; it
is not expanded.

`SHOW RAW PATCH BYTES` in the DEFAULTS panel opens a warning. `CANCEL`, Escape
or a click outside leaves it off; `I UNDERSTAND - SHOW` writes the setting,
reveals the fifth RAW BYTES tab and switches to it. Turning the control off
hides the tab again (returning to ARP / SETTINGS if needed). The 60 bytes remain
preserved in the patch and saved in the project either way.

The UI uses the bundled Manrope font (SIL OFL).

## Patches and factory banks

`src/patch/` holds the framework-independent patch model and the original SysEx
reader/writer:

- `Patch`: 256 patch bytes plus the 8 shimmer values, 12 shimmer routes and
  W GLIDE.
- `PatchFile::parse`: `.syx` single dumps (with their extension frames) or raw
  concatenated 256-byte patches.
- `PatchFile::writeSingle` / `writeBank`: the same single/extension format the
  firmware and the web page use.

The two original factory banks are embedded resources:

```text
resources/factory/factory_InfeKt_A_001-128.syx
resources/factory/factory_InfeKt_B_001-128.syx
```

They are read-only and are the same bytes as in `app.html`'s `factdata` and the
installer package. `tools/extract_factory_banks.py` can verify or regenerate
them. `tools/embed_factory_banks.py` turns them into
`src/patch/factory_data.cpp`; the plugin loads the embedded copy, so it does not
depend on the resource files at runtime. The patch data is third-party content
distributed with permission; see `resources/factory/CREDITS.txt`.

## Limitations

- The engine copy is single-part. This is intentional: one plugin instance = one synth part with its own FX.
- `HYB_MULTI` is not used. There is no part B, split, layer or send.
- The reverb is designed around frame counts; the engine therefore runs at 44.1 kHz and is resampled at other host rates (RESAMPLING). With resampling off, 48 kHz and above are not time-faithful.
- The input bus is stereo and the engine is mono-in by design: IN SELECT picks the left, the mono sum or the right; there is no separate stereo DSP. The input reaches a block one block late (the reported latency).
- The custom editor keeps the patch bytes no firmware table names on a hidden `RAW BYTES` page; they are preserved for fidelity. Showing/editing that page is an explicit global setting with a warning gate.

## Licensing

The plugin source is **AGPL-3.0-only**; see [LICENSE](LICENSE). The bundled
`src/engine/` is the GPL-3.0-only InfeKt-FM1 engine by J0KERPACK, with the
additional permission in [LICENSE-ADDITIONAL-PERMISSION.md](LICENSE-ADDITIONAL-PERMISSION.md);
its licence text is in [LICENSE-GPL-3.0](LICENSE-GPL-3.0). JUCE 8 is used
under its AGPLv3 licence; the VST3 SDK and clap-juce-extensions are MIT;
Manrope is OFL. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The
factory patch data is third-party content redistributed with permission; see
[resources/factory/CREDITS.txt](resources/factory/CREDITS.txt).
