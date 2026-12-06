# InfeKt-FM1 Plugin — Full 1.26 Engine Port Plan

**Status:** completed — the plugin engine is InfeKt-FM1 1.26.0
**Date:** 2026-12-07  
**Plugin repo:** `/mnt/hdd_ext4/Development/builds/InfeKt-FM1-plugin`  
**Firmware repo (read-only source):** `/mnt/hdd_ext4/Development/builds/InfeKt-FM1`

## 0. Baseline and target

| Item | Value |
|---|---|
| Plugin baseline | `f59b2f0` (verify `git rev-parse HEAD` before starting) |
| Plugin engine provenance | upstream engine commit `60c2af4` = **1.19.5** |
| Target upstream | `2b777c5` = **InfeKt-FM1 1.26.0** |
| Target engine directory | `firmware/cleaner/engine/` |
| Upstream host oracle | `make -C firmware/cleaner build/engine` |
| Transition type | **Full engine transition to 1.26.0** |

The plugin will have **one DSP path** after this work: 1.26. There will be no runtime
or release-time “old 1.19 sound” switch.

---

## 1. Final decisions

| # | Decision | Final choice |
|---|---|---|
| 1 | Port strategy | Surgical behaviour transplant into the plugin’s per-instance engine. **Not** a DSP rewrite and **not** a wholesale file copy. |
| 2 | Target | Full **1.26 engine** parity. |
| 3 | Legacy DSP | Removed. No legacy 1.19 sound path in the release. |
| 4 | Firmware app layer | Out of scope: USB host, Program Change, PLAY OVER, sequencer, drum machine, launcher, patch manager, settings migrations, panel UI. |
| 5 | Host clock | Keep DAW host BPM. No external MIDI clock transport. |
| 6 | Host-tempo adapter | Set `xclk_per`, `xclk_arp`, `xclk_pw`; set `xclk_ul = 1`. Do not run the MIDI-clock window state machine. |
| 7 | Arp phase lock | Not enabled in this port. Free-running arp relative to host tempo, as today. Exact lock would need synthesized 24-PPQN ticks and is a separate feature. |
| 8 | ARP HOLD | Port engine behaviour. The plugin UI already exposes `p132 ARP HOLD`. |
| 9 | ARP SWING | Port engine behaviour. The plugin UI already exposes `p134 ARP SWING`. |
| 10 | PLAY OVER | Excluded. App/sequencer feature, not a DAW-plugin requirement. |
| 11 | New plugin parameters | None. Keep the 256-byte patch plus shimmer extension; no state-schema change. |
| 12 | Patch compatibility | Keep byte format. Adopt 1.26 loading rules, including versions 5/6 and out-of-range bytes. No migration and no silent byte rewriting. |
| 13 | OSC CLEAN | Keep the plugin’s runtime option. Default remains off/ORIGINAL, matching the firmware build. |
| 14 | Engine latency | Keep plugin `opt = 0` (no firmware two-block latency). |
| 15 | State isolation | Every mutable engine value must live in the plugin instance. No new mutable file-scope or function-local statics. |
| 16 | Thread safety | Mandatory: concurrent multi-instance rendering must be bit-identical to solo rendering; TSAN clean. |
| 17 | Acceptance | **Automatic and oracle-based.** No manual DSP sign-off. |
| 18 | Oracle | Upstream 1.26 `build/engine`, same compiler/architecture/flags, matched settings. |
| 19 | Bit-identical | Exact same 32-bit float samples. Same platform/compiler/flags. Cross-platform uses tolerance/spectral checks. |
| 20 | “No regression” | No unintended wrapper/state/thread/performance regression. Sound changes are expected. Do not compare final DSP to 1.19. |
| 21 | Feature switches | Temporary compile-time slices during development only. Remove before release. |
| 22 | Phase order | Oscillators/tuning → FM → LFO/matrix/envelopes → filters/pan/split/patch load → arp/clock → effects → cleanup. |
| 23 | Performance gate | Measure per-instance CPU, worst-case reverb/shimmer and 64-instance load. |
| 24 | Release metadata | Update `UPSTREAM.md` to 1.26.0 / `2b777c5`; update `MANUAL.md` where behaviour changed. |
| 25 | Manual testing | UI/wrapper/host smoke test only, not a DSP approval gate. |

---

## 2. Scope

### In scope

- All changes under `firmware/cleaner/engine/` between `60c2af4` and `2b777c5`.
- Engine-level arp changes, including ARP HOLD and SWING.
- Host-BPM adaptation needed by the new engine code.
- Per-instance conversion of all new state.
- Regression tests, concurrency tests, oracle comparison, performance checks.
- Documentation and provenance updates.

### Out of scope

- `firmware/cleaner/fm1/` app layer.
- Sequencer, drum machine, launcher, patch manager, panel UI.
- USB MIDI host, Program Change/Bank Select, USB audio level, master volume/level meter.
- PLAY OVER.
- UNISON AUTO / voice-cap / latency policy from the firmware app.
- Firmware-only memory placement, dual-core, multi-part, `RV_SLOT`, prototypes and diagnostics.
- New plugin parameters or a new state schema.

---

## 3. Definitions

### 3.1 Parity

For the same patch, shimmer bytes, MIDI events, sample rate, block size and settings,
the plugin engine must produce the same output as upstream 1.26’s `build/engine`.

### 3.2 Bit-identical

The output samples are exactly the same 32-bit float values:

```cpp
memcmp(&plugin[i], &upstream[i], sizeof(float)) == 0
```

It is stronger than “same spectrum” or “null below −100 dB”. It requires:

- same engine rate (44.1 kHz for the plugin),
- same block size (128),
- same initial state and random seeds,
- same patch and shimmer bytes,
- same MIDI events at the same sample offsets,
- same settings: `SY_OPT=0`, `SY_OSC_CLEAN=0`, matching max voices, start budget and reverb mode,
- same compiler/architecture and flags: `-ffp-contract=off`, no fast-math.

Cross-platform bit identity is not guaranteed; use tolerance or spectral comparison there.

### 3.3 No regression

“No regression” means:

- no wrapper, state, patch, MIDI, resampler or editor regression;
- no new shared state, race, UB or crash;
- no unintended change outside the ported feature;
- no performance regression outside budget.

It does **not** mean the final DSP sounds like 1.19.

### 3.4 Automatic acceptance

Acceptance is decided by the oracle and the test gates, not by listening:

1. Final plugin engine == upstream 1.26 for the corpus.
2. Plugin VST3 path == plugin engine path.
3. Multi-instance and concurrent renders are isolated.
4. Existing tests and validator pass.
5. Performance is within budget.

Manual listening is only a smoke test for the plugin wrapper/UI.

---

## 4. Architecture constraints

- `EngineHost` owns one heap-allocated `sy_synth` per plugin instance.
- All mutable engine state lives in `sy_synth`, `sy_rv_t`, `sy_work_t`, `sy_voice_t` or `sy_vblk_t`.
- Public entry points keep taking the instance explicitly.
- Preserve the plugin’s existing fixes:
  - per-instance state refactor,
  - `sy_set_max_voices`,
  - `START_SPREAD` / voice-start budget,
  - host-boundary UB fixes,
  - state/patch wrapper,
  - resampling, `OSC CLEAN`, `REV FULL`, `FILT SMOOTH`, max voices.
- Do not replace `synth.c`, `sy_fx.c` or `sy_cln_rv.c` wholesale. Use upstream 1.26 as the behavioural reference and merge into the refactored sources.

### 4.1 Merge technique

For each engine file, use a three-way merge with:

- base: upstream `60c2af4`,
- ours: plugin’s refactored file,
- theirs: upstream `2b777c5`.

Resolve manually. For heavily rewritten functions, transplant the 1.26 function body and reapply the plugin’s per-instance macros/fields. Never copy a file without checking for new mutable globals/statics.

---

## 5. New shared state that must become per-instance

These are the most important thread-safety items introduced by 1.26.

| Upstream 1.26 item | Problem | Required treatment |
|---|---|---|
| `static float blepx_k` in `sy_voice.c` | File-scope mutable, set/restored around osc 3. Concurrent instances can cross-contaminate oscillator timbre. | Move to `sy_work_t` or pass as an argument through `blep_*` / `osc_*`. |
| `static float rv_bpm` inside `sy_fx.c` `fx_vals` | Static local shared by all instances. One instance’s host tempo can change another’s delay/reverb pre-delay. | Add `rv_bpm` to `sy_synth` or `sy_rv_t`. |
| `uint8_t sy_xclk_ul` | Global app flag. | Per-instance `xclk_ul`. |
| `volatile uint8_t sy_fx_why`, `volatile uint16_t sy_fx_wakes` | Diagnostic globals. | Per-instance, or omit. |
| `uint8_t hyb_rv_why` | Diagnostic global. | Per-instance, or omit. |
| `co_cmp_*` statics | Test-only `CO_CMP` build. | Do not enable in plugin builds. |
| `RV`, `RVS`, `RVL`, `rv_qc`, `rv_qk`, `hyb_rv_shm`, `hyb_rv_shl3`, `hyb_rv_arm`, `hyb_rv_opk` | Upstream globals, but plugin already has per-instance macros. | Preserve the plugin’s `s->rv...` macros. |
| `mx_*`, `job_*`, `pipe_*`, `sy_split`, `prof_*` | Firmware multi-part / dual-core / profiling state. | Excluded from the plugin build. |

### 5.1 New per-instance fields to add

Confirm names against the 1.26 source and the plugin’s existing `sy_synth` layout:

- `notes` (initialised to `TUNE_N0`)
- `xclk_wf`, `xclk_pw`, `xclk_wk`, `xclk_wl`, `xclk_lf`, `xclk_lw`, `xclk_lp`, `xclk_ls`
- `dl_bpm`
- `rv_bpm` (or equivalent reverb tempo field)
- `fx_age`
- `xclk_ul`
- `blepx_k` (in `sy_work_t` or equivalent)
- `sy_voice_t`: `glo`, split-pan `k2`, any new flags
- `sy_vblk_t`: `sx`, `sx0`, `sx1`, packed flags
- `sy_rv_t`: any new rest/diagnostic state

Initialise non-zero defaults explicitly in `sy_init`; do not rely on `memset` alone.

---

## 6. Phase plan

### Phase 0 — Baseline, oracle and corpus

**Goal:** make the target measurable before changing DSP.

Work:

1. Verify repo state:
   ```sh
   cd /mnt/hdd_ext4/Development/builds/InfeKt-FM1-plugin
   git status --short
   git rev-parse --short HEAD
   ```
2. Create a branch:
   ```sh
   git switch -c port/1.26-engine
   ```
3. Build the current plugin and run all existing tests.
4. Build the upstream 1.26 oracle:
   ```sh
   make -C /mnt/hdd_ext4/Development/builds/InfeKt-FM1/firmware/cleaner build/engine
   ```
5. Create a comparison harness that renders the same patch/note through:
   - current plugin engine,
   - upstream 1.26 `build/engine`.
   Match settings: `SY_FS=44100`, `SY_OPT=0`, `SY_OSC_CLEAN=0`, same max voices, start budget and reverb mode.
6. Build the corpus:
   - INIT patch,
   - all 256 factory A/B patches,
   - targeted FM, LFO, split/pan, serial 6, reverb damping, arp, v5/v6 and out-of-range patches,
   - MIDI sequences for chords, unison, legato, portamento, arp, host BPM changes.
7. Store per-case hashes/spectra and a manifest.

**Gate:** baseline tests pass; oracle renders are reproducible; corpus runs end to end.

### Phase 1 — State scaffolding only

**Goal:** add all new state and isolation without changing behaviour.

Work:

- Add the new fields to `sy_synth`, `sy_voice_t`, `sy_vblk_t`, `sy_rv_t`, `sy_work_t`.
- Convert the new globals/statics listed in section 5.
- Initialise new fields exactly as 1.26 does.
- Add a source/`nm` audit that fails on mutable engine globals/statics.
- Extend `multi_instance_test` to render concurrently on multiple threads and compare each instance to its solo render.
- Do not port DSP behaviour yet.

**Gate:** old plugin output is bit-identical with the new behaviour disabled; threaded multi-instance test passes; TSAN clean.

### Phase 2 — Oscillators, tuning and portamento

Port:

- osc 2’s own step response (`CO_O2_C1`, `CO_O2_C2`, `CO_FIR2`, `co_o2own`)
- osc 3 band-limiting and post-roll-off mix (`blepx_k`, `O3_POST`)
- osc 3 mode 1 gain and no-FM behaviour (`O3S_G`)
- fresh-voice phase lattice (`FRESH_LAT`)
- sub phase at init reset (`IPH_SUB`)
- tuning counter (`TUNE_N0`), stretch, DET2/DET3 scaling
- portamento law (`PORTA_TAU`, `PORTA_LEAD`, `glo`)

Files: `synth.c`, `sy_voice.c`, `sy_tables.c`, `sy_cln_osc.inc`, `sy_cln_osc.h`, `synth.h`, `sy_int.h`.

**Gate:** A/B against upstream for osc 2/3 alone, chords/unison, sub patches, glide sweeps and first-note tuning.

### Phase 3 — FM

Port:

- `FM_IA` law
- FM index summing for LFO 2 and velocity
- FM mode byte mapping 0–4 / 5–12 / 13–127
- mode 4 amount-only behaviour

Files: `sy_cln_fm.h`, `synth.c`.

**Gate:** FM modes 0–4, amount sweeps, LFO 2/velocity modulation and factory FM patches match upstream.

### Phase 4 — LFOs, envelopes and matrix

Port:

- key-trigger start phase
- LFO rate table and per-note factor (`LFO_TB`, `LFO_STEP`, `lfo_uf`)
- LFO 3 destination mapping
- LFO 1 tremolo in envelope mode
- key-triggered LFO in mode 1
- legato LFO restart (`leg_lfo`)
- matrix random sources 27+ (`MX_RND`, `mx_rnd_v`)
- patch volume under matrix (`patch_gain`, `pvol_mx`)
- decay/release 114–127 (`T60`)

Files: `synth.c`, `sy_tables.c`, `sy_part_head.inc`, `synth.h`.

**Gate:** LFO rate/phase, tremolo patches, random distribution, long envelopes and matrix volume match upstream.

### Phase 5 — Filters, pan, split and patch interpretation

Port:

- symmetric pan law (`PAN_SYM`, `pan_lq`)
- split-routing pan (`SPLIT_PAN`, `split_sh`, `split_pan`, `split_mix`)
- serial 6 band-pass correction (`BP6C`)
- out-of-range filter/saturation bytes (`F1M`, `SATT`)
- patch versions 5/6 loading (`OLD_V56`)

Files: `synth.c`, `sy_voice.c`, `synth.h`, `sy_int.h`.

**Gate:** pan sweep, split patches with/without unison, serial 6, bank B v6 patches and raw out-of-range bytes match upstream.

### Phase 6 — Arpeggiator and host clock

Port:

- gate quantisation (`ARP_QGATE`, `ARP_GK`)
- swing (`ARP_SWING`, `arp_sw`)
- chord timing (`ARP_CPEND`)
- random draw (`ARP_RND`, `arp_rdraw`)
- ARP HOLD and sustain interaction (`ped_release`, `ARP_HOLD_ON`)
- engine clock extraction (`sy_clock`, `sy_xclk_ul`) only as needed for host BPM

Host-BPM adapter:

```cpp
synth_->xclk_on  = 1;
synth_->xclk_per = framesPerTick;
synth_->xclk_arp = framesPerTick;
synth_->xclk_pw  = framesPerTick;   // new in 1.26
synth_->xclk_ul  = 1;               // CLK LOCK OFF
```

Do not run the 6/12/24-tick MIDI-clock window state machine. Do not enable arp phase lock.

**Gate:** arp patterns at multiple clocks/tempos, swing values, chord modes, ARP HOLD and host BPM changes match the agreed behaviour.

### Phase 7 — Effects

Port:

- chorus depth and mix (`CH_DEPTH`, `CH_MIX`)
- reverb damping A118 (`RV_DAMP`, `RVD_8`, `RVD_LF`, `RVD_G`, `rvd_seg`)
- reverb feedback through colour (`RV_FBCOL`)
- reverb parameter cache (`RV_PAR_GET`) and `RV_HELD`
- delay tempo glide (`XCLK_DL_GLIDE`)
- rate-reducer rest (`FXR_R9`)
- reverb/shimmer rest state (`rvs_quiet`, `rvs_still`, `hyb_rv_why` handling)

Files: `sy_fx.c`, `sy_cln_rv.c`, `sy_cln_rv.h`, `sy_int.h`, `synth.h`.

**Gate:** chorus depth/mix, reverb damping across rooms/decays/colours, feedback colour, host-BPM delay, idle/rest consistency and CPU match upstream or agreed behaviour.

### Phase 8 — Cleanup, docs and release

- Remove temporary feature switches; leave one 1.26 path.
- Update `UPSTREAM.md` to `2b777c5` / 1.26.0.
- Update `MANUAL.md` where behaviour changed.
- Update `README.md` if it describes old behaviour.
- Add the 1.26 reverb damping to the existing `p118` slot: a context control
  (delay LFO SHAPE combo, reverb DAMPING knob) in the JUCE editor and mockup,
  with no new parameter or state byte.
- Run the full test suite, validator, sanitizers and performance checks.
- Review the final diff for accidental 1.19 remnants.

**Gate:** Definition of Done below.

---

## 7. Test and oracle strategy

### 7.1 Oracle comparison

For each corpus case:

1. Render with upstream 1.26 `build/engine` at `SY_FS=44100`, `SY_OPT=0`, `SY_OSC_CLEAN=0`, matched max voices, start budget and reverb mode.
2. Render with the plugin engine host under the same conditions.
3. Compare raw float samples with `memcmp` or a hash.
4. Report the first differing block/frame and the maximum absolute difference.

At 44.1 kHz with resampling off, this is the strictest check. With resampling on at 48/96 kHz, compare the engine output before conversion or use tolerance.

### 7.2 Corpus

- INIT patch.
- All 256 factory A/B patches.
- Targeted feature patches:
  - osc 2 alone, osc 3 modes 1–3, sub, ring, noise
  - FM modes 0–4, LFO 2 and velocity FM
  - LFO 1/2/3 triggers, envelope mode, legato
  - matrix random sources, matrix volume
  - pan sweep, split routing with/without unison
  - serial 6 band-pass, out-of-range mode bytes
  - v5/v6/v7 patch versions
  - reverb damping, colour, feedback, shimmer
  - arp patterns, swing, hold, chord mode, random mode
  - long decay/release 114–127
  - portamento modes and intervals
- MIDI sequences:
  - chords, unison, legato, mono modes
  - sustain pedal and panic
  - host BPM changes and ramps
  - arp clock/tempo changes
- Rates: 44.1 kHz, 48 kHz, 96 kHz; resampling off/low/medium/high.
- Voices: 1, 32, 128; unison 1–12.

### 7.3 Existing plugin tests

Run all `infekt_*` tests from `BUILDING.md`, plus the JUCE processor test and VST3 validator.

### 7.4 New tests to add

- `ab_upstream_126_test` (or a script) for the oracle corpus.
- Concurrent multi-instance test.
- Feature-specific regression tests for the ported slices.
- A mutable-static audit check.
- Optional: adapt upstream host tests (`xclk`, `arphold`, `fmfuzz`, `spread`, `shed`, `tail`, `shimtest`) where they apply to the plugin build.

---

## 8. Thread safety and state isolation

Mandatory checks:

- No mutable file-scope or function-local statics in `src/engine/`.
- All new state lives in the instance.
- `sy_init` initialises every new field.
- Concurrent multi-instance test: N instances on N threads, each bit-identical to its solo render.
- TSAN build of the engine-host tests.
- ASan/UBSan for the full corpus.
- Review every new `static` introduced by the port; classify as `const`/test-only/forbidden.

Special attention:

- `blepx_k` (osc 3 BLEP weight)
- `rv_bpm` (reverb/delay tempo)
- `sy_xclk_ul`
- diagnostics (`sy_fx_why`, `sy_fx_wakes`, `hyb_rv_why`)
- reverb macros (`RV`, `RVS`, `RVL`, `rv_qc`, `rv_qk`)
- random sources (`MX_RND`, `arp_rdraw`, `fx_age`)

---

## 9. Performance

Measure before and after:

- CPU per instance on a representative patch.
- Worst-case reverb + shimmer.
- 64 concurrent instances.
- Worst-case FM/osc 3/unison.
- Denormal/rest behaviour after long silence.

Budget:

- No worse than the current plugin outside agreed tolerances.
- Reverb damping is parameter-only; verify no per-sample cost regression.
- New osc 2/osc 3 paths may add small per-block cost; measure.
- Rest changes should reduce idle CPU, not increase it.

---

## 10. Risks and mitigations

| Risk | Mitigation |
|---|---|
| New upstream globals/statics break multi-instance safety | Convert before DSP port; static audit + TSAN + concurrent test. |
| Big-bang `synth.c` copy loses plugin fixes | Slice-by-slice transplant; never copy whole files. |
| Host BPM adapter changes arp timing | `xclk_ul=1`, no arp lock; test host tempo ramps. |
| Arp code rewrite introduces timing regressions | Port upstream tests; corpus at multiple clocks/tempos. |
| `OLD_V56` changes factory bank B sound | Accept as 1.26 behaviour; verify no silent/unstable patches. |
| `pvol_mx` makes previously silent patches audible/loud | Headroom/clipping tests; inspect output peaks. |
| Reverb damping/rest changes tails | Compare decay/level, test `REV FULL`/HALF, idle rest. |
| Cross-platform bit identity impossible | Same-platform bit identity; tolerance elsewhere. |
| New state grows `sy_synth` | Heap allocation per instance; check memory and `sizeof`. |
| Temporary feature switches leak into release | Phase 8 removes them; CI grep. |

---

## 11. Definition of Done

- [x] Final plugin engine matches upstream 1.26 for the agreed corpus on the same platform/flags.
- [x] Plugin VST3 path matches the plugin engine host path.
- [x] No mutable engine globals/statics; static audit passes.
- [x] Concurrent multi-instance test passes; TSAN/ASan/UBSan clean.
- [x] All existing `infekt_*` tests pass.
- [x] JUCE processor test passes.
- [x] VST3 validator passes 47/47.
- [x] State save/load and patch round-trips unchanged.
- [x] Resampling Off/Low/Medium/High tested at 44.1/48/96 kHz.
- [x] Host BPM tested at multiple tempos and tempo ramps.
- [x] ARP HOLD/SWING functional through the existing UI controls.
- [x] No legacy 1.19 DSP path or temporary feature switches remain.
- [x] `UPSTREAM.md` pinned to 1.26.0 / `2b777c5`.
- [x] `MANUAL.md` and `README.md` updated where behaviour changed.
- [x] Performance within budget.
- [x] Manual smoke test of editor/wrapper only.

---

## 12. Prompt for the new session

Copy the block below into the new session.

````markdown
You are continuing the InfeKt-FM1 plugin project. Read this first, then inspect the repos before changing anything.

## Context

- Plugin repo: `/mnt/hdd_ext4/Development/builds/InfeKt-FM1-plugin`
- Firmware/source repo (read-only): `/mnt/hdd_ext4/Development/builds/InfeKt-FM1`
- Plugin baseline: `f59b2f0` (verify with `git rev-parse --short HEAD`)
- Plugin engine provenance: upstream `60c2af4` = 1.19.5
- Target: upstream `2b777c5` = InfeKt-FM1 1.26.0
- Target engine directory: `firmware/cleaner/engine/`
- Full plan and decisions: `PORTING-1.26.md` in the plugin repo

## Goal

Fully transition the plugin’s engine to 1.26.0. One DSP path only. No legacy 1.19 sound path. This is a behaviour backport into the plugin’s existing per-instance engine, not a DSP rewrite and not a wholesale file copy.

## Non-negotiable constraints

- Keep all mutable engine state inside the plugin instance (`sy_synth`, `sy_rv_t`, `sy_work_t`, `sy_voice_t`, `sy_vblk_t`). No new mutable file-scope or function-local statics.
- Preserve the plugin’s existing per-instance refactor, `sy_set_max_voices`, `START_SPREAD`, host-boundary UB fixes, resampling, `OSC CLEAN`, `REV FULL`, `FILT SMOOTH`, max voices, state/patch wrapper and editor.
- Do not modify the firmware repo. Read it only.
- Do not add new plugin parameters or change the state schema.
- Host clock only: keep DAW host BPM. No external MIDI clock transport, no MIDI-clock window state machine, no arp phase lock. Set `xclk_per`, `xclk_arp`, `xclk_pw`; set `xclk_ul = 1`.
- ARP HOLD and ARP SWING must work; the UI controls already exist (`p132`, `p134`).
- PLAY OVER and the firmware app layer are out of scope.
- No manual DSP sign-off. Acceptance is automatic and oracle-based.

## Acceptance

1. Feature-off/unchanged wrapper paths must not regress.
2. Final plugin engine must be bit-identical to upstream 1.26 `build/engine` for the corpus, on the same compiler/architecture/flags, with matched settings (`SY_FS=44100`, `SY_OPT=0`, `SY_OSC_CLEAN=0`, same max voices/start budget/reverb mode).
3. Plugin VST3 path must match the plugin engine host path.
4. Concurrent multi-instance rendering must be bit-identical to solo rendering; TSAN/ASan/UBSan clean.
5. All existing tests, JUCE processor test and VST3 validator 47/47 pass.
6. Performance within budget.

## Method

Work in phases. Commit per phase. Run the gate before moving on. Do not big-bang copy `synth.c`, `sy_fx.c` or `sy_cln_rv.c`.

1. Phase 0: verify baseline, build current plugin, build upstream 1.26 oracle (`make -C .../firmware/cleaner build/engine`), create comparison harness and corpus.
2. Phase 1: add new per-instance state and convert new upstream globals/statics. No DSP behaviour change. Add concurrent multi-instance test and static audit.
3. Phase 2: oscillators, tuning, portamento.
4. Phase 3: FM.
5. Phase 4: LFOs, envelopes, matrix.
6. Phase 5: filters, pan, split, patch interpretation.
7. Phase 6: arpeggiator and host clock.
8. Phase 7: effects and reverb/shimmer.
9. Phase 8: remove temporary switches, update docs/UPSTREAM pin, full hardening.

## Critical thread-safety items

Convert or remove:

- `static float blepx_k` in `sy_voice.c`
- `static float rv_bpm` inside `sy_fx.c` `fx_vals`
- `uint8_t sy_xclk_ul`
- `sy_fx_why`, `sy_fx_wakes`, `hyb_rv_why`
- test-only `co_cmp_*`

Preserve the plugin’s per-instance reverb macros (`RV`, `RVS`, `RVL`, `rv_qc`, `rv_qk`, `hyb_rv_shm`, `hyb_rv_shl3`, `hyb_rv_arm`, `hyb_rv_opk`).

## First actions

1. Read `PORTING-1.26.md`.
2. Inspect `git status`, current HEAD, `UPSTREAM.md`, `BUILDING.md`, `src/engine/` and `tests/`.
3. Build the current plugin and run the existing tests.
4. Build the 1.26 oracle and create the comparison harness/corpus.
5. Start Phase 1 only after the baseline and oracle are reproducible.

Do not start with a wholesale file replacement. If a merge conflict or an unclear upstream change appears, stop and report the exact file/function and the options.
````

---

## 13. Quick command reference

```sh
cd /mnt/hdd_ext4/Development/builds/InfeKt-FM1-plugin

# current baseline
git status --short
git rev-parse --short HEAD

# build plugin and tests
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)" -- -k 0

# upstream oracle
make -C /mnt/hdd_ext4/Development/builds/InfeKt-FM1/firmware/cleaner build/engine

# plugin tests
for t in render state state_extension ab_plugin midi patch factory_render \
         factory_plugin voices input multi_instance events resampler robustness; do
    echo "== infekt_${t}_test"
    ./build/infekt_${t}_test || echo "FAILED: $t"
done

# VST3 validator
./build/bin/Release/validator build/VST3/Release/InfeKt-FM1.vst3
```
