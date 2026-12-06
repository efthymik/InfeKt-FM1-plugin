# Editor mockup

The interactive HTML mockup of the JUCE editor. Open `index.html` in a browser.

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
- `LFO SHAPE` / `DAMPING` (`p118`) is the delay LFO shape combo in a delay mode and a 0–127 damping knob in a reverb mode.
- Bipolar controls snap to centre and show a centre detent.

All five pages are present: `OSC / FILTER`, `LFO / MATRIX`, `EFFECTS`,
`ARP / SETTINGS` and the hidden `RAW BYTES` page behind the DEFAULTS gate.

`app.js` is the renderer. `style.css` carries the layout chrome, the numeric
fields, the segmented controls and the pickers.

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

The JUCE editor uses the same same-slot controls: `makeControl` selects them by
parameter id while the shared layout table keeps the original widget types.

The fonts in `fonts/` are Manrope (SIL Open Font License, `fonts/OFL-Manrope.txt`).

`status-layout.png` is a rendered snapshot of the header/status layout and the
softened header-button borders.
