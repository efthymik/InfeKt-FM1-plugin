# Third-party notices

The plugin source is licensed under AGPL-3.0-only (`LICENSE`). The following
components are included in or required by the build and remain under their own
licences.

## InfeKt-FM1 engine

- Source: `src/engine/` (copied from https://github.com/j0kerpack/InfeKt-FM1,
  upstream `firmware/cleaner/engine/`)
- Copyright: J0KERPACK
- Licence: GPL-3.0-only; see `LICENSE-GPL-3.0`, and the additional permission in
  `LICENSE-ADDITIONAL-PERMISSION.md`
- Upstream commit: `2b777c51f5ad9d3e492b02414d5b18299b7b9b5c` (1.26.0);
  repository HEAD at copy time: `56f1bfab5c75848736f7207c79193feed5725bfa`
- Port change: mutable file-scope/function-local state was moved into the
  per-instance `sy_synth`, and the public entry points take that instance
  explicitly; the upstream FM-1 app layer is not included.

## JUCE

- Source: `third_party/JUCE` (https://github.com/juce-framework/JUCE)
- Version: 8.0.15, commit `91ad83ae34a81e0833b1a2b0866f54846370ae53`
- Licence: AGPLv3 or commercial JUCE licence; see `third_party/JUCE/LICENSE.md`

## VST3 SDK

- Source: `third_party/vst3sdk` (https://github.com/steinbergmedia/vst3sdk)
- Version: `v3.8.1_build_84`, commit `3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96`
- Licence: MIT; see `third_party/vst3sdk/LICENSE.txt`

## clap-juce-extensions

- Source: `third_party/clap-juce-extensions`
  (https://github.com/free-audio/clap-juce-extensions)
- Commit: `55525c9858d4b25687be7759a5e0f70eccef218e`
- Licence: MIT; see `third_party/clap-juce-extensions/LICENSE.md`
- Nested submodules: CLAP and clap-helpers, with their own licence files

## Manrope fonts

- Source: `resources/fonts/`
- Licence: SIL Open Font License 1.1; see `resources/fonts/OFL-Manrope.txt`

## Factory patch banks

- Source: `resources/factory/factory_InfeKt_A_001-128.syx` and
  `factory_InfeKt_B_001-128.syx`
- Authors: Manuel Schleis, Alan Marcero, Sete
- Separate redistribution permission; see `resources/factory/CREDITS.txt`.
  The banks are not relicensed under AGPL-3.0-only or GPL-3.0-only.
