# Editor mockup

A static HTML rendering of the JUCE editor, for reviewing layout, sizes and
colours without building the plugin. Open `index.html` in a browser.

It reads the same tables as the plugin and runs the same layout arithmetic
(`src/gui/LayoutEngine.cpp`), so the geometry matches the editor. Drawing is
limited to what the JUCE side does: flat fills, 1 px outlines, arcs and
Manrope text.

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

`status-layout.png` is a rendered snapshot of the header/status layout and the
softened header-button borders.
