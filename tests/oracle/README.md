# 1.26 oracle comparison

This directory holds the automatic acceptance harness for the 1.26 engine
port.  It renders the same scenarios through

- the plugin's per-instance engine (`src/engine/`), and
- the read-only upstream 1.26 engine (`firmware/cleaner/engine/` in the
  firmware repository),

and compares the raw float32 output sample for sample.

The upstream sources are never modified.  `run_oracle.sh` compiles them into
`build/oracle/engine_upstream` with the plugin's engine configuration:

```
SY_FS=44100  SY_OPT=0  SY_OSC_CLEAN=0
SY_MAX_VOICES=128  SY_DELAY_FRAMES=32768  SY_UNI_CAP
HYB_RV_BITS=32
-ffp-contract=off -fno-fast-math -fno-math-errno
```

`osc_clean` is a runtime setting in the plugin build; the oracle is built with
`SY_OSC_CLEAN=0` and the corpus sets OSC CLEAN off.  The release plugin CLI is
built by CMake (`infekt_oracle_cli`) with the runtime option.  The strict target
`infekt_oracle_cli_osc0` compiles the plugin engine with `SY_OSC_CLEAN=0` and is
the exact-flag comparison:

```sh
PLUGIN_CLI=build/infekt_oracle_cli_osc0 tests/oracle/run_oracle.sh --no-build
```

Both paths are bit-identical to the upstream 1.26 oracle for the corpus.

## Usage

```sh
# Build the plugin CLI/corpus generator, compile the upstream oracle, generate
# the corpus and run every case.
tests/oracle/run_oracle.sh

# Re-run the existing corpus without rebuilding.
tests/oracle/run_oracle.sh --no-build

# One family of cases.
tests/oracle/run_oracle.sh --no-build --case arp
```

Results and per-case hashes are written to `build/oracle/results/`
(`hashes.tsv`).  The harness exits non-zero when any case differs.

## Corpus

`make_corpus.cpp` generates 343 scenarios:

- INIT;
- all 256 factory A/B patches, with their shimmer extension;
- targeted oscillator, FM, LFO, matrix, filter, pan, split, patch-version,
  arpeggiator, host-clock, reverb, chorus, envelope and unison patches;
- MIDI sequences for chords, legato, portamento, arp hold/swing/chord/random
  and host-BPM changes.

Each scenario is a text file; `engine_cli.c` documents the commands.  Patch
files are 256 raw bytes.  Shimmer and its twelve routes are part of the
scenario, as they are in the plugin state.

## Phase gate

`build/oracle/baseline_plugin_hashes.tsv` records the plugin render hashes at
the pre-port baseline (`f59b2f0`).  After a scaffolding phase that must not
change DSP behaviour, render the same corpus and compare the `plugin_sha256`
column; every hash must be unchanged.
