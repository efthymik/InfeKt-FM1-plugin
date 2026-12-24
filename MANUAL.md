# InfeKt-FM1 — Player's Manual

A practical guide to the instrument for people who already know their way around a subtractive synth. It covers what every control does, how the signal actually flows, and — where it matters — how this instrument differs from the Virus A/B/C line that inspired it.

There is no "what is a filter" here. There is also very little maths. Where a number is useful (a time, a range, a law) it is given; where the exact curve matters more than the number, the shape is described instead.

Everything below was written by reading the engine's source: it describes what the code computes, not a bench measurement of a hardware unit.

> **Reading the boxes.** A box marked **WHY** explains the reasoning behind a design choice or a piece of behaviour worth explaining. A box marked **NOTE** flags something that will surprise you if you know the Virus. You can skip both on a first pass.

---

## Contents

1. [What this instrument is](#1-what-this-instrument-is)
2. [The signal path](#2-the-signal-path)
3. [Oscillators](#3-oscillators)
4. [Filters](#4-filters)
5. [Envelopes and velocity](#5-envelopes-and-velocity)
6. [LFOs](#6-lfos)
7. [The modulation matrix](#7-the-modulation-matrix)
8. [Arpeggiator](#8-arpeggiator)
9. [Effects](#9-effects)
10. [Voice and performance](#10-voice-and-performance)
11. [Patches, state and the raw bytes](#11-patches-state-and-the-raw-bytes)
12. [Relationship to the Virus, and port notes](#12-relationship-to-the-virus-and-port-notes)
13. [Appendix A — parameter reference](#appendix-a--parameter-reference)
14. [Appendix B — delay and clock tables](#appendix-b--delay-and-clock-tables)
15. [Appendix C — modulation destinations](#appendix-c--modulation-destinations)

---

## 1. What this instrument is

InfeKt-FM1 is a two-oscillator-plus-sub virtual-analogue synth (with a third oscillator in reserve) and a Virus-style front panel: shape-morphing oscillators, two filters with four routings, two envelopes, three LFOs, a nine-slot modulation matrix, an arpeggiator and a full effects chain.

> **What this plugin is.** The plugin's DSP is the FM-1's own firmware, compiled natively: a port, not a reimplementation of the DSP — the arithmetic is the firmware's, and the plugin adds no modelling layer of its own. Everything in this manual is what that code computes — the curves, tables and laws are the engine's own. No claim is made that any of it is a verified match to a particular hardware unit; where this manual compares the FM-1 with the Virus, it is about workflow and character, not equality.

It is **one part, monotimbral**. One instance = one patch = one stereo output. There is no part B, no split/layer between parts, no multitimbral MIDI. If you want a bass and a lead, use two instances — each one is completely independent.

The engine runs at **44.1 kHz** — the rate it is designed for — or at the host rate when `RESAMPLING` is Off, converting on the way in and out. This is deliberate: the reverb and shimmer count time in frames, not seconds, so they only sound as designed when the engine runs at 44.1 kHz.

> **WHY** The rest of the engine (oscillators, filters, envelopes, LFOs, chorus, delay, phaser, EQ) is rate-correct and would run at any rate. The reverb network is not: its delay lengths, decay coefficients and modulation are fixed frame counts. Running it at 48 kHz makes it about 8% shorter and brighter, at 88.2/96 kHz half as long and an octave brighter. Rather than let the reverb drift, the whole engine is pinned to 44.1 kHz and resampled.

There is **no intermediate rate and no per-effect rate setting**: the whole engine is either at the host rate or at 44.1 kHz. Choosing the converter's quality is the only freedom; the rate itself is a fixed decision, and the reason is the reverb.

**Resampling** (ARP / SETTINGS page) selects the converter:

| Mode | What it does | Latency at 48 kHz |
|---|---|---|
| Off | the engine runs at the host rate — the voice path is then exact at the host rate, but the reverb and shimmer run fast: shorter and brighter, at 96 kHz half the decay time and an octave up | 128 |
| Low | 60 dB rejection, gentle | 158 |
| Medium | 80 dB | 176 |
| High (default) | 100 dB, passband to 20 kHz | 216 |

At 44.1 kHz no mode converts anything; the output is bit-identical to the host-rate engine. The 128-frame floor is the block pipeline, not the converter: the input bus and MIDI are quantised to the engine's 128-frame block, and the host is told about it so plugin delay compensation lines everything up.

**HOST BPM** (ENGINE section, ARP / SETTINGS) follows the DAW tempo when the host supplies one; with it off, or with no host BPM available, the patch's `TEMPO` drives the internal clock. It applies to the arpeggiator, LFO 1–3 and clocked FX. It is tempo following only: arp steps and LFO phase are not locked to the DAW bar. The switch is saved with the project.

**Max voices** is a host parameter (OSC / FILTER page → VOICE), 1 to 128, default 32. **Max voices = 1 is true mono** — the same thing as MONO 1 in KEY MODE.

---

## 2. The signal path

```
  per voice, per note:

    OSC 1 ─┐
    OSC 2 ─┼─► MIXER ─► FILTER 1 ─► SATURATION ─► ROUTING ─► FILTER 2 ─► AMP / PAN ─┐
    OSC 3 ─┤  (levels,                                                            │
    SUB   ─┤   balance,                                                           │
    NOISE ─┤   ring)                                                              │
    RING  ─┘                                                                      │
                                                                                 ▼
  shared, once per instance:

    INPUT ─► DISTORTION ─► CHORUS ─► DELAY / REVERB (+ SHIMMER) ─► PHASER ─► EQ ─► BOOST ─► OUTPUT
```

(The SIGNAL FLOW panel on the EFFECTS page shows the shared chain, in that order.)

Everything before the distortion is **per voice**: each note has its own oscillators, sub, noise, ring modulator, two filters, saturation stage and envelopes. Everything from the distortion onwards is **one shared stereo chain** for the whole instrument.

The panel mirrors this. The OSC / FILTER page is the voice; the EFFECTS page is the shared chain. The SIGNAL FLOW panel on the EFFECTS page draws the same order.

The full per-voice chain, in the order it runs:

1. Oscillators 1, 2, 3, sub, noise, ring modulator — mixed with OSC BALANCE and the level knobs.
2. Filter 1 (digital state-variable, or one of the two analogue ladder modes).
3. Saturation stage (post filter 1, pre filter 2).
4. Filter 2, and the routing/balance network that decides how the two filters combine.
5. Amp envelope, velocity, unison level/pan, panorama.

> **NOTE** Saturation sits **after filter 1 and before filter 2**. That is a big part of the character: in PARALLEL the saturation colours only the filter-1 branch; in SER 4/6 it feeds filter 2; in SPLIT it colours the left side only.

---

## 3. Oscillators

The oscillator section is the heart of the instrument and the part most likely to confuse a Virus user, because the two character controls — **SHAPE** and **WAVE** — are not the same kind of thing.

### 3.1 SHAPE — the continuous morph

SHAPE is a single 0–127 control that continuously morphs the waveform:

| SHAPE | Waveform |
|---|---|
| 0 | sine |
| 1 … 63 | sine blending into a band-limited saw |
| **64** | **saw** |
| 65 … 126 | saw blending into a pulse |
| **127** | **square** (a 50% pulse, at PW 0) |

The morph is continuous, and the level follows the engine's level curve rather than being held constant: the sine end is the loudest (about 5 dB above the saw), the saw at 64 is the quietest point, and the pulse end comes back up by about 2 dB. It is a smooth, click-free sweep — but expect the saw to be the "thin" part of the travel, not the sine.

> **WHY** Below 64 the oscillator is "waveform + a share of a falling saw", with the saw's share rising to 1. Above 64 the second saw is subtracted from the first, which narrows a pulse out of the saw. That is why 64 is a saw and 127 is a square: they are the two natural endpoints of that construction.

### 3.2 WAVE — what SHAPE morphs *from*

WAVE chooses the base waveform that the SHAPE morph starts from. It is not a second morph; it replaces the "sine" in the description above.

| WAVE | Waveform |
|---|---|
| 0 | sine |
| **1** | triangle (in phase with the sine, level matched) |
| 2 … 63 | one of **62 designed waves** |
| **64** | narrow pulse (2% duty), oscillator 1 only — on oscillator 2 this value falls back to sine |

So:

- WAVE 0 + SHAPE 64 = saw.
- WAVE 1 + SHAPE 0 = triangle.
- WAVE 12 + SHAPE 0 = designed wave 12.
- WAVE 12 + SHAPE 64 = saw (the wave share is full-faded at 64).
- WAVE 12 + SHAPE 100 = pulse; above 64 the wave is gone entirely and only saw/pulse remain.

That last point is the useful one: **the shape morph always pulls towards saw and pulse**, whatever WAVE is set to. If you want the pure designed wave, keep SHAPE at 0.

**The 62 waves** are this engine's own tables, designed from a coarse character sheet — octave-band energies and descriptive words — not from a table of harmonic amplitudes and phases. Each wave is defined by its energy per octave band (three octaves up from the fundamental), a brightness/smoothness bias, an odd/even harmonic balance, and a seeded phase set. They are then rendered as band-limited tables from 64 harmonics down to 1, selected by pitch so that the top harmonic stays below Nyquist.

Character families you will find in there:

- **Odd-dominant** waves (hollow, clarinet-ish, square-adjacent).
- **Even-dominant** waves (octave-rich, brighter, more "organ" than "reed").
- **Dense/buzzy** waves with seeded jitter in the upper bands (metallic, noisy-vocal).
- **Smooth/few-harmonic** waves (near-triangle, near-sine with a small tilt).
- **Formant-shaped** waves where an inner band dominates — these are the ones that sound like vowel or nasal colour rather than a conventional waveform.

Two practical warnings:

1. **Levels vary a lot between waves.** Some of the 62 are close to the sine in level; a few are dramatically quieter. This is inherent to the wave set, not a bug. If a wave seems to vanish, check the oscillator's level against a sine at the same settings before assuming something is broken.
2. **Waves are pitch-dependent in brightness.** They are band-limited by pitch, so a wave that sounds bright and buzzy at C2 will thin out as you play up. That is correct behaviour, not a fault.

> **NOTE** The Virus's wave list and this list are not the same set. The names/numbers here are this instrument's own. Treat WAVE 2–63 as 62 colours to explore rather than as a mapping to any specific Virus ROM.

### 3.3 PW — pulse width

PW sets the width of the pulse produced by the SHAPE morph above 64 (and the duty of the narrow-pulse wave).

- **PW 0** = square (50% duty) — this is why SHAPE 127 with PW 0 sounds like a hollow square.
- Increasing PW moves the duty away from 50%, thinning the sound and adding even harmonics.
- At the extreme the pulse becomes very narrow and quiet — that end of the knob is more useful as a modulation destination than as a static setting.

PW is a classic LFO 1 destination (`LFO 1 > PW`), and the modulation depth is strong — 2 PW steps per amount step — so small amounts are enough for a wide PWM sweep.

### 3.4 SEMITONE, DETUNE and KEYTRACK

**SEMITONE** (oscillator 1 and 2) is ±63 in the parameter, clamped in the engine to ±48 semitones.

These transpositions run on a **just-intonation table**, not equal temperament: the engine converts semitone offsets through ratios of 17/16, 9/8, 6/5, 5/4, 4/3, 7/5, 3/2, 8/5, 5/3, 7/4, 15/8, interpolated by cents. A fifth is a true 3:2, a fourth a true 4:3, a major third a true 5:4.

> **WHY** This is how the engine behaves, and it is why a fifth on oscillator 2 beats less than you expect. If you use SEMITONE for interval stacking you get slightly purer intervals than 12-TET — and, correspondingly, slightly different beating against a 12-TET tuning reference. For octave-only stacks it makes no difference.

**DETUNE** (oscillator 2 only) is a fine detune. It is not a static cents offset: the detune **narrows as you play up the keyboard**, so a fat bass setting stays fat without turning into a siren in the top octave. That is why detuned patches stay playable across the range.

**KEYTRACK** (both oscillators, default +32 displayed) is a pitch-tracking multiplier, not a percentage in the usual sense:

| Displayed | Actual tracking |
|---|---|
| −64 | pitch falls as you play up (inverted, 2×) |
| 0 | fixed pitch (the oscillator ignores the keyboard: the same pitch whatever key you play) |
| **+32** | **normal 1:1 tracking (the default)** |
| +63 | ~2× tracking (an octave of keyboard becomes nearly two octaves) |

So "0" is not "normal" here and "+32" is not "half". This trips up almost everyone once. If an oscillator plays a fixed pitch, someone has set KEYTRACK to the centre.

### 3.5 SYNC

`SYNC 2 > 1` hard-syncs oscillator 2 to oscillator 1: oscillator 2's phase is reset every time oscillator 1 wraps. Classic sync timbres come from detuning or modulating oscillator 2's pitch while sync is on.

Detail that matters in practice: the sync is not phase-perfect for every waveform. The pulse and sine components keep exact phase; the saw component lags by a few samples after each reset, which is what gives this sync its slightly softer, less "zipper" edge compared with a mathematically ideal hard sync.

Sync responds very well to:
- a slow LFO or envelope on OSC 2 PITCH (via the matrix),
- filter envelope → pitch (`FE PITCH`),
- the mod wheel on OSC 2 SEMITONE.

### 3.6 FM

Oscillator 2 can be frequency-modulated. `FM AMT` is the depth; `FM MODE` chooses the modulator:

| Mode | Modulator | Character |
|---|---|---|
| **FM 1** | a unipolar triangle derived from oscillator 1's phase | pitch-locked "hard" FM, the modulator always the same shape regardless of oscillator 1's waveform; the classic metallic sweep |
| **FM 2** | the same triangle, bipolar | as above, symmetrical — cleaner sidebands, less pitch drift |
| **FM 3** | oscillator 1's actual output, inverted, one sample late | true cross-modulation: the timbre follows oscillator 1's shape, so SHAPE and WAVE on oscillator 1 become FM timbre controls |
| **NOISE** | filtered noise | rough, breathy, atonal FM; the noise colour shapes it |
| **INPUT** | the audio input | external audio as modulator — vocoder-adjacent, only meaningful with an input routed |

Because FM 3 uses oscillator 1's real waveform, changing oscillator 1's SHAPE (or its WAVE) changes the FM timbre directly. With sync on and FM 3, the two interact: the modulator is the pre-sync oscillator, the carrier the synced one.

`FE>FM` adds filter-envelope amount to the FM depth — the standard way to get a bright "zap" at the attack that settles into a stable tone.

**The depth is an index.** The amount, `FE>FM`, LFO 2's `>FM` and the velocity FM amount are summed as modulation indices, not as raw amounts, and the sum is held within 0…32. The amount's law is the 1.26 measured curve (1 at 32, 4 at 64, 8 at 96, 16 at 127). `FM MODE` bytes above 12 read as FM 1; 5–12 read as INPUT. INPUT uses the amount alone (LFO 2 and velocity do not move it).

> **NOTE** At high FM amounts the sidebands will alias; there is no anti-aliased FM here, by design. Some of the classic Virus FM sounds rely on that edge. If it is too much, back off the FM amount or use FM 1/2 rather than FM 3.

### 3.7 OSC 3

A third oscillator, with its own mode, level, semitone and detune:

| Mode | What it does |
|---|---|
| OFF | off |
| **SLAVE** | a second copy of oscillator 2 with the detune mirrored (oscillator 2 goes +d, this one −d), 0.6 dB louder. This is the "one knob makes it huge" mode. |
| SAW, SQUARE, SINE, TRI | a plain waveform at its own pitch |
| WAVE 2 … 64 | any of the designed waves |

The SLAVE mode is the interesting one: with oscillator 2 detuned and oscillator 3 in SLAVE, you get a symmetric three-oscillator stack from one detune control.

OSC 3 has its own volume and its own semitone/detune, and the detune narrows with key like oscillator 2's. It is not affected by oscillator 2's sync.

On the panel the OSC 3 mode stepper is labelled **WAVE**. Its adjacent **CURVE** scope previews the selected mode/wave (empty in OFF, a dual-wave symbol in SLAVE, the mirrored OSC 2 shape in SLAVE); clicking the scope or stepper opens the visual wave/mode picker.

### 3.8 SUB

One octave below oscillator 1.

- **SUB SHP 0** = square, **1–127** = triangle. There is no crossfade between them; it is one or the other.
- The sub is **full-band**, not band-limited. That is why it has more bite than a polite sub oscillator: its harmonics reach up and interact with the filter instead of sitting below everything.
- The level law is the same as the ring modulator's curve, not a straight line — most of the useful range is in the upper half of the knob.

> **NOTE** With the ring modulator on (any value ≥ 1), the sub is routed with oscillator 1's side of the balance and through the oscillator volume once more. It is a quirk, and it is the reason a patch with ring + sub changes level when you move OSC BALANCE in a way that a patch without ring does not.

### 3.9 NOISE

A noise source with a single colour control:

| N COLOR | Noise |
|---|---|
| −64 … −1 | low-passed, closing down to a dark rumble |
| **0** | **white** |
| +1 … +63 | high-passed, opening up to a thin hiss |

(The panel shows this as a bipolar control; the raw patch byte is 0–127 with 64 = white.)

The two halves are different filters (low-pass below, high-pass above), and the level is compensated per colour so the change reads as timbre rather than volume: as you turn away from the middle the noise is filtered harder and its gain is raised to compensate. The dark end is a deep, distant rumble; the bright end is a thin hiss with the body removed.

### 3.10 RING

A ring modulator producing the product of oscillator 1 and oscillator 2. The level knob is the amount; the timbre depends entirely on what the two oscillators are doing.

Useful recipes:
- Two sines a fifth or a non-integer interval apart → clangorous, bell-like.
- Oscillator 1 sine, oscillator 2 saw, ring high → a bright, metallic saw-with-sidebands.
- Ring with oscillator 2 sync'd and swept → the classic screaming ring lead.

The ring's own gain follows the oscillators' shapes with a fixed power law, so the product level tracks the oscillator levels instead of jumping when you change SHAPE.

### 3.11 OSC BALANCE

A continuous balance between oscillator 1 and oscillator 2:

| BALANCE | Result |
|---|---|
| 0 | oscillator 1 only |
| **64** | **both, each at −2 dB** |
| 127 | oscillator 2 only |

It is not a linear crossfade and not a constant-power law either — it is the engine's own balance curve, applied to each oscillator's level separately. In practice: the centre is slightly quieter than the ends, and the transition is smooth and even.

Oscillator 3, the sub and the noise are **not** part of the balance; they have their own levels. (Except: with ring on, the sub rides the balance — see 3.8.)

### 3.12 OSC VOL and the saturation link

OSC VOL is the oscillator section's output level. It has two jobs:

1. It sets the level going into the filters.
2. **Above its midpoint (64) it drives the filter saturation stage.** Drive = (OSC VOL − 64) / 63.

That second job is easy to miss and is one of the most useful things in the instrument: with a saturation type selected, OSC VOL becomes the drive control. Below 64 you get clean; above 64 you push the saturator harder. Because it is post-filter-1 saturation, the filter's own resonance interacts with it.

### 3.13 Unison

Unison stacks multiple detuned copies of each note.

| Control | Range | Meaning |
|---|---|---|
| VOICES | OFF, 2 … 12 | how many copies of each note |
| DETUNE | 0 … 127 | spread in cents; narrows with key |
| SPREAD | 0 … 127 | stereo spread of the copies |
| LFO PH | −64 … +63 | phase offset between the copies' LFOs (for unison PWM and vibrato that is not in lockstep) |

Each note takes its unison count **from the voice pool**; there is no automatic reduction here. A twelve-voice unison with a five-note chord asks for sixty voices — with MAX VOICES at 32 you will hear notes being stolen. Plan for it: either drop the unison when playing chords, or raise MAX VOICES. The panel will not display more than 12 unison voices even if a patch byte asks for more.

**SPREAD** is not a simple panner offset. The spread follows the pan: at centre the voices spread symmetrically; as you pan the patch to one side the voices converge on that side; at hard left or right every unison voice sits at the same side. The practical result is that panning a wide unison sound works as expected instead of clamping.

### 3.14 PHASE and PUNCH

**PHASE** sets the oscillators' starting phase at note-on. At 0 the oscillators start at their natural phases; as you raise it the attack transient changes character — useful for making repeated notes identical (a tight, machine-like attack) or deliberately varied.

**PUNCH** adds a short transient at the start of the note, derived from the oscillators' own waveform sign at the first frame, scaled by the oscillator volume and the pitch. At 64 (default) it is neutral. It is not a separate click generator: it is an emphasis of the first cycle.

> **NOTE** PUNCH interacts with very high SHAPE values under a non-zero PHASE: the transient's sign is inverted there. That is how the engine is built, not an accident.

---

## 4. Filters

Two filters, four routings, and a saturation stage between them.

### 4.1 Filter 1 — modes

| Mode | Type |
|---|---|
| **LP** | low-pass, 2-pole (12 dB/oct) |
| **HP** | high-pass, 2-pole |
| **BP** | band-pass, 2-pole, level-compensated across the resonance range |
| **BS** | band-stop / notch, 2-pole |
| **MUTE** | silent (useful as a routing tool — e.g. parallel with only filter 2 audible) |
| **ANALOG 2** | 2-pole analogue-style ladder filter |
| **BYPASS** | no filtering (dry oscillator mix) |
| **ANALOG 4** | 4-pole analogue-style ladder filter |

The digital modes are a state-variable topology: LP/HP/BP/BS come from the same two integrators with different output taps. The band-pass is level-compensated per resonance value, following the engine's own law (which is piecewise, with breaks every 16 resonance steps) — so a band-pass at high resonance does not collapse in level the way a naive SVF band-pass does.

The **analogue modes** are a different topology: a ladder with saturation inside the stages, its own input drive and output trim, and its own resonance-to-damping curve. They sound and behave distinctly: fatter, more compressed at high resonance, with the resonance thinning the low end rather than sitting on top of it.

Two consequences of the analogue modes:

- **The filter saturation stage is bypassed** when filter 1 is in ANALOG 2 or ANALOG 4: the stage is switched off in those modes, so the SATURATION menu has no effect there. The ladder has its own saturation; stacking another stage after it would double up.
- **Filter 2 changes character**: with filter 1 in an analogue mode, filter 2 becomes a plain state-variable filter with its own damping per resonance, because the link between the two filters assumes the digital filter's passband behaviour.

### 4.2 Cutoff and resonance

**CUTOFF** is 0–127, mapped to roughly **24.75 Hz … 21.8 kHz** along a curve that is not a pure exponential — it flattens at both ends. Cutoff 127 sits at the top of the audio band; on a 44.1 kHz engine the very top values are limited to below Nyquist.

**RESONANCE** is 0–127 and maps to Q values from about 0.70 up to 233. Two things follow:

- The curve is deliberately non-linear: the first half of the knob is musical filtering, the last quarter is where the filter starts to ring and then scream. Q 16 is around knob 96; past 112 it is in "long ringing / effectively self-oscillating" territory.
- **Passband loss rises with resonance.** At 0 there is none, at 64 about −4 dB, at 80 about −5.7 dB. This is why cranking resonance thins the sound instead of just adding a peak — it is the engine's behaviour and part of the character.

The filter does not protect you: at extreme resonance and high cutoff it will ring for a long time after the note ends, and it will pick up whatever is fed into it.

### 4.3 Filter envelope, polarity and keytrack

Each filter has its own `ENV AMT` (0–127) and `ENV POL` (POS/NEG). The envelope is the single shared filter envelope on the OSC / FILTER page.

**Negative polarity** inverts the envelope's action: a positive amount with NEG closes the filter on the attack instead of opening it. This is the standard way to get "plucked" filter behaviour without a second envelope.

**KEYTRACK** for the filters is a different scale from the oscillator keytrack — be careful:

- Filter keytrack is `displayed value / 64` × (key − KEY BASE) × 1.075 semitones of cutoff per key.
- **0 (displayed 0, raw 64) = no tracking.**
- **+63 (raw 127) = about 100% tracking** (cutoff follows the keyboard roughly one semitone per key).
- **KEY BASE** (default C2) is the pivot: the cutoff at that note is unchanged by keytrack.

So filter keytrack reads naturally as a percentage, while oscillator keytrack reads as half-percentages. They use different laws in the engine, and the panel does not hide that.

> **WHY** With the two filters linked, filter 2's keytrack is added on top of the linked cutoff. Leave it at 0 unless you deliberately want filter 2 to track double.

### 4.4 CUT LINK

With **CUT LINK on (default)**, filter 2's cutoff is an **offset from filter 1**, not an independent cutoff. The knob is bipolar, displayed −64 … +63, with 0 meaning "same cutoff as filter 1".

The offset curve is not linear:

| Value | Offset per step |
|---|---|
| 0 … 16 | 0.5 cutoff steps |
| 16 … 32 | 1.5 steps |
| 32 … 48 | 2 steps |
| 48 … 63 | 4 steps |

So the first part of the knob is fine-grained (good for subtle detuning between two low-passes or a tight notch) and the last part is coarse (good for a wide low/high parallel split). At the extreme the offset is over 120 cutoff steps — effectively "as far apart as possible".

With **CUT LINK off**, filter 2 has its own absolute cutoff in the same 24.75 Hz … 21.8 kHz range, and its own keytrack pivot.

### 4.5 Routing

`ROUTING` decides how the two filters are connected.

#### SER 4

Oscillator mix → filter 1 → filter 2 → out. Two 2-pole stages, so 24 dB/oct overall when both are low-pass. This is the default and the "normal" Virus sound.

**BALANCE** in serial is not a simple crossfade:

- **Below 64** (the lower half): you hear filter 1's output plus filter 2's output, with A = the share of filter 1. Filter 2 is still fed by filter 1. The curve is not linear: the first third of that half only shaves an eighth off filter 1, and most of the change happens between 32 and 64.
- **At 64**: filter 2 only, fully fed by filter 1.
- **Above 64**: filter 2 only, but its *input* blends from filter 1's output back towards the raw oscillator mix. At 127 filter 2 is fed directly by the oscillators.

That upper half is the interesting one: it lets you keep filter 2's character while removing filter 1's filtering from its input — a "filter 2 alone, but still coloured by where it sits in the chain" behaviour.

#### SER 6

As SER 4, but **filter 1 runs twice** (two passes, 4-pole) before filter 2 (2-pole). The two passes of filter 1 share a single damping curve, so the resonance behaves as one 4-pole filter rather than two stacked 2-pole resonances. Result: a steeper, more "solid" filter, with the resonance sitting lower and less peaky for the same knob position.

In ANALOG 2/ANALOG 4 modes, SER 6 has no extra pass — the ladder has its own slope.

#### PARALLEL

Both filters receive the **oscillator mix**, and their outputs are summed:

- **Constant-power balance**: at 64 both branches are at 0.5 (−6 dB) and the powers sum to 1; at the ends the surviving branch is at 0.707 (−3 dB) and the other is off.
- **Phase interaction is real.** Both branches see the same signal, so where the two responses cross they add or cancel. LP + HP at the same cutoff gives a band-ish/all-pass-ish shape with a bump or dip at the corner; LP + LP at the same cutoff stays a 2-pole low-pass, not a 4-pole; LP + BS gives a low-pass with a notch.
- **Saturation affects only the filter-1 branch** (it sits between filter 1 and filter 2).
- **Filter 1 BYPASS** turns the left branch into the dry oscillator mix — so PARALLEL with BYPASS + LP becomes a proper parallel dry/wet filter.
- **Filter 1 MUTE** silences the left branch, leaving filter 2 alone.

With CUT LINK on, the two filters track together, which makes PARALLEL the natural home for LP + HP (a movable band) and LP + BP (a low-pass with a resonant peak you can slide).

#### SPLIT

Not the same signal in both filters:

- Filter 1 hears **oscillator 1 + sub** → panned **left**.
- Filter 2 hears **oscillator 2 + noise** → panned **right**.

BALANCE is a stereo balance with gain compensation — each side is lifted to make up for the pan law (about +2 dB at centre, more at the ends). This is the routing to use when you want two genuinely different sounds from one patch — a saw bass on the left and a noisy lead on the right, from one key.

**Split panning (1.26).** The two sides are panned independently: filter 1's side and filter 2's side each follow the voice's PAN and the unison SPREAD. At PAN 64 with full spread they are hard left and right; at PAN 96 filter 1 is centred; at PAN 0 or 127 both sides sit on one side. With no unison, SPREAD still sets the width. The old fixed "filter 1 left, filter 2 right" description only holds at PAN 64 and full spread.

Because it is really two paths, the saturation stage colours only the **left** side — filter 1's branch — which is exactly what you want from a split: a distorted bass on the left with a clean(er) lead on the right.

### 4.6 Saturation

`SATURATION` is a single type menu, placed after filter 1. The drive comes from **OSC VOL above 64** (see 3.12).

| Type | Character |
|---|---|
| OFF | clean |
| LIGHT | gentle soft-knee, asymmetric |
| SOFT | more compression, rounder |
| MIDDLE | obvious drive, still musical |
| HARD | heavy soft-clipping, thick |
| DIGITAL | hard clip — square edges, aggressive |
| SHAPER | sine-wavefolder — harmonic sweep as drive rises, wild |
| RECTIFY | asymmetric rectifier with DC blocking — octave-up, "fuzz" character; at high drive it becomes a full-wave rectifier |
| BIT RED | bit-depth reduction — gritty, quantisation noise |
| RATE RED | sample-rate reduction — aliasing, digital grit |
| RATE+FLW | rate reduction whose rate follows the keyboard |
| LOWPASS | a low-pass as a saturator: rounding the edges rather than clipping |
| LP+FLW | as above, corner follows the keyboard |
| HIGHPASS | high-pass "saturation": thinning and brightening |
| HP+FLW | as above, corner follows the keyboard |

Types 1–4 (LIGHT…HARD) are the same family with progressively harder curves, defined separately for the positive and negative half-waves, which is why they add even harmonics and a bit of asymmetry rather than symmetrical clip fizz.

Types 8–14 are not "distortion" in the analogue sense at all: they are bit/rate reduction and filters placed in the same slot. They behave very differently with resonance and with the OSC VOL drive — expect to re-balance the patch when switching between the two families.

> **NOTE — an inherited quirk.** With **filter 1 in BYPASS** and a distortion type from 1 to 11, the filter-1 path goes **silent** (except in SPLIT routing). This is inherited behaviour — the firmware does it too. If a patch goes quiet when you set FILTER 1 to BYPASS, check the distortion type: every distortion type except OFF triggers it, so set the distortion to OFF or change the filter mode.

> **NOTE — analogue modes bypass the saturator.** In ANALOG 2/ANALOG 4 the saturation menu does nothing. Use the ladder's own drive (OSC VOL) and the filter's resonance instead.

### 4.7 Filter displays and pickers

The FILTER 1 / FILTER 2 mode controls are hybrid selectors: a live response scope above a stepper reading `F1 · LP` / `F2 · LP` (and the other modes). Click the scope or stepper to open the filter mode picker — 8 ideal-curve cards for FILTER 1, 4 for FILTER 2; the `<` / `>` arrows only step. The curve follows the selected mode, cutoff, resonance, CUT LINK and filter 2's plain-SVF behaviour when filter 1 is in an analogue mode. ANALOG 2 / ANALOG 4 curves are linearised small-signal approximations (the real ladder saturates), and envelope/LFO modulation is not drawn in the scope.

The middle row has a **FLOW** schematic beside ROUTING showing the selected routing; clicking it opens the routing picker with SER 4 / SER 6 / PARALLEL / SPLIT cards. The 2×2 routing buttons and CUT LINK LED remain directly clickable.

---

## 5. Envelopes and velocity

Two envelopes: **AMP ENVELOPE** and **FILTER ENVELOPE**. Both are A/D/S/R with an extra slope control.

### 5.1 The stages

| Stage | Law | Range |
|---|---|---|
| ATTACK | **linear** ramp | 0 … ~32 s to reach 90%; the very top is effectively "never" (attack 127 needs ~35 s for full scale) |
| DECAY | exponential, −60 dB time | 8.8 ms … 42.3 s |
| SUSTAIN | level in dB | silence (0) … −29.7 dB … unity |
| RELEASE | exponential, −60 dB time | 8.8 ms … 42.3 s |

Sustain at 0 means no sustain (a pure AD envelope) — the envelope stops at zero rather than holding a very low level. The sustain law is in dB, not linear: the first 8 steps climb from silence to −29.7 dB, and the rest of the knob walks up to unity in roughly 1 dB steps, so the top of the range is fine enough for "almost full" sustain settings.

**SLOPE** is the odd one and worth understanding: it makes the sustain segment *move* instead of holding flat.

- **Below 64** (displayed negative): the sustain falls at a constant dB per second — a slow decay after the decay stage, i.e. a second, much slower decay. This is the "long tail" control.
- **64**: flat sustain (normal).
- **Above 64**: the sustain rises at a constant amplitude per second towards full — an "attack after the attack", useful for swells and for sounds that bloom.

There is a separate slope for each envelope (`F SLOPE`, `A SLOPE`).

### 5.2 Velocity

Velocity is not a single global amount; it has its own page of destinations, each bipolar around 64:

| Control | Affects |
|---|---|
| VELOCITY ENV 1 / ENV 2 | how much velocity scales the filter envelope's amount, per filter |
| VELOCITY RESO 1 / RESO 2 | velocity → resonance, per filter |
| VELOCITY SHAPE 1 / SHAPE 2 | velocity → oscillator shape, per oscillator |
| VELOCITY PW | velocity → pulse width |
| VELOCITY FM | velocity → FM amount |
| VELOCITY AMP | velocity → amplitude |
| VELOCITY PAN | velocity → pan |

All of them are bipolar: 64 = no effect, below 64 inverts the relationship, above 64 increases it.

> **WHY** Having velocity→filter-envelope as a separate amount (rather than folding velocity into the envelope amount) lets you keep a filter sweep's shape independent of how hard you play while still making hard notes brighter. That is the standard use: ENV AMT sets the sweep, VELOCITY ENV sets how much harder notes exaggerate it.

The amp velocity is also separate from the amp envelope, so you can have a velocity-insensitive patch (AMP at 64) with a velocity-sensitive filter.

### 5.3 Envelope displays

Each envelope section has a **CURVE** scope on the left showing its live shape: linear attack, dB-linear decay and release, sustain level and slope. The time axis is compressed so short and long stages both stay visible; it is a visual guide, not a time-accurate plot. Click the CURVE scope to open the envelope editor: a large curve with draggable `A / D / S / SL / R` handles and value chips, plus tabs for FILTER ENVELOPE and AMP ENVELOPE. Dragging updates the real parameters and the section knobs in real time; Escape, the close button or clicking outside dismisses the editor.

---

## 6. LFOs

Three LFOs. LFO 1 and 2 are the "panel" LFOs with fixed direct destinations; LFO 3 is a third source with a fade-in and its own pitch destinations.

### 6.1 LFO 1 and 2

Each has:

| Control | Meaning |
|---|---|
| RATE | free-running rate, 0.0036 … 91.5 Hz along a curve that is not a straight line — the low end is finely spaced, the top end coarse |
| CLOCK | if set, the rate comes from the clock division instead (see Appendix B). |
| SHAPE | SINE, TRI, SAW (falling), SQUARE, S&H, S&G, plus a range of extra waves above the named ones |
| SYMM | skews the shape: on the sine it bends one side into a triangle-ish curve, then into a peaked curve; on the triangle it moves the peak position |
| ENV | one-shot mode: the LFO runs a single cycle at twice the rate and then holds at zero — an envelope that can modulate anything |
| MODE | POLY (one LFO per voice, each with its own phase) or MONO (one shared LFO for the whole instrument) |
| KEYFLW | rate follows the keyboard slightly (higher notes → faster) |
| TRIGGER | key-sync the phase at note-on |

Clock and trigger interact: a clocked LFO without key trigger runs half a cycle against the free-running phase, which is why clocked LFOs lock to the beat rather than to the key. The clock tempo is the patch `TEMPO`, or the host tempo when `HOST BPM` is on; the host's tempo is followed, but not its bar position.

**SHAPE** deserves a note: S&H (sample and hold) steps to a new random value each cycle — for stepped random modulation. S&G (sample and glide) ramps between random values — a smooth random wander. The extra waves past S&G are additional shapes from the engine's tables; they are useful for unusual periodic modulation but their exact names are not meaningful.

The SHAPE selectors on the LFOs, chorus and delay show a small live shape scope with a stepper; clicking the scope opens the visual shape-card picker and the `<` / `>` arrows step through the shapes without opening it.

#### Fixed destinations

LFO 1 goes directly to:

- `>OSC 1`, `>OSC 2` — oscillator pitch (vibrato, per oscillator)
- `>PW` — pulse width (PWM)
- `>RESO` — filter resonance
- `>GAIN` — amplitude (tremolo)

LFO 2 goes to:

- `>SHAPE` — oscillator shape (a slow shape sweep is one of the most characteristic Virus sounds)
- `>FM` — FM amount
- `>CUT 1`, `>CUT 2` — the two filters' cutoffs (with a curved law: the amount is squared in effect, so small amounts are gentle)
- `>PAN` — pan (auto-pan)

Each is bipolar around 64 with 64 = no effect.

In addition, both LFOs have an **assignable destination** (`DEST`) and **AMOUNT**, which puts them into the modulation matrix as sources. So an LFO can drive both its fixed destinations and one matrix destination at once.

### 6.2 LFO 3

Different by design:

| Control | Meaning |
|---|---|
| RATE / CLOCK | same as above |
| SHAPE | same shape menu |
| MODE | POLY / MONO |
| KEYFLW | rate follows the keyboard |
| FADE IN | the LFO's depth ramps in over time after note-on (a delayed vibrato) |
| DEST | **OSC 1 / OSC 1 B / OSC 2** — values 3–6 in the menu currently have no effect |
| AMOUNT | 0 … 127 (unipolar, depth in cents) |

LFO 3's menu is short because its real job is pitch: it is the "third modulation source" for delayed vibrato and per-oscillator drift, with a fade-in that LFO 1 and 2 do not have. `OSC 1` and `OSC 1 B` both move oscillator 1; `OSC 2` moves oscillator 2. The `DEST 3` … `DEST 6` entries are reserved and currently silent — do not build a patch around them.

For anything else (shimmer, filters, effects), route LFO 3 through the modulation matrix instead: set LFO 3 as a slot's SOURCE and choose the destination there. Its full depth in cents is available that way.

---

## 7. The modulation matrix

Nine slots, six sources.

The slot layout is Virus-style: slot 1, slots 2A/2B, slots 3A/3B/3C, slots 4, 5, 6. The lettered slots **share a source**: 2A and 2B have one source and two destinations; 3A, 3B and 3C have one source and three destinations. So you get nine destinations from six source selections.

### 7.1 Sources

| Source | Value |
|---|---|
| BEND | the pitch-bend position |
| PRESSURE | channel aftertouch |
| CC 1, 2, 3, 4, 6, 8, 9, 11–16 | MIDI controllers (1 is the mod wheel, 11 expression) |
| CC 64, 65, 66 | sustain, portamento and sostenuto pedals as sources |
| AMP ENV, FILT ENV | the envelopes' current levels |
| LFO 1, LFO 2, LFO 3 | the LFOs (bipolar, scaled to ±0.5) |
| VELOCITY, VELO 2 | two copies of note velocity — set one positive and the other negative to get movement in both directions |
| KEYFLW | (key − middle C) / 64: at full amount a destination moves two steps per key, so 24 per octave |
| CONST | a fixed +0.5 |

Controller sources are scaled as value/128 with 127 counting as full scale.

### 7.2 Amounts

Amount is bipolar, displayed −64 … +63 (raw 64 = no modulation). The law is **2 parameter steps per amount step**, with the top value counting as one more:

- displayed +32 moves a destination 64 steps at full source,
- displayed +63 moves it 128 steps — the whole range.

So an amount of +8 is a gentle filter wobble, not a subtle one. For vibrato, use the LFO's direct destination (`>OSC 1`) or amounts in the low single digits here.

The **parameters and their modulation are limited together**: the base value plus the modulation is clamped to 0…127, not allowed to wrap or overshoot. That means a cutoff at 100 with a +63 modulation stops at 127 rather than folding back down. When several slots hit the same destination, they sum first, then the sum is limited.

> **WHY** This is how the engine behaves, and it is the safer behaviour: modulation never produces a discontinuity at the ends of a parameter's range.

Exceptions: the effects' bytes (105–119) keep their own 0…128 limit, and the oscillators' keytrack destinations are allowed to run past 127 by design.

### 7.3 Pitch destinations use just intonation

Matrix destinations that move an oscillator's pitch (`O1 PITCH`, `O2 PITCH`, and the semitone offsets they write to) go through the same just-intonation table as the SEMITONE knobs, interpolated by cents. Small amounts move pitch smoothly, at roughly 0.5-cent resolution, without quantising to semitones. (`TRANSP` is the exception: it transposes the key itself in ordinary 12-TET semitones.)

### 7.4 Practical notes

- **Envelopes and LFOs as matrix sources are re-evaluated within the block**, so there is no one-block delay on cutoff modulation through the matrix compared with the direct LFO paths.
- **The matrix is per voice** for voice sources (envelopes, LFOs in POLY mode, velocity, keytrack), and shared for global sources (CCs, bend, pressure).
- **Slot 1 and 4–6 have their own sources**; only the lettered families share. If you want three independent destinations from three different sources, use slots 1, 4 and 5 rather than 3A/B/C.

A few things worth trying:
- `FILT ENV → CUTOFF 2`, with both filters' own ENV AMT at 0 — two cutoff sweeps from one envelope, moving apart.
- `VELO 2 (inverted) → OSC BAL` — harder notes favour oscillator 2.
- `LFO 3` as a matrix source with a slow rate and FADE IN — delayed vibrato that arrives after the attack.
- `CONST → RESO 1` with a small negative amount — a fixed resonance offset you can then trim with an envelope.

---

## 8. Arpeggiator

| Control | Range | Meaning |
|---|---|---|
| MODE | OFF, UP, DOWN, UP/DOWN, PLAYED, RANDOM, CHORD | the note order |
| PATTERN | 0 … 127 | the rhythm (0 = straight eighths; 1–61 are table-driven rhythm patterns; 62–127 behave as 0) |
| OCTAVES | 1 … 4 | how many octaves the sequence spans |
| CLOCK | the clock table | step length |
| LENGTH | 0 … 127 | gate length relative to the step |
| SWING | 0 … 127 | swing: delays the notes on the odd sixteenths |
| HOLD | on/off | latch: the arp keeps playing after you release |
| TEMPO | 63 … 190 | internal tempo in BPM when HOST BPM is off |

Details that matter:

- **MODE UP/DOWN** does not repeat the end notes (1-2-3-2-1, not 1-2-3-3-2-1).
- **PLAYED** starts on the second note you played (a quirk of the engine), then follows your playing order.
- **CHORD** plays every held note at once on each step, gated by LENGTH — a rhythmic chord stab rather than an arpeggio.
- **RANDOM** picks any note of the (octave-expanded) sequence each step, so it can repeat.
- **LENGTH at 127 is legato** — the step runs into the next one.
- **SWING** delays the patterns' notes on the odd sixteenths by up to half a sixteenth at 127. It uses the same law at every clock; pattern 0 has no swing. The amount is stored in the patch and read by the engine.
- **HOLD** latches the keys you let go, so the arpeggio keeps playing them. A key pressed after every key has been let go starts a new set; a key pressed while others are still down is added. The sustain pedal and HOLD work together: pedal up keeps the latched keys while HOLD is on. Turning HOLD or the arpeggiator off lets the latched keys go.
- The arpeggiator runs on its **internal clock**, with the tempo from the patch's `TEMPO` or from the host when `HOST BPM` is on. It follows tempo only: there is no transport, bar or phase sync.
- Turns on and off cleanly with notes held: turning the arp off lets the held keys sound as normal notes rather than leaving stuck voices.

> **NOTE** `HOST BPM` changes the arp tempo, but not its position: steps are not locked to the DAW bar, and turning `HOST BPM` off returns the arp to the patch `TEMPO`.

---

## 9. Effects

The effects chain runs once per instance, after the voice mix:

```
INPUT ─► DISTORTION ─► CHORUS ─► DELAY / REVERB (+ SHIMMER) ─► PHASER ─► EQ ─► BOOST ─► OUTPUT
```

Each stage is skipped while its mix or send is at zero, which is why an idle patch costs almost nothing.

### 9.1 Input

The instrument has a stereo input bus, and four input modes:

| Mode | Routing |
|---|---|
| OFF | input ignored |
| **DYNAMIC** | the input becomes an oscillator source **inside every voice**: it goes through each voice's filters, envelopes and amp, polyphonically. Play chords and the same input is filtered per note. |
| **STATIC** | the input goes through a single, non-voice filter path — monophonic, one filter pass, no per-note envelopes. Cheaper and more "processed external signal". |
| **TO FX** | the input goes straight to the effects chain, bypassing oscillators and filters entirely. |

`SELECT` chooses which side of the input is used: **0 = left, 1 = both (mono sum), 2 = right** — the panel gives it a continuous knob, but only those three values do anything and anything above 2 behaves as left. `RING` is an input ring modulator: it produces the input squared (with DC), so it generates sum and difference frequencies from the input itself — a cheap octave-up / distortion effect.

Input routes are delayed by three engine blocks (384 frames) internally so that the input path lines up with the voice path. That internal delay is **not** included in the latency the plugin reports to the host, so with an input route active the external signal sits roughly 384 frames behind the voices.

### 9.2 Distortion / Boost

| Control | Meaning |
|---|---|
| TYPE | OFF, LIGHT, SOFT, MIDDLE, HARD, DIGITAL, SHAPER, RECTIFY, BIT RED, RATE RED, LOWPASS, HIGHPASS |
| INTENS | drive amount |
| BOOST | low-end lift (up to +6 dB) |
| TUNE | the boost's corner, 100 Hz … 4 kHz |

The distortion here is the **post-mix** distortion — different from the per-voice saturation in section 4.6. It processes the whole instrument after the filters, so it does not respond per note and it does not interact with the filter resonance.

`BOOST` and `TUNE` are **not** a pre-distortion drive. They are a first-order shelving lift at the very end of the chain (the BOOST stage in the diagram), sitting after the EQ: TUNE sets the corner from 100 Hz to 4 kHz, and BOOST raises everything below it by up to +6 dB while dropping the top slightly. Use it as a finishing tone control — a bass lift for thin patches, or a tilted, darker overall sound — not as a way to push the distortion harder. Distortion drive is INTENS.

### 9.3 Chorus

| Control | Meaning |
|---|---|
| MIX | dry/wet |
| RATE | LFO rate |
| DEPTH | modulation depth |
| DELAY | the base delay time — sets the character from flanger-ish (short) to chorus (medium) |
| FEEDBACK | bipolar (0 = none); positive feedback sharpens the comb, negative hollows it |
| SHAPE | the modulation waveform |

A stereo chorus with a short delay line, one modulation LFO and a feedback path. Low DELAY with high FEEDBACK gets into flanger territory; long DELAY with a slow RATE is the lush widening chorus.

**DEPTH** is the swing in frames: depth / 128 × 8 × DELAY. **MIX 127** is fully wet (dry 0).

### 9.4 Delay / Reverb

One slot, chosen by MODE. The delay and the reverb **share the same memory**, so switching modes clears the tail (and the reverb restarts).

| Control | In delay modes | In reverb modes |
|---|---|---|
| TIME | delay time | pre-delay |
| FEEDBK | delay feedback | reverb feedback (REV+FB modes) |
| RATE | delay modulation rate | decay |
| DEPTH | delay modulation depth | room |
| SHAPE | delay modulation waveform | damping (A118, knob 0–127) |
| COLOUR | tone of the repeats | tone of the reverb |
| CLOCK | overrides TIME with a note value | pre-delay in note values |

**Modes:**

| Modes | Behaviour |
|---|---|
| OFF | bypassed (the send still removes dry if SEND is up) |
| DELAY | a single stereo delay; TIME sweeps from a few milliseconds to about 0.7 s |
| REVERB | the reverb |
| REV+FB 1 / REV+FB 2 | the reverb with an internal feedback loop (FEEDBK sets the amount); 2 uses the alternate feedback routing. Denser, more resonant, more "infinite" |
| 2:1, 4:3, 4:1, 8:7 | dual-tap delays with fixed left/right time ratios |
| SYNC 1+1 … SYNC 5+5 | two taps on a sixteenth-note grid, at the ratio pairs in Appendix B |

> **NOTE — the delay and the reverb share patch bytes.** TIME is also PREDLY, RATE is also DECAY, DEPTH is also ROOM, and SHAPE is the reverb's damping (as the panel labels show). Switching between a delay mode and a reverb mode does not reset them: the value you set for delay time becomes the reverb's pre-delay, and so on. That is how the engine works, and it means a patch that switches modes morphs continuously rather than jumping.

**SEND** is the wet level, and it also pulls the dry down near the top: dry stays at 1 up to send 96, falls to 0.47 at 112 and to 0 at 127. So SEND 127 is a 100% wet, send-only patch — the standard way to build a reverb-only or delay-only sound.

Clock override: with CLOCK set, TIME is ignored and the delay time (or pre-delay) comes from the note value at the current tempo. For the reverb, the note value is halved until it fits the room's pre-delay line. Under a host tempo change the clocked delay time glides to the new tempo (a slow one-pole, about 5 s); the reverb pre-delay takes the new tempo immediately.

> **NOTE — the delay line is only about 0.7 seconds long.** Free TIME tops out near 0.7 s. Clocked values longer than that do not extend it: they are **halved until they fit**. So at a slow tempo, `1 BAR` or `4 BARS` will not give you the note value you asked for — they collapse to the longest value that fits (a half, a quarter, …). If you need long clocked delays, use a faster tempo or accept the halving. The SYNC modes are halved the same way.

> **WHY delay feedback is negative.** The feedback path inverts: the repeats alternate polarity. At moderate feedback that sounds like a normal delay with a slightly darker, less "runaway" character; at high feedback the alternating polarity prevents the low-end from building up as fast.

### 9.5 Reverb

Four rooms, selected by ROOM (displayed 1–4). Values above 3 fall back to the fourth room — the init patch's raw value of 12 is therefore room 4. Within each room, DECAY sets the T60 from milliseconds to tens of seconds. The network is a feedback-delay network with diffusion, a modulated tail and a tone control.

- **SHAPE is the damping in reverb modes.** In a delay mode the control is the LFO shape combo; in a reverb mode it becomes a DAMPING knob over the full 0–127 range. 0–1 leave the tail unchanged; from 2 up the highs decay faster, and from 96 the lows too. At decay 127 the tail is held. The damping is a parameter-only change: no extra per-sample cost.
- **REV FULL** (ARP / SETTINGS) runs the network at full rate instead of half rate. Full rate is denser and brighter in the high end, and costs more CPU. When REV FULL is off, the reverb runs at half rate (23.4 kHz) with a decimating/interpolating filter — that is the engine's "half" mode.
- **REV+FB modes always run half rate**, regardless of REV FULL.
- The reverb's modulation is a single free-running triangle LFO that moves the modulated delay lines and the mixing rotations — it is on all the time, even in silence.
- **The tail is not truncated by note-off**; the reverb decay is its own thing.

### 9.6 Shimmer

The shimmer is an addition (this project's own effect), not part of the original firmware. It is a granular pitch shifter inside the reverb's feedback loop: the reverb's output is pitch-shifted up and fed back into the reverb's input, so each pass through the loop shifts again.

It only works in the reverb modes (REVERB, REV+FB 1/2), and it forces the reverb into half rate.

| Control | Meaning |
|---|---|
| AMOUNT | how much shifted signal is fed back; 0 = off |
| LAYERS | the shift interval per pass: OCT, OCT+5TH, 2 OCT, OCT+SUB, 5TH |
| GRAIN | grain size (larger = smoother but smeared; smaller = more granular/choppy) |
| TONE | a low-pass on the shifted signal (darker shimmer) |
| MOD | modulation depth of the grains' pitch |
| WIDTH | stereo width of the shimmer |
| TAIL | LIMITED (the gain follows the reverb's tail, so it decays with it) / FREE (no limiting — the shimmer can build much louder and recover slowly) |
| SWELL | the shimmer's level ramps in after an onset, instead of appearing immediately |
| W GLIDE | the glide time for width changes |

Practical notes:

- **AMOUNT is a feedback amount**, not a mix. At 30–40 it is clearly audible after several passes; by 80 it dominates. It is bounded below unity, so it will not run away, but it does build.
- **TAIL LIMITED** is the safe setting. **TAIL FREE** removes the limiting: the shimmer settles much louder and takes far longer to fade, which is the drone setting — the governor still keeps it finite, but it can be startling.
- The shimmer reads the reverb's output after its tone control; a dark TONE plus 2 OCT gives a soft, distant choir; a bright TONE plus OCT+5TH gives an icy, bell-like halo.
- **Modulating the shimmer.** The eight shimmer values are patch data, not matrix destinations, so you cannot assign AMOUNT or MOD in the modulation matrix directly. Instead the host exposes twelve **SHIM ROUTE** parameters (one per matrix slot, plus the two LFO assigns and LFO 3). Set a route to `1` and that slot's source modulates shimmer AMOUNT; set it to `2` and it modulates shimmer MODULATION; `0` is off. With LFO 3 routed that way (SHIM ROUTE 12) and FADE IN on LFO 3, the shimmer drifts in slowly after the note.

### 9.7 Phaser

| Control | Meaning |
|---|---|
| STAGES | 1 … 6 all-pass stages — more stages = more notches |
| FREQ | the sweep centre |
| SPREAD | stereo offset between the two channels' sweeps |
| MIX | dry/wet |
| RATE | LFO rate |
| DEPTH | sweep depth |
| FEEDBACK | bipolar; positive sharpens the notches into a resonant, vocal sweep |

The phaser's LFO only runs while the instrument is sounding (a voice or an input route), so an idle instance is not burning cycles on an inaudible LFO.

### 9.8 EQ and Boost

Three EQ bands:

| Band | Controls |
|---|---|
| LOW | gain (bipolar ±16 dB), frequency |
| MID | gain (±16 dB), frequency, Q |
| HIGH | gain (±16 dB), frequency |

Gain steps are 0.25 dB, so ±16 dB is the full range. The bands are analogue-style (bilinear with corner prewarping) — shelves at the ends and a peak in the middle.

After the EQ comes the **BOOST** stage (`BOOST` + `TUNE` on the DISTORTION / BOOST panel):

- a first-order shelving lift with a corner that sweeps from 100 Hz to 4 kHz;
- the low side rises by up to +6 dB while the top drops slightly, so it is a tilt as much as a boost;
- it is the last thing before the output fader, and therefore the right place for a final low-end fix rather than for shaping the filters.

### 9.9 Output

| Control | Meaning |
|---|---|
| DRY | a dry-path gain inside the effects section |
| VOLUME | patch volume (a fixed law, 127 = unity) |
| PAN | panorama |

> **NOTE** DRY is not an output switch. It attenuates the dry part of the send effects and the dry signal through the effects block. With a send up, turning DRY down gives you the wet signal only. Output level is VOLUME.

**Output level, clipping and metering.** The plugin's signal path stays in floating point and never clips internally: there is no hard clip, soft clip, AGC, auto-normalisation or automatic gain reduction. An optional output limiter is documented in §9.10. Output can exceed ±1.0 (0 dBFS) in float; only the DAW master/bus or the audio device's DAC clips. `VOLUME` (patch byte 91) is the only user-facing level control; there is no PART VOL control.

Two passive meters show the true final output, measured at the host rate after the resampler:

- the two small vertical flat L/R bars beside `VA SYNTHESIZER` in the header are the always-visible mini meters (they stay visible when `RAW BYTES` is shown);
- the continuous stereo L/R meter in the `OUTPUT` section on the EFFECTS page is the detailed meter, with a peak-hold marker and a numeric dB readout.

Both use fixed semantic colours in every skin and colorway: green below about −24 dBFS, green → yellow from −24 to −12, yellow → amber from −12 to −6, amber → red from −6 to 0. Above 0 dBFS the bar is solid red and the numeric readout shows `+dB` in red. The meters are read-only: nothing in the plugin turns the level down for you. Above 0 dBFS means the plugin is fine and the DAW/output will clip — turn `VOLUME` or the DAW fader down. In the standalone build there is no DAW fader: the OS/device output clips above 0 dBFS, so keep `VOLUME` below full scale.

### 9.10 Optional output limiter

`LIMITER` is an opt-in toggle in the ENGINE section on the ARP / SETTINGS page (the row with `HOST BPM`). It is a stereo-linked soft-knee peak limiter with a look-ahead at the very end of the output path: after the resampler and before the passive output meters. It uses a fixed internal ceiling of about −0.3 dBFS with a 3 dB soft knee, a 1.3 ms look-ahead (capped at 1.5 ms; 62 samples at 48 kHz), and a 100 ms release. There is no ceiling control, no release control, no oversampling and no auto gain. The gain ramps down smoothly across the look-ahead window, and an on/off crossfade of about 5 ms avoids clicks when the toggle is pressed. The toggle is a plugin control (not exposed for host automation); it is still saved with the project state.

The look-ahead delay is active only while the limiter is on, and the reported plugin latency follows it: when `LIMITER` is off the plugin reports its normal engine/resampler latency, and when on it reports that plus the look-ahead delay. The host is notified of the latency change when the toggle is pressed during playback. With the limiter on, the final output stays below the fixed ceiling once engaged. With it off, the limiter is bypassed exactly and the signal path is bit-identical to the unclipped path described above. The limiter is not a patch setting: it is never written into the 256 patch bytes or `.syx` files, and loading a patch never changes it. It is saved with the project state (a state saved before the limiter existed loads with it off). New instances take their starting value from `limiterDefault` in `settings.json` (built-in fallback `false`), and `SAVE DEFAULTS` stores it. The meters measure final output after the limiter, so with the limiter on they show the limited post-limiter level; nothing in the plugin still hard-clips, and the limiter is not a gain-reduction meter.

---

## 10. Voice and performance

| Control | Meaning |
|---|---|
| KEY MODE | POLY, MONO 1, MONO 2, MONO 3, MONO 4, HOLD |
| PORTA | portamento time (the glide takes the same time whatever the interval; 0 is off) |
| TRANSP | transpose, ±63 semitones (plain 12-TET; only the oscillator SEMITONE controls use just intonation) |
| SMOOTH | STEP, GLIDE, STEP 2, GLIDE 2 |
| BEND UP / BEND DN | pitch-bend range in semitones, default ±2 |

### 10.1 Key modes

- **POLY** — normal polyphonic.
- **MONO 1 / MONO 2** — last-note priority with a held-key stack. A new key while another is held **retriggers the envelopes from their current level** (legato-with-retrigger). Release a key and the previous held key resumes.
- **MONO 3 / MONO 4** — as above but legato: the envelopes continue without retriggering.
- **HOLD** — note-off is ignored: notes sustain indefinitely and accumulate as you play them. Clear them with all-notes-off (or leave the mode). This is a drone latch, not a "replace the chord" latch.

**Max voices = 1 forces MONO 1 semantics** without changing the patch's KEY MODE byte.

**PORTA** uses the 1.26 glide law: every interval takes the same time, on an exponential curve aimed past the target and stopped at it. Key modes 1 and 3 glide on every note; 2 and 4 glide on legato notes only. The first glide after a load starts from key 0, as in the firmware.

In mono, a note played after the release has finished starts fresh; a note played while the release is still above a threshold continues with the same voices and the envelopes attack from where the release got to. That is why fast mono playing does not click or restart the oscillators.

### 10.2 SMOOTH

Controls how parameter changes are applied:

| Mode | Behaviour |
|---|---|
| STEP | changes are applied at once (at the block boundary) — a step |
| GLIDE | changes glide to their target; the volumes use a 13.6 ms exponential, everything else a straight line |
| STEP 2 / GLIDE 2 | stored in the patch; this engine treats them as STEP and GLIDE |

A detail worth knowing: the **first** move of a given parameter after a patch load is a step, and later moves glide. So a freshly loaded patch behaves "steppy" until you have touched each control once.

SMOOTH applies to MIDI controllers as well, which is what makes CC sweeps smooth rather than stepped. **FLT SMOOTH** (ARP / SETTINGS) is a separate, plugin-level option that specifically makes cutoff and resonance moves glide instead of stepping — useful when automating the filter from the host, and it works even in STEP mode.

### 10.3 Voice stealing

With a full voice pool, the oldest released voice is taken first, then the oldest held voice. Unison gets special treatment: when a whole note must give up voices, the root and the top note are kept and an inner note gives first, and within a note the voice nearest the detune centre goes while the outer pair stays — so the note keeps its width and balance instead of collapsing to one side.

### 10.4 Tuning character

Two things here are worth knowing if you layer this instrument with anything else:

- **The tuning carries a small offset that varies with the note** (about +5.2 cents at the bottom of the range, tapering to about +1.7 at the top). It is part of the engine's fixed tuning, not a deliberate "analogue drift" feature.
- **Each note-on takes its own tiny tuning step.** A fixed pattern of 16 steps (about ±0.9 × the offset, so up to ±3 cents) is handed out one per note-on, whatever the key. Unison voices of one note share a step; a chord's notes take successive steps. The counter starts one step before the first note (the first note after load takes the 0.244 step, the second the 1.0 step), matching the 1.26 firmware. So a held chord is very slightly spread, and repeated notes are never bit-identical.

> **NOTE** Setting **PHASE** above 0 changes this: with an initial phase the tuning step becomes deterministic (a small fixed offset that scales with PHASE), so repeated notes become consistent and the chorus-like spread between notes disappears. That is the real reason to use PHASE on tight, machine-like sounds — not the attack transient, which is PUNCH's job.

The practical consequence: this is not a stably-tuned instrument, by design. Against a perfectly tuned instrument you will hear slight beating on sustained notes, and unison/chord stacks will have a little natural movement.

---

## 11. Patches, state and the raw bytes

### 11.1 The patch model

A patch is the firmware's **256-byte dump**, plus a small extension:

- **Bytes 0–255** — the patch itself, including everything the panel exposes and everything it does not.
- **Bytes 240–249** — the patch name (10 ASCII characters).
- **The shimmer extension** — eight shimmer values, twelve shimmer route bytes and a W GLIDE value, stored alongside the patch.

Factory banks A and B are embedded and read-only; they load through the same patch model as anything else. Every `.syx` load/export preserves all 256 patch bytes exactly, including opaque byte 7, the name bytes 240–249 and any extension frame.

Patches of format version 5 and 6 load like the 1.26 firmware: the three EQ gains (bytes B 92, 95 and 96) return to 64 and matrix slots 4–6 are off. Every other byte loads as stored. Version 7 loads as stored.

### 11.2 The "RAW BYTES" page

The fifth page is a grid of 60 small knobs labelled `P001`, `P002`, … with the
hint *preservation / debug — most values doing nothing*. It is **hidden by
default**; the DEFAULTS panel on ARP / SETTINGS has the `SHOW RAW PATCH BYTES`
control. Turning it on opens a warning: `CANCEL`, Escape or a click outside
leaves it off, and `I UNDERSTAND - SHOW` reveals the tab and switches to it.
Turning the control off hides the tab again.

These are patch bytes that have no control on any page and no meaning the engine
knows about. They are **preserved and editable after the warning**, not
discarded:

- Byte 0 (format) and bytes 240–249 (the name) are excluded because they are handled elsewhere.
- Bytes 192–239 are the modulation matrix and appear in the matrix panel.
- What remains is 60 bytes.

The factory banks really do use them: 27 of the 60 are non-zero somewhere in bank A, 26 in bank B. They are the firmware's bytes for features the engine does not expose. Keeping them preserved means a factory patch survives a load/edit/save round trip unchanged, and the gate lets you experiment with undocumented parameters.

Two of the 60 overlap something in the firmware: `P007` is the MIDI part volume (CC 7) byte and `P050` is a byte the engine names but never reads. In the plugin, PART VOL is not exposed: the engine's part volume stays fixed at unity (127), and raw `P007` edits or incoming MIDI CC 7 do not change the hidden part volume. Byte 7 is kept as opaque preserved patch data so every `.syx` load/export keeps all 256 bytes exact. The only user-facing level control is `VOLUME` (patch byte 91).

> **NOTE** Treat the raw grid as a preservation/debug surface, not a parameter page. Most of the values do nothing here. If you save a patch with raw values changed, the change is stored but is unlikely to have an audible effect. Reload the patch to undo changes.

### 11.3 State

The plugin's saved state is the whole patch, the shimmer extension, seven engine globals (reverb full, osc clean, filter smooth, max voices, resampling, host BPM sync, limiter) and bypass. A state saved before resampling existed loads with resampling off, so old projects play as they did; a state saved before the limiter existed loads with the limiter off.

### 11.4 Changing the appearance

Appearance is built in and selected from the header. The small square next to
the `UI` zoom control shows the current colorway; clicking it opens the
**Appearance** menu. There are no theme JSON files, no `appearance.json` and no
`Themes/` directory. The three settings keys are:

```json
{
  "gui": "tactile",
  "chrome": "frameless-cards",
  "colorway": "cobalt"
}
```

- `gui`: `tactile` or `flat`
- `chrome`: `quiet-frames`, `frameless-cards` or `hairlines` (flat GUI only)
- `colorway`: `cobalt` or `virus-red`

The defaults are `tactile`, `frameless-cards` and `cobalt`. Changes made in the
Appearance menu apply immediately and are written to `settings.json`; no editor
reopen is needed. The tactile GUI has its own fixed section frames, so `chrome`
is disabled and ignored while `gui` is `tactile`, and is kept for switching
back to the flat GUI. In the tactile GUI the neutral surfaces are grayscale
charcoal and the colorway changes only the accent family — knob arcs, LED and
active wireframes, plots, logo and active-tab accents. The flat GUI keeps the
full palette swap with its selected chrome. Control values and the LCD
source/name are light in both GUIs; the LCD hint is neutral grey. If an older
`settings.json` does not have these keys yet, add them to the existing object
without removing the others. For example, the tactile Virus Red GUI is:

```json
"gui": "tactile",
"chrome": "frameless-cards",
"colorway": "virus-red"
```

Edits made directly to `settings.json` take effect when the editor is next
opened. The palette, chrome and tactile tables are in `src/gui/Theme.cpp`.
In the tactile skin, popup panels use darker charcoal plates with a near-black
well behind each selector curve, and selected segmented controls use a muted
accent wireframe.

### 11.5 Settings and zoom

UI zoom is global and remembered for the session, not stored in the project.
`SAVE DEFAULTS` on ARP / SETTINGS stores the current zoom, resampling mode, sound-quality switches (`REV FULL`, `OSC CLEAN`, `FLT SMOOTH`) and `LIMITER` as defaults for new instances. A project always restores its own sound settings; loading a project never changes the defaults.

`settings.json` lives beside the user data (Linux:
`~/.config/InfeKt-FM1/settings.json`; Windows:
`%APPDATA%\InfeKt-FM1\settings.json`) and is created with defaults on the first
editor open:

```json
{
  "uiScale": "auto",
  "gui": "tactile",
  "chrome": "frameless-cards",
  "colorway": "cobalt",
  "showRawPatchBytes": false,
  "resamplerDefault": 3,
  "reverbFullDefault": true,
  "oscCleanDefault": true,
  "filterSmoothDefault": true,
  "limiterDefault": false
}
```

`uiScale` is `"auto"` or a percent; `resamplerDefault` is 0..3 (Off..High).
`gui`, `chrome` and `colorway` are updated by the header Appearance menu as
described in 11.4. `reverbFullDefault`, `oscCleanDefault` and
`filterSmoothDefault` are booleans for new instances; their built-in defaults
are on (best sound quality), and a project's saved state overrides them.
`limiterDefault` is the new-instance default for the output limiter; its
built-in fallback is `false`, and loading a project never changes it. Missing
or invalid values fall back to those defaults, unknown keys are preserved, and
writes are atomic. When the editor opens, missing keys are added with those
defaults; existing keys are not rewritten on load. An unreadable
`settings.json` is left untouched and the built-in defaults are used in memory.

The `ENGINE / HOST / LATENCY / VOICES` status line sits at the right end of
the tab strip (and compacts when the RAW BYTES tab is shown); the version and
the engine credit are on the logo tooltip.

### 11.6 Loading, saving and bank folders

The title bar at the top of the editor is the patch display. Click its text
area to open the patch browser; the small `<` / `>` chevrons inside its right
end step to the previous/next patch (factory banks or the loaded user folder),
and the patch name is centred between the source tag (for example `A002`) and
`EDITED`. `EDITED` appears when a factory or init patch differs from its stored
version, or when a user patch differs from its `.syx` file on disk.

Factory A/B are read-only. In the browser, a single click loads a row, and a
click on the dimmed area outside the panel closes it. The USER tab shows folders
first, then loose `.syx` files; a folder row shows its patch count, opens on a
click, and offers a `BACK` row and a breadcrumb such as
`USER / VINTAGE LEADS` while inside. Search filters the current folder.

`SAVE` overwrites the loaded user file; `SAVE AS`, `IMPORT` and `EXPORT` use the
file chooser. Importing a single patch loads it only. Importing a bank
(concatenated single-program frames with extension frames, or raw 256-byte
patches) creates `Patches/<bank file stem>/` and writes `001 <name>.syx`,
`002 ...`, one per patch in order. An existing folder is never merged into; the
new one gets a ` (2)`, ` (3)`, … suffix. The browser refreshes and loads the
first patch. A `0x11` multi-program dump is detected but not expanded and is
reported as unsupported.

---

## 12. Relationship to the Virus, and port notes

The FM-1 is a re-imagining of the Virus line, not a clone, and this plugin runs the FM-1's own firmware natively rather than simulating it. The workflow will feel familiar; the details will not always match.

The Virus column is deliberately coarse: it describes the line's general workflow for orientation, not a specification, and nothing here claims the two instruments are equal.

| Area | Virus A/B/C workflow | Here |
|---|---|---|
| Parts | multitimbral in the later models, with splits and layers | **one part, monotimbral**; no splits, no layers |
| Oscillators | the Virus's oscillator, sub, noise and ring layout | two full oscillators, a third with fewer options (and a SLAVE mode that doubles oscillator 2), plus a dedicated sub, noise and ring |
| Oscillator shape | shape knob morphing sine→saw→pulse | same idea, continuous, with a level curve of its own; **WAVE** selects what the morph starts from, including 62 designed waves |
| Semitone intervals | equal temperament | the keyboard is 12-TET, but the oscillator **SEMITONE** controls use **just-intonation ratios** (5:4 thirds, 3:2 fifths), interpolated in cents |
| Filters | two filters, several types, serial/parallel | two filters; filter 1 has **two analogue ladder modes**; filter 2 is **digital only** (values above BS fall back to band-stop) |
| Filter 2 cutoff | its own cutoff, with a balance between the two filters | linked by default — an **offset from filter 1** with a non-linear law (fine near 0, coarse at the ends); unlink for an absolute cutoff |
| Saturation | per-voice, with its own drive | per-voice **after filter 1**, drive taken from **OSC VOL above 64**; bypassed in the analogue filter modes |
| Envelopes | A/D/S/R with slope | same, with a **bipolar slope** that makes sustain fall or rise |
| LFOs | three, with direct destinations | same, plus **LFO 3 with a fade-in** and its own pitch destinations |
| Matrix | a handful of slots with shared sources | **nine destinations from six shared sources** (1, 2A/2B, 3A/B/C, 4, 5, 6) |
| Arpeggiator | internal clock | same: **patch TEMPO or host BPM**, no bar or transport sync |
| Shimmer | not present | **added**: granular pitch shifting in the reverb feedback loop |
| Distortion | post-mix | post-mix, plus the per-voice saturation stage |
| Tempo sync | partial | **tempo following only** for the arp, LFOs and clocked FX; no bar-phase sync |

One difference that is not a comparison at all: the engine's reverb counts time in frames, so the whole engine runs at 44.1 kHz and is resampled — **REV FULL** picks full or half rate, and the shimmer and the REV+FB modes force half (section 1).

### Inherited behaviour

Things the engine does that will surprise you, kept exactly as the firmware does them:

- **Filter 1 BYPASS + distortion type 1–11 = silence** (except in SPLIT).
- **The sub follows oscillator 1's balance side when the ring modulator is on.**
- **Filter 1 keytrack and oscillator keytrack use different scales** (see 4.3 and 3.4).
- **Saturation types 12 and 14 (the "FLW" filters) have their corner follow the keyboard.**
- **Delay feedback inverts**, so repeats alternate polarity.
- **The arpeggiator's first step waits for the next clock tick**, not for the key.
- **The reverb's LFO runs even in silence**, and its tail is independent of note-off.

### Deliberate departures

- **The engine plays at 44.1 kHz unless resampling is off.** At 44.1 kHz it is bit-identical; at other rates you get the resampled version (or, with resampling off, the reverb and shimmer running fast).
- **Mono-timbral by design.** No part B, no split between parts.
- **A third oscillator exists.**
- **A shimmer exists.**
- **MAX VOICES** is a host control, not a patch byte.
- **REV FULL / OSC CLEAN / FLT SMOOTH** are plugin-level options saved with the project, not patch parameters. **OSC CLEAN** makes the oscillators' steps happen at their own time with less aliasing; it is a small, mostly-inaudible difference on normal material and a measurable one on bright shapes at high pitch.
- **Input select in stereo mode is a mono sum here.** Choosing "both" sums the pair to mono rather than keeping left and right separate; there is no true stereo-input mode. A deliberate limitation.

---

## Appendix A — parameter reference

Ranges are as displayed. "Bipolar" means the display runs from −64 to +63 around a centre of 0 (raw 64). Defaults are the init patch.

### Plugin parameters (not part of the patch byte map)

| Parameter | Range | Default | Notes |
|---|---|---|---|
| RESAMPLING | Off / Low / Medium / High | High | engine rate conversion (section 1); new-instance default from `resamplerDefault` |
| HOST BPM | on/off | off | follow the DAW tempo; otherwise patch TEMPO |
| REV FULL | on/off | on | full-rate reverb; new-instance default from `reverbFullDefault` |
| OSC CLEAN | on/off | on | cleaner oscillator steps; new-instance default from `oscCleanDefault` |
| FLT SMOOTH | on/off | on | glide on cutoff/resonance knob moves; new-instance default from `filterSmoothDefault` |
| LIMITER | on/off | off | optional look-ahead output limiter (on-demand latency/PDC); new-instance default from `limiterDefault`; saved with the project, not a patch setting |
| BYPASS | on/off | off | |
| MAX VOICES | 1 … 128 | 32 | 1 = mono |
| SHIM ROUTE 1 … 12 | 0 / 1 / 2 | 0 | routes a matrix slot (1–9), an LFO assign (10–11) or LFO 3 (12) to shimmer AMOUNT (1) or MODULATION (2); see 9.6 |

### OSC / FILTER page

**OSC 1**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| SHAPE | 0 … 127 | 64 | sine (0) → saw (64) → square (127) |
| WAVE | 0 … 64 meaningful | 0 | sine, triangle, waves 2–63, narrow pulse 64 (osc 1 only); values above 64 fall back to sine |
| PW | 0 … 127 | 0 | pulse width; 0 = 50% |
| SEMITONE | bipolar | 0 | ±48 effective |
| KEYTRACK | bipolar | +32 | +32 = 1:1 tracking, 0 = fixed pitch |

**OSC 2**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| SHAPE | 0 … 127 | 64 | as osc 1 |
| WAVE | 0 … 63 meaningful | 0 | 64 falls back to sine on osc 2 |
| PW | 0 … 127 | 0 | |
| SEMITONE | bipolar | 0 | |
| DETUNE | 0 … 127 | 32 | narrows with key |
| FM MODE | FM 1 / FM 2 / FM 3 / NOISE / INPUT | FM 1 | |
| FM AMT | 0 … 127 | 0 | |
| FE PITCH | 0 … 127 | 64 | filter envelope → osc 2 pitch (64 = 0) |
| FE FM | 0 … 127 | 64 | filter envelope → FM amount (64 = 0) |
| KEYTRACK | bipolar | +32 | |
| SYNC 2>1 | on/off | off | |

**OSC 3**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| MODE | OFF / SLAVE / SAW / SQUARE / SINE / TRI / WAVE 2–64 | OFF | |
| LEVEL | 0 … 127 | 64 | |
| SEMITONE | bipolar | 0 | |
| DETUNE | 0 … 127 | 40 | |

**UNISON / PHASE**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| VOICES | OFF, 2 … 12 | OFF | |
| DETUNE | 0 … 127 | 48 | |
| SPREAD | 0 … 127 | 127 | |
| LFO PH | bipolar | 0 | inter-voice LFO phase |
| PHASE | 0 … 127 | 0 | oscillator start phase |
| PUNCH | 0 … 127 | 64 | attack transient; 64 = neutral |

**MIXER**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| OSC BAL | 0 … 127 | 0 | osc1 … both (−2 dB each) … osc2 |
| OSC VOL | 0 … 127 | 64 | above 64 also drives the saturation |
| SUB | 0 … 127 | 0 | |
| SUB SHP | 0 … 127 | 0 | 0 = square, 1+ = triangle |
| NOISE | 0 … 127 | 0 | |
| N COLOR | bipolar, 0 = white | 0 | negative = low-pass (dark), positive = high-pass (thin) |
| RING | 0 … 127 | 0 | |
| SATURATION | OFF … HP+FLW (15 types) | OFF | |

**VOICE**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| KEY MODE | POLY / MONO 1–4 / HOLD | POLY | |
| PORTA | 0 … 127 | 0 | |
| TRANSP | bipolar | 0 | |
| SMOOTH | STEP / GLIDE / STEP 2 / GLIDE 2 | STEP | |
| BEND UP | bipolar (±64 semitones) | +2 | |
| BEND DN | bipolar (±64 semitones) | −2 | |
| POLY (max voices) | 1 … 128 | 32 | host parameter |

**FILTERS**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| FILTER 1 | LP / HP / BP / BS / MUTE / ANALOG 2 / BYPASS / ANALOG 4 | LP | |
| CUTOFF 1 | 0 … 127 | 127 | ~24.75 Hz … 21.8 kHz |
| RESO 1 | 0 … 127 | 0 | |
| ENV AMT 1 | 0 … 127 | 0 | |
| KEYFLW 1 | bipolar | 0 | +63 ≈ 100% |
| ENV POL 1 | NEG / POS | POS | |
| FILTER 2 | LP / HP / BP / BS | LP | values above BS → BS |
| CUTOFF 2 | bipolar | 0 | offset from cutoff 1 when linked |
| RESO 2 | 0 … 127 | 0 | |
| ENV AMT 2 | 0 … 127 | 0 | |
| KEYFLW 2 | bipolar | 0 | |
| ENV POL 2 | NEG / POS | POS | |
| ROUTING | SER 4 / SER 6 / PARALLEL / SPLIT | SER 4 | |
| BALANCE | bipolar | 0 | centre |
| KEY BASE | note | C2 | keytrack pivot |
| CUT LINK | on/off | on | |

**FILTER ENVELOPE**

| Parameter | Range | Default |
|---|---|---|
| ATTACK | 0 … 127 | 0 |
| DECAY | 0 … 127 | 46 |
| SUSTAIN | 0 … 127 | 0 |
| SLOPE | bipolar | 0 |
| RELEASE | 0 … 127 | 127 |

**AMP ENVELOPE**

| Parameter | Range | Default |
|---|---|---|
| ATTACK | 0 … 127 | 0 |
| DECAY | 0 … 127 | 127 |
| SUSTAIN | 0 … 127 | 127 |
| SLOPE | bipolar | 0 |
| RELEASE | 0 … 127 | 4 |

### LFO / MATRIX page

**LFO 1**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| RATE | 0 … 127 | 48 | free-running rate |
| CLOCK | OFF … 4 BARS | OFF | overrides RATE |
| SHAPE | SINE / TRI / SAW / SQUARE / S&H / S&G (+ extra) | TRI | |
| SYMM | bipolar | 0 | skew |
| ENV | on/off | off | one-shot |
| MODE | POLY / MONO | POLY | |
| KEYFLW | 0 … 127 | 0 | |
| TRIGGER | on/off | off | key sync |
| >OSC 1 | bipolar | 0 | |
| >OSC 2 | bipolar | 0 | |
| >PW | bipolar | 0 | |
| >RESO | bipolar | 0 | |
| >GAIN | bipolar | 0 | |
| DEST | matrix destination | OFF | assignable |
| AMOUNT | bipolar | 0 | |

**LFO 2** — same as LFO 1, with direct destinations `>SHAPE`, `>FM`, `>CUT 1`, `>CUT 2`, `>PAN`.

**LFO 3**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| RATE | 0 … 127 | 92 | |
| CLOCK | OFF … 4 BARS | OFF | |
| SHAPE | as above | TRI | |
| MODE | POLY / MONO | POLY | |
| KEYFLW | 0 … 127 | 0 | |
| FADE IN | 0 … 127 | 0 | delayed onset |
| DEST | OSC 1 / OSC 1 B / OSC 2 (3–6 reserved) | OSC 1 | |
| AMOUNT | 0 … 127 | 0 | depth in cents |

**MOD MATRIX**

Nine slots: 1, 2A, 2B, 3A, 3B, 3C, 4, 5, 6.

| Parameter | Range | Default |
|---|---|---|
| SOURCE | see Appendix C | OFF |
| DEST | see Appendix C | OFF |
| AMOUNT | bipolar | 0 |

Sources are shared within a lettered family (2A/2B, 3A/3B/3C).

**VELOCITY**

| Parameter | Range | Default |
|---|---|---|
| ENV 1 / ENV 2 | bipolar | 0 |
| RESO 1 / RESO 2 | bipolar | 0 |
| SHAPE 1 / SHAPE 2 | bipolar | 0 |
| PW | bipolar | 0 |
| FM | bipolar | 0 |
| AMP | bipolar | 0 |
| PAN | bipolar | 0 |

### EFFECTS page

**INPUT**

| Parameter | Range | Default |
|---|---|---|
| MODE | OFF / DYNAMIC / STATIC / TO FX | OFF |
| SELECT | 0 = left, 1 = both, 2 = right | 1 (both) |
| RING | 0 … 127 | 0 |

**DISTORTION / BOOST**

| Parameter | Range | Default |
|---|---|---|
| TYPE | OFF … HIGHPASS (12 types) | OFF |
| INTENS | 0 … 127 | 0 |
| BOOST | 0 … 127 | 0 |
| TUNE | 0 … 127 | 32 |

**CHORUS**

| Parameter | Range | Default |
|---|---|---|
| MIX | 0 … 127 | 0 |
| RATE | 0 … 127 | 69 |
| DEPTH | 0 … 127 | 16 |
| DELAY | 0 … 127 | 127 |
| FEEDBACK | bipolar | 0 |
| SHAPE | shape menu | TRI |

**DELAY / REVERB**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| MODE | OFF … SYNC 5+5 | OFF | 26 modes |
| SEND | 0 … 127 | 0 | wet level; 127 = 100% wet |
| TIME / PREDLY | 0 … 127 | 64 | |
| FEEDBK | 0 … 127 | 0 | delay feedback / reverb feedback |
| RATE / DECAY | 0 … 127 | 16 | delay modulation rate / reverb decay |
| DEPTH / ROOM | 0 … 127 | 12 (raw) | delay modulation depth; in reverb modes the same byte is ROOM (displayed 1–4, values above 3 give room 4) |
| SHAPE | shape menu | TRI | delay modulation shape |
| COLOUR | bipolar | 0 | tone |
| CLOCK | OFF … 4 BARS | OFF | overrides TIME |

**SHIMMER**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| AMOUNT | 0 … 127 | 0 | 0 = off |
| LAYERS | OCT / OCT+5TH / 2 OCT / OCT+SUB / 5TH | OCT | |
| GRAIN | 0 … 127 | 100 | grain size |
| TONE | 0 … 127 | 64 | |
| MOD | 0 … 127 | 0 | |
| WIDTH | 0 … 127 | 0 | |
| TAIL | LIMITED / FREE | LIMITED | |
| SWELL | 0 … 127 | 57 | |
| W GLIDE | 0 … 15 | 5 | |

**PHASER**

| Parameter | Range | Default |
|---|---|---|
| STAGES | 1 … 6 | 1 |
| FREQ | 0 … 127 | 48 |
| SPREAD | 0 … 127 | 127 |
| MIX | 0 … 127 | 0 |
| RATE | 0 … 127 | 36 |
| DEPTH | 0 … 127 | 112 |
| FEEDBACK | bipolar | 0 |

**EQUALIZER**

| Parameter | Range | Default |
|---|---|---|
| LOW gain | bipolar (±16 dB) | 0 |
| LOW FREQ | 0 … 127 | 43 |
| MID gain | bipolar | 0 |
| MID FREQ | 0 … 127 | 71 |
| MID Q | 0 … 127 | 51 |
| HIGH gain | bipolar | 0 |
| HIGH FREQ | 0 … 127 | 85 |

**OUTPUT**

| Parameter | Range | Default |
|---|---|---|
| DRY | 0 … 127 | 0 |
| VOLUME | 0 … 127 | 100 |
| PAN | bipolar | 0 |

### ARP / SETTINGS page

**ARPEGGIATOR**

| Parameter | Range | Default | Notes |
|---|---|---|---|
| MODE | OFF / UP / DOWN / UP/DOWN / PLAYED / RANDOM / CHORD | OFF | |
| PATTERN | 0 … 127 | 0 | 0 = straight eighths; 1–61 are table-driven rhythm patterns; 62–127 behave as 0 |
| OCTAVES | 1 … 4 | 1 | |
| CLOCK | clock table | OFF | |
| LENGTH | 0 … 127 | 64 | 127 = legato |
| SWING | 0 … 127 | 0 | |
| HOLD | on/off | off | |
| TEMPO | 63 … 190 BPM | 120 | internal |

### The 60 unnamed patch bytes

| Byte | Default | Note |
|---|---|---|
| 7 | 127 | opaque preserved patch data (the firmware's MIDI part volume byte); no panel control, and CC 7 does not drive the hidden part volume in the plugin |
| 50 | 0 | named `A50` in the engine, never read |
| all others | 0 | no known meaning; preserved so patches round-trip unchanged |

The bytes in the grid are 1, 2, 3, 4, 6, 7, 8, 9, 11–16, 32, 50, 64–66, 92, 95, 96, 103, 104, 111, 120–128, 142, 143, 150–152, 156, 157, 165–168, 179–181, 187, 190, 191, 211, 219, 230, 250–255.

---

## Appendix B — delay and clock tables

### Clock divisions (LFOs, arp, delay, reverb pre-delay)

`OFF, 1/64, 1/32, 1/16, 1/8, 1/4, 1/2, 3/64, 3/32, 3/16, 3/8, 1/16 T, 1/8 T, 1/4 T, 1/2 T, 2/3 BAR, 3/4 BAR, 1 BAR, 2 BARS, 4 BARS`

The four triplet values and the bar values are note lengths against the current tempo (patch `TEMPO`, or the host tempo when `HOST BPM` is on), not against the host's bar grid.

### Dual-tap ratio modes

| Mode | Right tap |
|---|---|
| 2:1 | half the left time |
| 4:3 | 0.75× |
| 4:1 | 0.25× |
| 8:7 | 0.875× |

### Sync modes (sixteenth-note grid)

Two taps: tap A at A sixteenths and tap B at B sixteenths of the current tempo (the sixteenth is halved until the time fits the delay memory):

| Mode | A | B |
|---|---|---|
| SYNC 1+1 | 1 | 1 |
| SYNC 2+1 | 2 | 1 |
| SYNC 3+1 | 3 | 1 |
| SYNC 4+1 | 4 | 1 |
| SYNC 5+1 | 5 | 1 |
| SYNC 2+3 | 2 | 3 |
| SYNC 2+5 | 2 | 5 |
| SYNC 3+2 | 3 | 2 |
| SYNC 3+3 | 3 | 3 |
| SYNC 3+4 | 3 | 4 |
| SYNC 3+5 | 3 | 5 |
| SYNC 4+3 | 4 | 3 |
| SYNC 4+5 | 4 | 5 |
| SYNC 5+2 | 5 | 2 |
| SYNC 5+3 | 5 | 3 |
| SYNC 5+4 | 5 | 4 |
| SYNC 5+5 | 5 | 5 |

---

## Appendix C — modulation destinations

The matrix destination list in engine order. The numbers are the values stored in the patch; entries not listed (59–61, 82–87, 89, 100–101, 114–116, 120–127) are unused gaps in the list, not hidden destinations.

| # | Destination | # | Destination |
|---|---|---|---|
| 0 | OFF | 53 | L2>FM |
| 1 | VOLUME | 54 | L2>CUT 1 |
| 2 | VOLUME 2 | 55 | L2>CUT 2 |
| 3 | PAN | 56 | L2>PAN |
| 4 | TRANSP | 57 | L3 RATE |
| 5 | PORTA | 58 | L3 AMT |
| 6 | O1 SHAPE | 62 | CHO MIX |
| 7 | O1 PW | 63 | CHO RATE |
| 8 | O1 WAVE | 64 | CHO DPTH |
| 9 | O1 PITCH | 65 | CHO DLY |
| 10 | O1 KEYF | 66 | CHO FB |
| 11 | O2 SHAPE | 67 | FX SEND |
| 12 | O2 PW | 68 | DLY TIME |
| 13 | O2 WAVE | 69 | DLY FB |
| 14 | O2 PITCH | 70 | DLY RATE |
| 15 | O2 DETUN | 71 | DLY DPTH |
| 16 | FM AMT | 72 | V>SHP 1 |
| 17 | FE>PITCH | 73 | V>SHP 2 |
| 18 | FE>FM | 74 | V>PW |
| 19 | O2 KEYF | 75 | V>FM |
| 20 | OSC BAL | 76 | V>FENV 1 |
| 21 | SUB VOL | 77 | V>FENV 2 |
| 22 | OSC VOL | 78 | V>RES 1 |
| 23 | NOISE | 79 | V>RES 2 |
| 24 | CUTOFF 1 | 80 | V>AMP |
| 25 | CUTOFF 2 | 81 | V>PAN |
| 26 | RESO 1 | 88 | OSC PH |
| 27 | RESO 2 | 90 | RING |
| 28 | FENV 1 | 91 | N COLOR |
| 29 | FENV 2 | 92 | FX COL |
| 30 | FKEYF 1 | 93 | BOOST |
| 31 | FKEYF 2 | 94 | BST TUNE |
| 32 | F BAL | 95 | DIST INT |
| 33 | FE ATT | 96 | IN RING |
| 34 | FE DEC | 97 | O3 VOL |
| 35 | FE SUS | 98 | O3 SEMI |
| 36 | FE SLOPE | 99 | O3 DET |
| 37 | FE REL | 102 | PH MIX |
| 38 | AE ATT | 103 | PH RATE |
| 39 | AE DEC | 104 | PH DPT |
| 40 | AE SUS | 105 | PH FREQ |
| 41 | AE SLOPE | 106 | PH FB |
| 42 | AE REL | 107 | PH SPRD |
| 43 | L1 RATE | 108 | DLY RATE |
| 44 | L1 SYMM | 109 | DLY SHP |
| 45 | L1>OSC 1 | 110 | FX COL |
| 46 | L1>OSC 2 | 111 | DLY TIME |
| 47 | L1>PW | 112 | DLY FB |
| 48 | L1>RESO | 113 | DRY |
| 49 | L1>GAIN | 117 | MID GAIN |
| 50 | L2 RATE | 118 | MID FREQ |
| 51 | L2 SYMM | 119 | MID Q |
| 52 | L2>SHAPE |  |  |

Sources: `OFF, BEND, PRESSURE, CC 1–4, CC 6, CC 8, CC 9, CC 11–16, CC 64, CC 65, CC 66, AMP ENV, FILT ENV, LFO 1, LFO 2, LFO 3, VELOCITY, VELO 2, KEYFLW, CONST`.
