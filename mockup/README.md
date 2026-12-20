# Editor mockup

The interactive HTML mockup of the JUCE editor. Static files only — open
`index.html` directly in a browser (via `file://`, no server, no build step).

It reads the same tables as the plugin and runs the same layout arithmetic
(`src/gui/LayoutEngine.cpp`), so the geometry matches the editor. The mockup
also implements the editor's same-slot controls:

- `WAVE` is a dropdown, not a knob.
- `UNISON VOICES`, `MAX VOICES` (`POLY`), `ARP PATTERN`, `ARP OCTAVES` and
  `ARP TEMPO` are numeric fields: drag up/down, wheel to step, click to type,
  Enter/blur to commit, Escape to cancel.
- `ENV POL`, `SUB SHP`, `INPUT SELECT`, `ROUTING`, `LFO MODE` and `SMOOTH` are
  segmented controls.
- `KEY BASE` remains a normal knob.
- `LFO SHAPE` / `DAMPING` (`p118`) is the delay LFO shape combo in a delay
  mode and a 0-127 damping knob in a reverb mode (live same-slot swap).
- Bipolar controls snap to centre and show a centre detent.

All five pages are present: `OSC / FILTER`, `LFO / MATRIX`, `EFFECTS`,
`ARP / SETTINGS` and the hidden `RAW BYTES` page behind the DEFAULTS gate.

## Entry points

- `index.html` — flat theme (`app.js` + `style.css`).
- `index-alt-cobalt.html` — tactile hardware skin in Cobalt (`app-alt.js` +
  `style-alt.css`): flat charcoal panels with bevel edges, flat caps with a
  knurled skirt and glowing cobalt value arcs, glass LCD, charcoal chrome.
- `index-alt-red.html` — the same tactile hardware skin in Virus Red
  (`app-alt-red.js` + `style-alt-red.css`): identical charcoal chassis and
  geometry, with the red accent applied only to the colored controls (knob
  arcs, lit segments, active borders, LEDs, slider fills, LCD accents).

All three share `layout.js` and `data.js`, so the geometry is pixel-identical;
only paint and palette differ. The skin palette (`TSKIN`) is mockup-local and
overrides the shared theme at runtime.

## Behaviour shared by all mockups

- The logo subtitle reads `VA SYNTHESIZER`.
- Section headers, dropdowns and numeric fields use plain typography and flat
  geometry, with no extra glyphs or grip dots.
- Numeric fields are rendered as strips with the same geometry as the
  dropdowns (`w-6 x comboH`), centred white value, drag/type/wheel unchanged.
- Control values and LCD source/name are white in every colorway; the accent
  is confined to knob arcs, selected segments, active borders, LEDs and fills.
- BROWSE uses neutral button styling at rest and reacts on hover/press.
- The header and tab strip are one continuous plate. Tabs are borderless
  labels; hover and the selected tab draw an inset rounded fill (selected =
  `tabOn` + white text). The first pill starts on the same x as the panel
  grid's left edge. The engine status line sits at the free right end of the
  strip and compacts when the fifth RAW BYTES tab is shown.
- **FX context muting** (`ctxOffFor()` + `FX_OFF_MUTE` in
  `app.js`/`app-alt.js`/`app-alt-red.js`): when the FX mode (`p112`) is `OFF`,
  every control in `DELAY / REVERB` and `SHIMMER` mutes — including the MODE
  selector, which stays clickable at reduced opacity — except `SEND` (`p113`),
  which still takes the dry signal down, and `CLOCK` (`p148`), which is live in
  delay modes and as the reverb pre-delay clock in reverb modes (muted only
  when OFF). Muted controls are grayed out
  (`.ctl.off { opacity: .35; filter: grayscale(.7); }`), value arcs included.
  Panels keep their normal face; only controls mute.

`app.js` is the flat renderer. `style.css` carries the layout chrome, the
numeric fields, the segmented controls and the pickers. `app-alt.js` /
`style-alt.css` and `app-alt-red.js` / `style-alt-red.css` are the same
renderer with the tactile skin layered on (`TSKIN` palette, `KSKIN` knob
paint); the two tactile files share the neutral chassis and white text and
differ only in their accent family.

## JUCE parity

The C++ editor in `src/gui/` implements the same layout and same-slot controls;
`makeControl` selects them by parameter id while the shared layout table keeps
the original widget types. `settings.json` carries `gui`, `chrome` and
`colorway`; theme values are in `src/gui/Theme.cpp`.

## Generated files

- `layout.js` and `src/gui/ui_layout.h` are generated from
  `resources/ui/layout.json` (pages, sections, controls), together with the
  theme and metrics, by `tools/gen_ui_layout.py`.
- `data.js` holds the parameter table, the INIT patch and the factory patch
  names, written by `gen_data.py` from `tools/params.json` and
  `resources/factory/`.

After editing `layout.json`:

```sh
python tools/gen_ui_layout.py
python mockup/gen_data.py      # only if params.json or the banks change
```

The fonts in `fonts/` are Manrope (SIL Open Font License, `fonts/OFL-Manrope.txt`).
