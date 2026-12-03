# InfeKt-FM1 plugin

A VST3/CLAP instrument built on the **InfeKt-FM1** synthesizer engine, with a custom JUCE editor.

One instance is one complete, independent synth part: two oscillators plus sub, noise and ring, a third oscillator, dual filters, three LFOs, a nine-slot modulation matrix, an arpeggiator and a full effects chain including shimmer. There is no multitimbrality and no sharing between instances.

<img src="screenshots/01-osc-filter-cobalt.png" alt="InfeKt-FM1 editor in the Cobalt colorway" width="100%">

<img src="screenshots/06-osc-filter-virus-red.png" alt="InfeKt-FM1 editor in the Virus Red colorway" width="100%">

More views, including the LFO / MATRIX, EFFECTS, ARP / SETTINGS and patch browser pages, are in [`screenshots/`](screenshots/).

## Highlights

- **The firmware engine, natively.** The DSP is the original FM-1 engine, not a reimplementation. All mutable state lives in the instance, so any number of plugin instances run side by side.
- **44.1 kHz engine, host-rate I/O.** The reverb and shimmer are designed around 44.1 kHz; a selectable sinc resampler (Off / Low / Medium / High, default High) converts to and from the host rate.
- **Deep synthesis.** Two morphing oscillators, 62 designed waves, a third oscillator, sub, noise, ring modulator, FM and sync; two filters with serial, parallel and split routings; three LFOs; envelopes with slope; a nine-slot modulation matrix.
- **A full effects chain.** Input, distortion/boost, chorus, delay/reverb, shimmer, phaser, three-band EQ, dry/volume/pan.
- **Patch fidelity.** The 256-byte patch plus the shimmer extension; embedded read-only factory banks A/B; `.syx` import, export and bank folders; exact round trips.
- **Host integration.** VST3, CLAP and Standalone; MIDI notes, CC, pitch bend and aftertouch; host BPM tempo following; state save/load; 1–128 voices, with 1 as true mono.
- **A five-page editor.** 1120x620 layout with adjustable UI zoom, built from one layout file shared with the HTML mockup, and two built-in colorways.

## Build

There are no prebuilt packages or installers yet; build from source.

Prerequisites: CMake 3.25+, Ninja, GCC or Clang, and the VST3 SDK.

```sh
./tools/fetch_vst3sdk.sh

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release

cmake --build build --target infekt-fm1-juce_All -j   # VST3 + Standalone
cmake --build build --target infekt-fm1-juce_CLAP -j  # CLAP
```

The built plugins land under `build/infekt-fm1-juce_artefacts/Release/`. Full Linux instructions, build options, test binaries and VST3 validation are in **[BUILDING.md](BUILDING.md)**.

## Documentation

| Document | Contents |
|---|---|
| **[MANUAL.md](MANUAL.md)** | Player's guide: signal flow, every control, the raw bytes, and the full parameter reference |
| **[BUILDING.md](BUILDING.md)** | Linux dependencies, build options, tests, validator and manual checks |
| **[UPSTREAM.md](UPSTREAM.md)** | Engine provenance and the pinned VST3 SDK |
| **[mockup/README.md](mockup/README.md)** | The static HTML editor mockup |
| **[resources/factory/CREDITS.txt](resources/factory/CREDITS.txt)** | Factory bank authors and permissions |

## Status

Version 0.1.0 is the first working cut. Both VST3 builds pass the Steinberg validator 47/47, and the render, state, MIDI, voice, input, event, factory-bank, multi-instance and resampler tests pass. Packaging is not done yet.

## Licensing

The plugin source is **AGPL-3.0-only**; see [LICENSE](LICENSE). The bundled
`src/engine/` is the GPL-3.0-only InfeKt-FM1 engine by J0KERPACK, with the
additional permission in [LICENSE-ADDITIONAL-PERMISSION.md](LICENSE-ADDITIONAL-PERMISSION.md);
its licence text is in [LICENSE-GPL-3.0](LICENSE-GPL-3.0). JUCE 8 is used
under its AGPLv3 licence; the VST3 SDK and clap-juce-extensions are MIT;
Manrope is OFL. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The
factory patch data is third-party content redistributed with permission; see
[resources/factory/CREDITS.txt](resources/factory/CREDITS.txt).
