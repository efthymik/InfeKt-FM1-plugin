# InfeKt-FM1 — mockup state & JUCE port handoff

This document is the single source of truth for the current state of the
`mockup/` folder after the design-iteration session.

**C++ port status (2026-12-10):** the §4 corrections and the §5 tactile skin are
implemented in `src/gui/` with `gui` / `chrome` / `colorway` in `settings.json`.
`gui` is `tactile` or `flat`; `chrome` is flat-only; `colorway` is a full palette
in flat and an accent-only override in tactile. `index-alt-cobalt.html` and
`index-alt-red.html` are the two tactile reference entry points.

---

## 1. What the mockup is

`mockup/` is a static, server-less HTML/CSS/JS mockup of the plugin editor
(open `index.html`, `index-alt-cobalt.html` or `index-alt-red.html` directly
via `file://`, no build step, no serving). It:

- renders every page from the **shared layout tables** — `layout.js`, which is
  generated from `resources/ui/layout.json` by `tools/gen_ui_layout.py`
  (pages, sections, controls, theme, metrics);
- runs the **same layout arithmetic** as the plugin (`src/gui/LayoutEngine.cpp`);
- reads the **same parameter table** — `data.js`, written by `mockup/gen_data.py`
  from `tools/params.json` and `resources/factory/`;
- adds same-slot interaction controls the shared layout keeps as widgets:
  WAVE is a dropdown, `UNISON VOICES` / `MAX VOICES (POLY)` / `ARP PATTERN` /
  `ARP OCTAVES` / `ARP TEMPO` are drag/type numeric fields, `ENV POL`,
  `SUB SHP`, `INPUT SELECT`, `ROUTING`, `LFO MODE`, `SMOOTH` are segmented
  buttons, `KEY BASE` stays a knob, and p118 is the delay LFO-shape combo in a
  delay mode / 0-127 damping knob in a reverb mode (live same-slot swap in
  `dampingControl()`).
- fonts: Manrope (SIL OFL) in `mockup/fonts/`.

File inventory (mockup/):
- `index.html` — **original flat theme** (entry point, uses `app.js` + `style.css`)
- `index-alt-cobalt.html` — **tactile hardware skin, Cobalt** (uses `app-alt.js` + `style-alt.css`)
- `index-alt-red.html` — **tactile hardware skin, Virus Red** (uses `app-alt-red.js` + `style-alt-red.css`)
- `app.js` / `app-alt.js` / `app-alt-red.js` — renderer + interaction (alt adds the skin palette + knob skin; red swaps only the accent family)
- `style.css` / `style-alt.css` / `style-alt-red.css` — layout chrome + control skins
- `layout.js`, `data.js`, `gen_data.py`, `fonts/`, `README.md`

All entry points share `layout.js` and `data.js`; the geometry is
pixel-identical between them. All rendering is plain DOM + inline-styled
absolutely-positioned divs inside `#canvas` (1120x620) plus inline SVG for
knobs and slider handles.

## 2. Git state (nothing committed)

```
 M mockup/README.md
 M mockup/app.js
 M mockup/style.css
?? mockup/app-alt.js
?? mockup/app-alt-red.js
?? mockup/index-alt-cobalt.html
?? mockup/index-alt-red.html
?? mockup/style-alt.css
?? mockup/style-alt-red.css
```

`app.js`/`style.css` carry behaviour changes that apply to every mockup (see §4);
the `app-alt*`/`style-alt*` files additionally carry the tactile skin (see §5).
The committed HEAD still has the pre-iteration originals.

Reference material for the look lives in
`InfeKt-FM1-plugin Hardware UI notes and images/` (e.g. `image_3ff21ceb.jpg`).

## 3. Theme tables

Base theme (`window.UI.theme` in `layout.js`, shared with the JUCE editor) uses
white value text. The tactile skins override it at runtime with a mockup-local
palette (`TSKIN` in `app-alt.js` / `app-alt-red.js`) and re-emit every key as a
CSS custom property.

The neutral chassis is identical in both tactile files:

```
bg #33383e  header #282c30  headerLine #0a0c0f
tab #26292e tabLine #0b0d10 tabText #a7b0bc
tabOn #30343a tabOnLine #0b0d10 tabOnText #ffffff
panel #212429 panelLine #0b0d10 panelHead #1a1d21
knob #2e3238 knobRim #565d68 knobRimHot #c6cfdb
track #14171b well #0c1014 wellLine #3a4148
led #272a2f ledOff #3f4750
button #272b30 buttonLine #0b0d10 buttonText #cdd4de buttonHot #9aa4b0
lcd #0a0e13 lcdLine #06070a
```

Only the accent family changes:

```
Cobalt     accent/ledOn #4aa8f0  edited #ff7b72
Virus Red  accent/ledOn #ff3b30  edited #ffb454
```

Control values and LCD source/name stay white in both colorways; the LCD hint
is neutral `#9ca7b6`. In the tactile skins the colorway is geometry/state-only:
knob arcs and glow, selected segments, active borders, LEDs, slider fills and
signal-flow live borders. Panels, headers, tabs, caps and labels stay neutral.

## 4. Behaviour/visual changes shared by BOTH mockups (vs committed HEAD)

These live in `app.js` and are mirrored in `app-alt.js` and `app-alt-red.js`:

1. **Logo subtitle** reads `VA SYNTHESIZER` (was `FM SYNTHESIZER`).
2. **No colored section mark** — the 3x11 colored tick at the left of every
   section header is gone; titles start at x=17.
3. **No dropdown arrows anywhere** — the wave-combo "⌄" text caret, the
   hand-drawn SVG chevron on every `combo` select, the same chevron inside
   `dampingControl()`, and the small "▾" picker hint next to picker knobs are
   all removed. `.combo` padding is `0 8px`. Pickers still open: wave combos
   open on click, picker knobs open on click (220 ms click-vs-drag timer).
4. **Numeric drag fields are dropdown-proportioned** — rendered as
   `box("numfield", 3, 13, w-6, M.comboH)` — the same strip geometry as the
   dropdowns, with the dashed "grip" dots removed. Drag up/down, wheel steps,
   click-to-type, Enter/blur commit, Escape cancel behaviour is unchanged.
5. **FX context muting** (mockup-local, see `ctxOffFor()` + `FX_OFF_MUTE`):
   - `isReverb()` = `p112` in 2..4; FX modes: 0 = OFF, 1 = delay, 2-4 reverb.
   - The shared layout table only flags `reverbFull` (FULL), `s1` (LAYERS),
     `s6` (TAIL) with `ctx: "reverb"`.
   - Mockup-local additions in `FX_OFF_MUTE`:
     `p113 SEND, p114 TIME, p115 FEEDBACK, p116 RATE, p117 DEPTH, p118 LFO
     SHAPE/DAMPING, p119 COLOUR, p148 CLOCK, reverbFull`.
   - Semantics: when `p112 === 0` (FX OFF) **everything mutes, including the
     MODE selector itself** (it stays clickable at reduced opacity); `p148
     CLOCK` is only live in the delay mode (`p112 === 1`); `ctx: "reverb"`
     controls mute outside reverb modes.
   - Muted control style (CSS, both stylesheets):
     `.ctl.off { opacity: .35; filter: grayscale(.7); }`
   - **No panel-level darkening** — a deliberate decision: disabled panels
     (SHIMMER, DELAY/REVERB when off) keep their normal face; only controls
     gray out. There is no `.secoff`/whole-panel filter anymore.
6. **Tab bar** — zero-gap tabs on a recessed plate; the tactile plate is
   `#212429` with a 1px top highlight and bottom shadow. BROWSE is neutral at
   rest; it only reacts on hover/press.
7. **Text** — control values and LCD source/name are white in every colorway;
   the LCD hint is neutral grey. Accent is geometry/state only.

Everything else (layout arithmetic, knob ranges, pickers, LED toggles, matrix,
chain, patch/defaults/state panels, five pages incl. hidden RAW BYTES behind
the DEFAULTS gate) is unchanged from the committed mockup.

## 5. The tactile skins (`index-alt-cobalt.html`, `index-alt-red.html`) — deltas on top of §4

`app-alt.js` = `app.js` + Cobalt skin; `style-alt.css` = `style.css` + skin.
`app-alt-red.js` / `style-alt-red.css` are the same tactile files with the
Virus Red accent family; the neutral chassis and geometry are identical.

### Knobs (`knob()` in app-alt.js / app-alt-red.js, ~line 165)
All geometry (hit area, 40 px / small 28 px squares, angles -135..+135) is
identical to the shared layout; only the paint differs. Paint order inside the
size x size SVG:
1. drop shadow: circle r=.36s at cy+.045s filled with a radial gradient
   `rgba(0,0,0,.38)` -> transparent (each knob gets a unique gradient id);
2. track arc r=.425s, stroke width .07s, `rgba(172,182,196,.26)`, round caps;
3. value arc: three strokes on the same arc — halo `rgba(74,168,240,.13)` at
   2.2x width, bloom `rgba(74,168,240,.26)` at 1.4x, core `T.accent` at 1x;
4. knurled skirt: dashed circle r=.272s, stroke .055s, 48 ticks,
   `rgba(10,12,15,.6)`;
5. cap: circle r=.30s, flat fill `#2c3036`, 1 px outline `#0b0d10`;
6. top bevel: arc r=.288s from -118 deg to -8 deg, 1.2 px,
   `rgba(255,255,255,.10)` (hover/drag: `.38`);
7. bipolar centre detent tick at 12 o'clock (r .305s-.365s);
8. pointer line r .09s-.26s, width max(1.6, .055s), `#e6ecf3`.
Hot state brightens the bevel only.

### Panels & chassis (`style-alt.css`)
- chassis `#canvas` background: flat `#34383e` (no texture);
- `.sec`: flat `#212429`, 1 px border `#0b0d10`, radius 3 px, bevel shadows
  `inset 0 1px 0 rgba(255,255,255,.05)`, `inset 0 -1px 0 rgba(0,0,0,.35)`,
  side insets `.02`/`.15`, outer `0 2px 5px rgba(0,0,0,.3)`. No stipple/brush
  texture, no screws;
- `.sechead`: flat `#1a1d21`, bottom border `#0a0c0f`, radius 2px top corners;
- all widget faces are **flat colours** (no gradients): buttons `#272b30`,
  tabs `#26292e` (on: `#30343a`), LED caps `#272a2f`, wells `#0d1014` — the
  raised look comes purely from the hairline top highlight + dark lower edge +
  small drop shadow;
- lit segmented buttons: `background: var(--accent)`, **dark text `#0d1014`**
  (contrast fix), glow `color-mix(in srgb, var(--accent) 45%, transparent)`;
- LCD: `.lcd` = `#0a0e13`, 1 px `#06070a`, radius 3 px, deep inset shadow
  (`inset 0 1px 4px rgba(0,0,0,.55)`), radius-2 scanline-free (stipple
  removed); titlebar plate `#282c30` with bevel edges; logo has a soft cobalt
  text glow `0 0 14px rgba(74,168,240,.35)`;
- slider thumbs (mod-matrix amounts): charcoal metal `#2e3339` with dark
  outline; zero mark `#565d68`;
- pickers inherit the palette via CSS vars.

## 6. Things deliberately NOT in the mockup

- No graphs/displays for waveforms, envelopes or LFO shapes beyond what the
  shared layout already contains.
- No panel-level "disabled" darkening (rejected during iteration).
- No amber colorway (the tactile pair is Cobalt and Virus Red).
- No screws, brushed-metal textures, gradients or dome highlights (rejected).
- The mockup does not re-flow on resize; it scales via the prototype bar
  (90-200 %) or the 1280x720 frame.

## 7. Porting notes for the JUCE editor (implemented)

- The layout source of truth stays `resources/ui/layout.json` ->
  `tools/gen_ui_layout.py` -> `layout.js` + `src/gui/ui_layout.h`; theme and
  metrics now carry the white value text and zero tab gap.
- §4 items 1-5 are editor behaviour: FX muting dims controls (the MODE
  selector stays interactive at reduced opacity); value text is white;
  BROWSE is neutral at rest.
- §5 is implemented in `InfektLookAndFeel` and `Panels`: shadow, track,
  halo/bloom/core arcs, knurl ring, flat cap + outline + top bevel, pointer;
  the fixed tactile panel face and bevels. Cobalt accent `#4aa8f0`; Virus Red
  accent `#ff3b30`; both share the neutral chassis and white text.
- The same-slot p118 swap (combo <-> damping knob) and the same-slot
  dropdown/numfield/segment substitutions are in the plugin's `makeControl`
  path (per README); the mockup's `dampingControl()` remains the reference.

## 8. How to verify without serving

```
google-chrome --headless=new --disable-gpu --no-sandbox \
  --window-size=1160,700 --screenshot=out.png --virtual-time-budget=3000 \
  "file://<repo>/mockup/index.html"
```
(page switches in headless runs are done by appending a one-off script that
clicks `#canvas .tab`).
