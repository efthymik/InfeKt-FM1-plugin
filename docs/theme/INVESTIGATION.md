# Theme / Custom Paint Investigation

Status: first-pass read-only investigation, persisted before any refactor.
Repo baseline: `main` at `6854af9 Overhaul native editor controls and visual pickers` (local untracked `.review/` and `screenshots/tactile dialogs/` were left untouched).
See also: `docs/theme/ECOSYSTEM_FINDINGS.md` for generic cross-ecosystem renderer/theme review and the adopted integration strategy.

## Generated LAF notice

A standalone `JuceLookAndFeel` header generated from theme tokens is **tool-generated output**. Treat it as a generated artifact:

- do not hand-edit a generated `JuceLookAndFeel.h`;
- regenerate it from the authoring tool's token/contract when tokens change;
- this repository's current runtime UI still uses the hand-authored `src/gui/InfektLookAndFeel.h` plus `Theme.cpp` tables; integration of generated LAF output is a separate, gated step that must preserve existing visuals.

## Current theme architecture

### Sources of truth (currently dispersed)

1. **`src/gui/Theme.h`**
   - `Palette` (lines 10-18): ~50 named colour tokens (`bg`, `header`, `tab`, `panel`, `well`, `accent`, `knob*`, `led*`, `button*`, `lcd*`, `osc/flt/env/lfo/mtx/fx/arp/sys`, `dim`, `edited`, …).
   - `SectionChrome` (lines 20-26): five boolean chrome switches.
   - `Skin`, `Appearance` (lines 30-36): active appearance = skin + palette + chrome.
   - `ModalTheme` (lines 71-84): modal panel/card/well colours, radii, gradients, shadow, header/title flags.
   - Helpers: `palette()`, `chrome()`, `isTactileSkin()`, `selectionRingColour()`, `activeAppearance()`, `setActiveAppearance()` (lines 86-98).

2. **`src/gui/Theme.cpp`**
   - `cobaltPalette()` (49-111), `virusRedPalette()` (113-175).
   - `tactilePalette(colorwayId)` (177-240): fixed neutral charcoal ramp plus accent-only cobalt (`#4aa8f0`) / virus-red (`#ff3b30`) colourways; edited indicator swap.
   - Chrome presets: `quietFramesChrome`, `framelessCardsChrome`, `hairlinesChrome` (242-258).
   - `resolveAppearance()` / `activeAppearance()` / `setActiveAppearance()` (260-312).
   - `modalStyle()` + `modalTheme()` (314-384): tactile plates use fixed neutral values (`panel #161616`, `panelBorder #3f3f3f`, `card #1e1e1e`, `cardBorder #353535`, `well #0a0a0a`, `wellBorder #353535`, radii 8/6), flat styles use bluish-charcoal hardcoded values.
   - Fixed semantic meter colours: `meterTrack/Border/Green/Yellow/Amber/Red/Hold` delegated to `ui::theme::meter*`.

3. **`src/gui/ui_layout.h`**
   - Legacy `namespace theme` block (lines 432-495) duplicates many palette constants; currently only `meterTrack/meterBorder/meterGreen/meterYellow/meterAmber/meterRed/meterHold` (lines 488-494) are referenced (by `Theme.cpp` lines 20-26). The rest are legacy/unreferenced and should not be deleted blindly.

4. **`src/gui/InfektLookAndFeel.h`** (hand-authored, 635 lines)
   - Holds `Appearance appearance_` copy (line 48-60); `applyAppearance()` (63-103) pushes palette into standard JUCE colour IDs.
   - Flat palette-driven drawing methods use `appearance_.palette`/`palette()`.
   - Tactile-specific draw methods (lines 436-635) mix palette tokens with hardcoded tactile greys/overlays: e.g. `0xffb5b5b5` alpha 0.26 (458), `0xff0c0c0c` alpha 0.6 (494), `0xff303030` (501), `0xff0d0d0d` (503), `0xffd1d1d1` alpha 0.5 (516), `0xff5c5c5c` (546), `0xff323232` (550), `0xff0d0d0d` (552), plus white/black alpha overlays.

5. **Global state / appearance switching**
   - `InfektEditor.h` owns `InfektLookAndFeel lookAndFeel_` (line 52).
   - `InfektEditor.cpp` resolves settings into `Appearance` (line 65), calls `setActiveAppearance(lookAndFeel_.appearance())` (1629) and on change calls `setActiveAppearance(...)` + `lookAndFeel_.setAppearance(...)` (1744-1746).
   - Custom painters read the global `palette()` / `modalTheme()` helpers, while LAF reads its stored `appearance_` copy.

## Custom paint inventory (outside LookAndFeel)

All paths are relative to `src/gui/`.

| File / function (line) | Role | Palette tokens used | Hardcoded / fixed values |
|---|---|---|---|
| `Controls.cpp` `ParamControl::paint` (1719) | Control labels | `label`, `labelHot` | — |
| `Controls.cpp` `KnobControl::paint` (1843) | Value/label overlay around slider | `label`, `labelHot`, `value`, `wellText` | — |
| `Controls.cpp` `NumericFieldControl::paint` (1977) | Numeric display well | `accent`, `well`, `wellLine`, `wellText` | black/white alpha shading |
| `Controls.cpp` `SegmentedControl::paint` (2172) | Segmented strip/grid | `accent`, `buttonLine`, `knobRimHot`, `label`, `lcd`, `well`, `wellLine` | **tactile hardcoded** `#2c2c2c`, `#292929`, `#bcbcbc` + white/black overlays (2199/2216/2223) |
| `Controls.cpp` `StepButton::paintButton` (2292) | `<`/`>` steppers | `tabText`, `title` | white alpha overlay |
| `Controls.cpp` `LfoShapeControl::paintScope` (145) | LFO/chorus/delay shape scope | `accent`, `well`, `wellLine` | fill accent alpha `0.20→0`, stroke 1.8px, radius 3px |
| `Controls.cpp` `ComboControl::drawWaveGraph` (2639) | OSC1/2 wave scope | `accent`, `well`, `wellLine` | fill alpha `0.20→0`, stroke 1.8px, radius 3px |
| `Controls.cpp` `WaveDisplayControl::paint` (2454) + `paintMiniWave` (278), `paintOsc3Symbol` (297) | OSC3 waveform display | `label` (outer), passed `accent`/dimmed | stroke widths/alphas fixed |
| `Controls.cpp` `paintFilterCurve` (437) | Filter picker icons | `accent`, `dim` (MUTE) | fill alpha 0.16, stroke alpha 0.95/0.78 |
| `Controls.cpp` `FilterSelectorControl::paint` (2811) + `paintFilterResponseCurve` (507) | Live filter response scope + stepper | `well`, `wellLine`, `knobRimHot`, `wellText`, `accent`, `dim` | fill alpha 0.16, stroke 0.95/0.78, 1.5px |
| `Controls.cpp` `RoutingFlowControl::paint` (2892) + `paintRoutingMiniDiagram` (560), `paintRoutingDiagram` (644) | Filter routing schematic | `accent`, `title`, `well`, `wellLine`, `knobRimHot`, `label`, `labelHot` | **hardcoded box fill `#131c26`, box line `#6c7c92`** (567-568, 658-659) |
| `Controls.cpp` `EnvelopeCurveControl::paint` (3174) + `paintEnvelopeGeometry` (3113) | Inline envelope CURVE | `well`, `wellLine`, `knobRimHot`, `label`, `accent` | fill accent `0.22→0.02`, stroke 1.6px |
| `Controls.cpp` `EnvelopeEditorOverlay::paint` (3242) | Envelope editor modal | `title`, `label`, `hint`, `accent` + `ModalTheme` | black veil alpha 0.70; handle sizes fixed |
| `Controls.cpp` `paintModalPanel/Card/Heading` (335/361/385) | Shared modal/picker surfaces | `title`, `accent` + `ModalTheme` | black shadow alpha 0.38/0.30, white top highlight 0.045 |
| `Controls.cpp` picker overlays: `WavePickerOverlay::paint` (760), `PatternPickerOverlay` (947), `DistortionPickerOverlay` (1151), `FilterPickerOverlay` (1380), `RoutingPickerOverlay` (1522) | Wave/distortion/filter/routing/pattern pickers | `accent`, `title`, `label`, `hint`, `sep` + `ModalTheme` | black modal veil `0.70`/`0.66` |
| `Controls.cpp` `AmountControl::paint` (3553) | Mod-matrix slider value readout | `title` | — |
| `Panels.cpp` `SectionPanel::paint` (201) | Outer panel chrome/header/borders/shadow | `panel`, `panelHead`, `panelLine`, `sep`, `title`, `hint` | white/black alpha highlights/shadows |
| `Panels.cpp` `MatrixSection::paintBody` (362), `ChainSection` (442), `PatchSection` (508), `StateSection` (540), `DefaultsSection` (632) | Panel bodies/labels/chain buttons | `hint`, `label`, `title`, `sep`, `accent`, `well`, `wellLine` | white live-chain text |
| `Meters.cpp` `HeaderMeter` (139-162), `OutputMeterComponent` (164-199) | VU/header/output meters | `title` readout only | fixed semantic `meter*` colours from `Theme.cpp` / `ui_layout.h` (intentionally skin-independent today); `-60 dB` floor |
| `InfektEditor.cpp` custom header/logo/LCD/footer/popup chrome (lines ~140-800, 1656) | App chrome + LCD/footer/logo | `bg`, `header*`, `footer*`, `lcd*`, `title`, `hint`, `label`, `accent`, `edited`, `arrow`, `well`, `wellLine`, `buttonHot`, `panel*` | white/black alpha overlays, logo text hardcoded `INFEKT`/`-FM1` |
| `InfektEditor.cpp` appearance menu rows (line ~405) | Appearance dropdown | `panelHead.darker(...)`, `wellLine`, `title`, `label` | tactile-dependent darkening constants |
| `PatchBrowser.cpp` `paintBrowserPanel` (25), `PatchBrowser::paint` (327), `paintListBoxItem` (424) | Browser modal/list | `title`, `hint`, `label`, `accent` + `ModalTheme` | black shadows/veil alpha values |

## Hardcoded values that exist outside the palette today

- Routing flow boxes: `Controls.cpp:567-568` and `:658-659` (`#131c26`, `#6c7c92`).
- Tactile segmented control keys/labels: `Controls.cpp:2199,2216,2223` (`#2c2c2c`, `#292929`, `#bcbcbc`) plus white/black interpolation overlays.
- Tactile LAF drawing: `InfektLookAndFeel.h` lines listed above (`#b5b5b5`, `#0c0c0c`, `#303030`, `#0d0d0d`, `#d1d1d1`, `#5c5c5c`, `#323232`, …).
- Tactile modal plates and flat modal themes: `Theme.cpp:326-383` fixed ARGB constants; `selectionRingColour()` uses `accent` alpha `0.60` tactile / `0.50` flat.
- Fixed semantic meters: `ui_layout.h:488-494` and `Theme.cpp:20-47`.
- Scope/paint style constants: fill alpha ramps and stroke widths in `Controls.cpp` (wave `0.20→0`, envelope `0.22→0.02`, filter fill `0.16`, stroke `1.5–1.8px`, modal shadows/veils `0.30–0.70`). Decide per item whether it is a design token or an intentional fixed style constant; do not silently change values during tokenization.
- Legacy `ui::theme` palette in `ui_layout.h:432-495` is duplicated/manual; only meter constants are currently referenced. Preserve until proven dead.

## Existing verification coverage

- `tests/juce_processor_test.cpp` checks appearance resolution/settings migration and tactile colour invariants (around lines 200-390, 340-390).
- Snapshot tests render editor pages, patch browser, and appearance matrix (`flat/cobalt`, `tactile/virus-red`) around lines 1440-1580.
- `screenshots/` contains the accepted visual reference set (`00`–`07` PNGs) and an untracked `tactile dialogs/` folder (leave untouched unless gated).
- `build/` is local and gitignored; rebuild with the project's CMake/Ninja flow before running tests.

## Key risks to preserve against

1. **Manual theme work is distributed**: `Theme.cpp` palette tables, `ui_layout.h` legacy theme constants, `Theme.cpp` modal themes, tactile LAF literals, and custom paint literals are all part of the accepted look. Any refactor must move values into tokens **with exact original values**, not re-derive/re-tune them.
2. **Global mutable appearance vs LAF copy**: custom painters call global `palette()`/`modalTheme()`, while `InfektLookAndFeel` stores an `Appearance` copy; editor updates both manually. A unified provider must keep these in sync.
3. **Generated LAF vs hand-authored LAF**: external `JuceLookAndFeel.h` output must not overwrite hand-authored `InfektLookAndFeel` until a gated parity switch; generated header is an artifact, not source to edit by hand.
4. **Silent visual drift**: hardcoded overlays/alphas and tactile branches are easy to alter while "cleaning up". Freeze baseline snapshots before touching values.
