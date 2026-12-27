# Cross-Ecosystem GUI / Theme Findings

Generic reference review of common non-bitmap GUI approaches for audio plugins. Project names, personal identifiers and machine details are intentionally omitted.

## Approaches observed

### A. SVG sprite + XML skin/token engine on a native plugin toolkit
- Skin bundle = XML layout/tokens + SVG sprite sheets; states stacked in one SVG per control; optional SVG hover overlays.
- XML carries hierarchical color tokens, component classes/property inheritance, layout overrides/group offsets/hiding, and text labels (bundled font or control-bound text).
- Standard controls use native toolkit drawing; complex/chrome art is SVG rendered by the toolkit's SVG drawable; runtime text uses a bundled font or SVG paths.
- Optional multi-resolution PNG fallback exists, but vector assets are the recommended path.
- Conclusion: good authoring/skin model, but still two drawing paths (SVG assets + native widget code); not browser-to-plugin pixel parity.

### B. SVG panels + NanoVG-style immediate vector widgets
- Static panels authored as SVG; SVG parsed to vector objects, drawn by a GPU vector context.
- Interactive widgets are code drawing primitives through the same vector context.
- Conclusion: coherent single runtime renderer per target; no web/plugin parity promise.

### C. Multi-backend C++ UI layer ("Canvas" abstraction)
- One C++ UI/view + layout + theme token tables draws through a small abstract canvas API (`fillRect`, `strokeRect`, circles, arcs, polylines, curves, gradients, text, clip, layer).
- Backends compiled from the same UI source:
  - native platform 2D API,
  - Cairo for offscreen snapshots/one native backend,
  - HTML Canvas 2D through WebAssembly for a browser demo.
- Icons are vector primitives in code; fonts are bundled/known; theme palettes are C++ token structs.
- Layout is C++ constants + pure geometry functions shared by paint, hit-testing and snapshots; no CSS/DOM/JSON layout duplicate.
- Backend differences (font metrics, AA) are documented and accepted; pixel tests avoid text/AA edges instead of hand-tuning layout.
- Conclusion: strongest practical blueprint for single-source multi-target UI without perpetual manual calibration.

### D. GPU/OpenGL shader vector widgets + JSON skin tokens
- UI is drawn with OpenGL shader primitives; JSON skin file defines color tokens + dimensions + per-section overrides.
- SVG is used only for icon/logo paths converted to native vector paths.
- Fonts bundled as binary data (multiple weights/families).
- Controls are code/shader-driven, not bitmap skins.
- Conclusion: strong GPU vector + token model; still native/plugin runtime only, no browser reference parity.

### E. JUCE-native vector plugins using helper/widget frameworks
- Two reviewed examples:
  - One has a centralized ~31-token color map + layout constants in a globals header, but many hardcoded white/black/alpha/gradient values remain across custom widgets and panels; no runtime theme file/editor; manual C++ layout bounds; whole-editor affine scale wrapper; bundled fonts; pure JUCE vector drawing.
  - Another uses a custom `LookAndFeel` + widget/utility modules, SVG logo/icons via native SVG drawable, bundled font, blur helper; palette hard-coded in LAF constructor; no theme engine.
- Helper frameworks provide plugin/parameter/DSP/SVG/utility widgets, not a layout/theme/renderer abstraction.
- Conclusion: suitable for native-only plugin polish; does not solve multi-target/browser parity or theme authoring.

### F. Pre-rendered PNG asset + JSON layout synth
- JSON control coordinates + embedded PNG sprites; runtime rescales sprite assets per zoom into on-disk caches.
- Conclusion: avoids vector complexity only via bitmap assets; rejected for the no-prebaked-PNG goal.

## Adopted direction for this plugin

1. **Keep the existing plugin GUI/renderer as the canonical runtime.** The current hand-authored LookAndFeel + custom paint + layout is functional and visually accepted. Do not replace it wholesale with a generated LAF or move to another toolkit.
2. **External authoring tool = token/theme lab only.** It may export a generated token header/data and a generated LAF specification, treated as software-generated input (never hand-edit generated output). Browser output is not a pixel-parity target.
3. **Generated tokens feed the existing renderer via an adapter** (legacy tables remain defaults/fallbacks). Token values cover palette, modal tokens and custom-paint tokens; renderer-specific constants (tactile knurling/gradients/shadows/blur/AA) remain hand-tuned style constants in the plugin, not regenerated token values.
4. **First real integration = one new theme/colorway pilot** through the full pipeline:
   author tokens externally -> export generated tokens/LAF -> map into existing `Appearance`/`Palette`/`ModalTheme`/custom-paint token layer -> snapshot compare -> hand-tune only renderer constants -> accept as an additional appearance.
5. **Preserve existing defaults.** Current palettes/modes/chrome/tactile visuals stay unchanged until an explicit gated acceptance. Generated LAF may later be considered for standard controls only after token mapping and parity checks; custom paint stays plugin-owned.
6. **Prerequisite:** complete `docs/theme/TOKEN_CONTRACT.md` mapping every existing manual table/literal to token names and exact default values; baseline snapshots/token dump first.

## Near-term plan for this repository

1. **Baseline freeze** — build, run existing appearance/settings tests and editor snapshots; capture token dump for every built-in appearance/skin. No visual changes.
2. **Token contract** — write `docs/theme/TOKEN_CONTRACT.md` from `INVESTIGATION.md` inventory; every legacy value keeps its exact current default.
3. **Adapter + token model** — add aggregate token view and legacy adapter/compatibility shims; existing renderer unchanged; snapshots must match byte/visually.
4. **Custom-paint token migration** — migrate scopes/filter/envelope/routing/modals/panels/editor chrome/meters group-by-group; no value retuning.
5. **External tool token ingestion** — accept generated token data for one new theme/colorway; map into existing appearance; hand-tune renderer constants only as needed.
6. **Documentation & tests** — token contract, generated-LAF provenance notice, snapshot/token-dump regression tests.

## Guardrails

- Never edit generated LAF output by hand.
- Do not mention external authoring-tool names in this repository; refer to “external authoring tool” / “generated tokens”.
- No personal data, hostnames, machine specs or private paths in committed docs.
- Commit locally only unless explicitly instructed to push.
- Do not add untracked local folders (`.review/`, screenshot scratch) to commits.
