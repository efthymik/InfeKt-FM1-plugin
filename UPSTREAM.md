# Upstream

Engine source: InfeKt-FM1 by J0KERPACK.

- Repository: https://github.com/j0kerpack/InfeKt-FM1
- Engine source commit copied: `60c2af418217a6815f2a478ac4023113535ad840`
- Repository HEAD at copy time: `59faccf8da638added839c959cde0bd3ea1e256f`
- Engine directory: `firmware/cleaner/engine/`
- Licence: GPL-3.0-only, with the additional permission in `LICENSE-ADDITIONAL-PERMISSION.md`
  (the GPL text is in `LICENSE-GPL-3.0`; the plugin source is AGPL-3.0-only, see `LICENSE`)

The files in `src/engine/` are a copy of the upstream engine with one structural change: every
mutable value the upstream keeps in file-scope or function-local statics now lives in the engine
instance (`sy_synth`), and the public entry points take that instance explicitly. This is what lets
any number of plugin instances run side by side. The only functional addition is
`sy_set_max_voices` (the MAX VOICES limit). The engine arithmetic and tables are untouched; the INIT
patch and the reverb path render bit-identically to the upstream single-part build (see README).

VST3 SDK:

- Repository: https://github.com/steinbergmedia/vst3sdk
- Pinned commit: `3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96`
- Tag: `v3.8.1_build_84`
- Fetched by `tools/fetch_vst3sdk.sh`; not vendored into this repository.

The plugin does not include the FM-1 app layer (sequencer, drum machine, pattern launcher, panel UI,
patch manager). Those live in upstream `firmware/cleaner/fm1/`, not in `engine/`.
