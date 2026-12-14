# Upstream

Engine source: InfeKt-FM1 by J0KERPACK.

- Repository: https://github.com/j0kerpack/InfeKt-FM1
- Engine source commit copied: `2b777c51f5ad9d3e492b02414d5b18299b7b9b5c` (InfeKt-FM1 1.26.0)
- Repository HEAD at copy time: `56f1bfab5c75848736f7207c79193feed5725bfa`
- Engine directory: `firmware/cleaner/engine/`
- Licence: GPL-3.0-only, with the additional permission in `LICENSE-ADDITIONAL-PERMISSION.md`
  (the GPL text is in `LICENSE-GPL-3.0`; the plugin source is AGPL-3.0-only, see `LICENSE`)

The files in `src/engine/` are the upstream 1.26 engine with one structural change: every
mutable value the upstream keeps in file-scope or function-local statics now lives in the engine
instance (`sy_synth`), and the public entry points take that instance explicitly. This is what lets
any number of plugin instances run side by side. The plugin keeps its runtime options
(`OSC CLEAN`, `REV FULL`, `FILT SMOOTH`, `MAX VOICES`) and the host-BPM adapter; the engine
arithmetic and tables are the 1.26 ones. The `tests/oracle/` harness renders the plugin engine and
the upstream engine from the same scenarios and compares raw float samples; the accepted corpus is
bit-identical at 44.1 kHz with `SY_OPT=0` and `SY_OSC_CLEAN=0`.

VST3 SDK:

- Repository: https://github.com/steinbergmedia/vst3sdk
- Submodule: `third_party/vst3sdk`
- Pinned commit: `3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96`
- Tag: `v3.8.1_build_84`
- Licence: MIT

JUCE:

- Repository: https://github.com/juce-framework/JUCE
- Submodule: `third_party/JUCE`
- Pinned commit: `91ad83ae34a81e0833b1a2b0866f54846370ae53` (8.0.15)
- Licence: AGPLv3 or commercial

clap-juce-extensions:

- Repository: https://github.com/free-audio/clap-juce-extensions
- Submodule: `third_party/clap-juce-extensions`
- Pinned commit: `55525c9858d4b25687be7759a5e0f70eccef218e`
- Licence: MIT

The plugin does not include the FM-1 app layer (sequencer, drum machine, pattern launcher, panel UI,
patch manager). Those live in upstream `firmware/cleaner/fm1/`, not in `engine/`.
