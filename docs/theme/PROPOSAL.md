# Theme Refactor Proposal — Unify Custom Paint with the LAF Token Path

Status: proposed, not implemented. Read `docs/theme/INVESTIGATION.md` first.

## Goal

Make every custom-painted widget consume theme tokens through the same authoritative token path as LookAndFeel, while preserving **all existing manual theme work** (the hand-tuned Cobalt, Virus Red, tactile, chrome, modal, tactile LAF and custom-paint values) bit-for-bit.

## Non-negotiable preservation rules

1. **No visual retuning in the refactor.** Every existing manual colour, alpha ramp, radius, stroke width and chrome flag gets a named token whose default value is the **exact current literal/table value**.
2. **Legacy tables stay as the default provider.** `cobaltPalette()`, `virusRedPalette()`, `tactilePalette()`, chrome presets, `modalTheme()` and `selectionRingColour()` remain authoritative for existing appearances.
3. **Incremental migration only.** Add contracts/aliases first, migrate widgets group by group, keep old accessors as shims during migration.
4. **No generated-header overwrite.** A tool-generated `JuceLookAndFeel.h` is generated output and must not be hand-edited in place; the hand-authored `InfektLookAndFeel` stays runtime until a gated parity switch.
5. **Snapshot gate each step.** Existing snapshots and token value dumps must match before/after for every appearance combination.

## Target architecture

### 1. One token model

Introduce a single aggregate token view (names provisional) covering:

- existing `Palette` fields (unchanged names/values);
- `ModalTheme` fields;
- custom-paint tokens currently hidden in literals:
  - scope/trace: `scopeWell`, `scopeWellLine`, `scopeTrace`, `scopeFillTop`, `scopeFillBottom`, `scopeHotRim`, `scopeMuted`, plus explicit style constants (stroke widths/radii) separated from colours;
  - routing flow: `flowBoxFill` (`#131c26`), `flowBoxLine` (`#6c7c92`), `flowArrow` (`accent`);
  - tactile custom paints: `tactileKey`, `tactileKeySelected`, `tactileKeyText`, `tactileKeyLine`, `tactileKnobBody`, `tactileKnobRim`, `tactileKnobPointer`, etc. — initial values copied from `InfektLookAndFeel.h` / `Controls.cpp` literals and `tactilePalette()`;
  - modal tokens: every field of `ModalTheme` including tactile plate values (`#161616`, `#3f3f3f`, `#1e1e1e`, `#353535`, `#0a0a0a`) and flat modal styles;
  - meter tokens: `meterTrack/Border/Green/Yellow/Amber/Red/Hold` (documented as fixed semantic tokens unless a future theme overrides them);
  - identity/chrome constants that are currently literals in editor custom paint (logo text/accents, veil alpha, shadow alpha) — either tokens or documented fixed style constants.
- Do not remove `Palette` or `ModalTheme`; new aggregate can contain/reference them (composition or extended struct) so existing code/tests compile.

### 2. Single provider, aligned with LAF

- Make one theme provider (e.g. `ThemeTokens` / `Appearance` extended) the source for both:
  - `InfektLookAndFeel` (LAF standard controls + tactile drawing), and
  - custom-paint components (`Controls.cpp`, `Panels.cpp`, `Meters.cpp`, `InfektEditor.cpp`, `PatchBrowser.cpp`).
- Replace global-only lookups (`palette()`, `modalTheme()`, `activeAppearance()`) with a consistent accessor injected/passed to components or resolved from the same appearance object the LAF uses. Keep `palette()` / `modalTheme()` as compatibility shims returning slices of the same object while widgets migrate.
- `InfektEditor` should update one appearance object and let both LAF and custom painters react from it (no separate copies drifting out of sync).

### 3. Legacy adapter (preserve manual theme work)

- `legacyThemeTokens(Skin/Palette/SectionChrome/style)` produces the new aggregate by copying:
  - existing `Palette` fields verbatim;
  - `modalTheme()` values verbatim;
  - hardcoded literals moved into named token defaults in a single `ThemeDefaults` table;
  - meter constants from `ui_layout.h` via `Theme.cpp` wrappers verbatim.
- Existing manual tables remain readable and editable; no retyping/re-deriving of colours from formulas.
- New generated/tool theme ingestion is an **overlay**: start from legacy defaults, then apply generated token values when present. If a generated token is absent, fall back to legacy manual value.

### 4. Generated LAF contract

- Generated `JuceLookAndFeel.h` is produced by an external authoring tool; document it as generated output in `docs/theme/TOKEN_CONTRACT.md` (future) and do not hand-edit generated files.
- Define the token contract/schema shared by the generator and plugin adapter (all tokens above, grouped by standard controls / tactile / modal / scopes / flow / meters).
- Integration options (decide in a later gated step):
  - adapter maps generated tokens into existing `Appearance`/`ThemeTokens` and keeps hand-authored `InfektLookAndFeel`; or
  - switch standard component drawing to generated `JuceLookAndFeel` only after parity snapshots pass, keeping custom paint on the shared tokens.
- Either way, custom paint and LAF must read the same token values.

## Phased refactor plan

### Phase 0 — Baseline freeze
- Build current tree and run existing tests, especially `tests/juce_processor_test.cpp` appearance/snapshot tests.
- Capture baseline reference images/hashes for existing appearance matrix (flat/cobalt, flat/virus-red, tactile/cobalt, tactile/virus-red) and custom-paint widgets (wave scopes, filter response, routing flow, envelope inline/editor, pickers, panels, header/footer/LCD, patch browser, meters).
- Add a deterministic token dump test (appearance → token name/value) so every later step proves exact value preservation.
- No visual/code changes in this phase.

### Phase 1 — Token model + legacy adapter (no visual change)
- Add aggregate token struct/fields and `ThemeDefaults` table with values copied verbatim from existing tables/literals.
- Implement legacy adapter and compatibility shims; keep current draw code calling existing functions.
- Verify token dump values equal baseline and snapshots are byte/visual-identical.

### Phase 2 — Migrate custom paint groups to tokens
One commit per group, each verified against baseline snapshots:
1. Wave/LFO/OSC3 scopes (`LfoShapeControl`, `ComboControl::drawWaveGraph`, `WaveDisplayControl`, mini wave/symbol helpers).
2. Filter scopes + filter picker cards (`FilterSelectorControl`, `paintFilterResponseCurve`, `paintFilterCurve`).
3. Routing flow diagrams (`RoutingFlowControl`, `paintRoutingMiniDiagram`, `paintRoutingDiagram`) — replaces hardcoded `#131c26/#6c7c92` with tokens holding exactly those defaults.
4. Envelope curves + editor overlay.
5. Shared modal/picker helpers and overlays (`paintModalPanel/Card/Heading`, Wave/Distortion/Filter/Routing/Pattern pickers).
6. Panels and section bodies (`Panels.cpp`).
7. Editor chrome/header/logo/LCD/footer + patch browser + meters.
- Each group takes `const ThemeTokens&` (or appearance provider) instead of global lookups; temp shims keep old calls working until all groups migrated.

### Phase 3 — Fold existing hardcoded LAF/tactile/modal literals into token defaults
- Move tactile LAF literals (`InfektLookAndFeel.h` 436-635), tactile segmented literals (`Controls.cpp` 2199/2216/2223), `ui_layout.h` legacy palette (after confirming unused vs meter-only), and modal hardcoded values into the token/default table with exact original ARGB/alpha values.
- Remove duplicate literal usage only after token dump and full snapshot parity pass.
- Keep old helper functions/tests passing; update tests only if a test intentionally asserts a token old location (must be gated).

### Phase 4 — Generated LAF integration / external theme overlay
- Add generated-token overlay ingestion from the external tool contract (JSON/C++ token import as agreed later).
- Keep existing manual appearances and generated-tool default overlays isolated; preserve fallback rules.
- Optionally adopt tool-generated `JuceLookAndFeel.h` for standard components behind a compile/runtime gate after parity; custom-paint widgets remain on shared tokens.

## Adopted integration strategy (current plugin GUI)

Based on `docs/theme/ECOSYSTEM_FINDINGS.md`:

- **Keep the current hand-authored GUI/renderer as canonical runtime.** Do not replace it wholesale with generated LAF output or port it to another toolkit.
- **External authoring tool output is input data/reference only** — generated token data/header and generated LAF are tool output; never hand-edit generated LAF.
- **Token adapter:** map external generated tokens into the plugin's existing `Palette`, `ModalTheme` and custom-paint token layer; legacy tables remain defaults/fallbacks. Existing manual values stay exact.
- **Renderer constants stay plugin-owned:** tactile knurling/gradients/shadows/blur/cap geometry/AA-style adjustments remain hand-tuned renderer constants (art direction), separate from semantic color/dimension tokens.
- **Pilot flow:** author one new theme/colorway externally -> export tokens/LAF -> map into an additional `Appearance` entry -> snapshot compare -> tune only renderer constants -> gate acceptance. Do not disturb current default appearances.
- **Generated LAF** may be considered later for standard controls only after token parity; custom paint remains plugin-owned.

## Token contract documentation deliverable (later, with code)

Create `docs/theme/TOKEN_CONTRACT.md` containing:
- the complete token list (name, type, default per appearance, group);
- mapping table from current manual source (`Theme.cpp` table / `ModalTheme` / literal location) to token name and exact value;
- rule for fixed style constants (stroke widths, alpha ramps, shadow offsets) vs colour tokens;
- generated LAF provenance notice (tool output, do not edit generated header);
- how external generated tokens overlay defaults;
- verification commands/snapshot expectations.

## Acceptance checks for every phase

- `git diff` review: no existing manual colour value changed unless explicitly gated.
- Token dump test: default values unchanged.
- `tests/juce_processor_test.cpp` passes; appearance snapshot outputs match baseline (compare hashes/images captured before phase 0).
- Custom paint golden images for scopes/filter/routing/envelope/pickers/panels/editor/browser/meters match baseline.
- No untracked user files (`.review/`, `screenshots/tactile dialogs/`, local `build/`) added to commits.
