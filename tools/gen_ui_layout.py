#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Generate the editor's layout tables from resources/ui/layout.json.

Writes
  src/gui/ui_layout.h   the JUCE editor's static tables (pages, nodes,
                        sections, rows, controls, the theme and metrics)
  mockup/layout.js      the same for the HTML mockup (window.UI)

Both renderers share one layout algorithm (see LayoutEngine.cpp and
mockup/app.js), so the mockup shows the plugin's geometry.  The script
validates every control against tools/params.json and fills in default
widths; the "raw" item list becomes every patch byte no page names.
"""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
LAYOUT = ROOT / "resources" / "ui" / "layout.json"
PARAMS = ROOT / "tools" / "params.json"
OUT_H = ROOT / "src" / "gui" / "ui_layout.h"
OUT_JS = ROOT / "mockup" / "layout.js"

# ---- the theme: flat, with a contrast ladder (page < panel < header strip;
# control outlines >= 3:1 against the panel, section frames 2.5:1 against the\n# panel and 3:1 against the page; text 5.6:1 (hints) to 12:1) -----------------
THEME = {
    "bg": "#0b0f14",
    "header": "#161b23", "headerLine": "#2a323d",
    "tab": "#171d25", "tabLine": "#2b3440", "tabText": "#a0abba",
    "tabOn": "#202833", "tabOnLine": "#5a6a80", "tabOnText": "#ffffff",
    "footer": "#080b0f", "footerLine": "#202832", "footerText": "#929dac", "footerValue": "#d0d7e1",
    "panel": "#171d25", "panelLine": "#2f3946", "panelHead": "#222a34",
    "title": "#eef2f7", "hint": "#9ca7b6", "sep": "#242c36",
    "label": "#cdd4de", "labelHot": "#eef2f7", "value": "#eef2f7",
    "accent": "#4aa8f0", "track": "#0b0e13",
    "knob": "#3a4552", "knobRim": "#718096", "knobRimHot": "#b2bdcc", "pointer": "#ffffff",
    "well": "#0c1117", "wellLine": "#55647a", "wellText": "#eef2f7", "arrow": "#a3b0c2",
    "led": "#29313d", "ledOff": "#46505f", "ledOn": "#4aa8f0",
    "button": "#222a35", "buttonLine": "#55647a", "buttonText": "#d6dce5", "buttonHot": "#8a99b0",
    "lcd": "#0a0e13", "lcdLine": "#3f4b5c", "lcdName": "#eef2f7", "lcdSource": "#eef2f7",
    "lcdParam": "#9ca7b6", "lcdValue": "#f0f8ff", "edited": "#ff7b72",
    "dim": "#5b6574",
    "osc": "#e0a046", "flt": "#a98bf0", "env": "#ea6a6a", "lfo": "#e07ac4",
    "mtx": "#3fc2b0", "fx": "#45b0e5", "arp": "#ee8a4a", "sys": "#a3afc0",
    # Fixed semantic output-meter colours (never the accent/colorway).
    "meterTrack": "#0c1015", "meterBorder": "#3c4652",
    "meterGreen": "#3ddc84", "meterYellow": "#f2d64b",
    "meterAmber": "#ff9f2e", "meterRed": "#ff4136",
    "meterHold": "#e8eef6",
}

# ---- metrics (px at 100 %) and font sizes (point heights = CSS px) -------
METRICS = {
    "canvasW": 1120, "canvasH": 620, "headerH": 58, "navH": 34, "footerH": 0,
    "padX": 8, "padY": 7, "gap": 6,
    "secHead": 21, "bodyX": 6, "bodyTop": 2, "bodyBottom": 4,
    "cellH": 64, "smallH": 50, "knob": 40, "smallKnob": 28,
    "comboH": 22, "ledW": 40, "ledH": 20,
    "tabW": 170, "tabGap": 0,
    "fLabel": 11.0, "fSmallLabel": 9.5, "fValue": 11.5, "fCombo": 11.5,
    "fTitle": 11.5, "fHint": 9.5, "fTab": 12.0, "fButton": 11.5,
    "fLcdName": 19.0, "fLcdSource": 13.0, "fLcdParam": 11.0,
    "fLogo": 20.0, "fLogoSub": 8.5, "fFooter": 10.0, "fInfo": 11.5, "fChain": 10.5,
    "fMatrixSlot": 12.0, "fMatrixHead": 9.5,
}

DEFAULT_W = {"knob": 62, "knobv": 96, "combo": 62, "toggle": 62}
SMALL_W = 50
TYPES = ("knob", "knobv", "combo", "toggle")
KINDS = ("rows", "grid", "matrix", "chain", "patch", "state", "defaults")
SPECIAL_IDS = {"s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "wglide", "maxVoices",
               "resampler", "reverbFull", "oscClean", "filterSmooth", "limiter", "hostBpm", "bypass"}

# The matrix: slot, source byte, destination byte, amount byte (2B and 3B/3C
# share their slot's source).
MATRIX = [("1", 192, 193, 194), ("2A", 195, 196, 197), ("2B", 195, 198, 199),
          ("3A", 200, 201, 202), ("3B", 200, 203, 204), ("3C", 200, 205, 206),
          ("4", 231, 232, 233), ("5", 234, 235, 236), ("6", 237, 238, 239)]

# The signal flow panel: lines of (label, width, activity id).
CHAIN = [
    [("INPUT", 54, "input"), ("DIST", 46, "dist"), ("CHORUS", 62, "chorus")],
    [("DLY / REV", 72, "delay"), ("SHIMMER", 68, "shimmer")],
    [("PHASER", 62, "phaser"), ("EQ", 36, "eq"), ("OUTPUT", 62, "output")],
]


def fail(msg):
    sys.exit("gen_ui_layout: " + msg)


def patch_byte(cid):
    if len(cid) == 4 and cid[0] == "p" and cid[1:].isdigit():
        b = int(cid[1:])
        if 0 <= b < 256:
            return b
    return None


def main():
    data = json.loads(LAYOUT.read_text())
    params = json.loads(PARAMS.read_text())
    named = set()
    for row in params["rows"]:
        if row.get("f") == "shim":
            continue
        for p in row["p"]:
            named.add(p["b"])
    named |= {18, 23}   # the pulse widths (WPW pairs)

    placed = set(range(240, 250)) | {0}
    for slot in MATRIX:
        placed |= set(slot[1:])

    def walk_controls(node, fn):
        if "section" in node:
            sec = node["section"]
            for row in sec.get("rows", []):
                for c in row:
                    fn(c)
            if isinstance(sec.get("items"), list):
                for c in sec["items"]:
                    fn(c)
        for child in node.get("items", []):
            walk_controls(child, fn)

    def check(c):
        cid = c.get("id")
        t = c.get("t", "knob")
        t2 = c.get("t2", t)
        if t not in TYPES:
            fail(f"{cid}: unknown type {t}")
        if t2 not in TYPES:
            fail(f"{cid}: unknown reverb type {t2}")
        b = patch_byte(cid)
        if b is None and cid not in SPECIAL_IDS:
            fail(f"unknown control id {cid}")
        if b is not None:
            if b not in named:
                fail(f"{cid}: byte {b} has no name in params.json")
            placed.add(b)

    for page in data["pages"]:
        walk_controls(page["root"], check)

    raw = [b for b in range(256) if b not in placed]

    # ---- normalise the tree: defaults filled in -------------------------
    def norm_control(c, small):
        t = c.get("t", "knob")
        t2 = c.get("t2", t)
        out = {
            "id": c["id"], "l": c["l"], "t": t, "t2": t2,
            "n": c.get("n", c["l"]), "alt": c.get("alt", ""),
            "w": c.get("w", SMALL_W if small else DEFAULT_W[t]),
            "span": c.get("span", 1), "ctx": c.get("ctx", ""),
        }
        return out

    def norm_node(node):
        out = {"px": node.get("px", 0), "w": node.get("w", 0 if "px" in node else 1)}
        if "section" in node:
            s = node["section"]
            if s.get("kind") not in KINDS:
                fail(f"section {s.get('title')}: unknown kind {s.get('kind')}")
            small = bool(s.get("small", False))
            sec = {
                "title": s["title"], "color": s["color"], "hint": s.get("hint", ""),
                "kind": s["kind"], "sep": bool(s.get("sep", False)), "small": small,
                "cols": s.get("cols", 0), "rows": [], "items": [],
            }
            if s["color"] not in THEME:
                fail(f"section {s['title']}: unknown colour {s['color']}")
            for row in s.get("rows", []):
                sec["rows"].append([norm_control(c, small) for c in row])
            items = s.get("items", [])
            if items == "raw":
                items = [{"id": f"p{b:03d}", "l": f"P{b:03d}", "n": f"PATCH BYTE {b}"} for b in raw]
            sec["items"] = [norm_control(c, small) for c in items]
            out["section"] = sec
        else:
            if node.get("dir") not in ("h", "v"):
                fail("a container needs dir h or v")
            out["dir"] = node["dir"]
            out["items"] = [norm_node(c) for c in node["items"]]
        return out

    pages = [{"name": p["name"], "root": norm_node(p["root"])} for p in data["pages"]]

    # ---- the JavaScript side -------------------------------------------
    js = {
        "theme": THEME, "metrics": METRICS, "pages": pages,
        "matrix": MATRIX, "chain": CHAIN, "raw": raw,
    }
    OUT_JS.write_text("/* SPDX-License-Identifier: AGPL-3.0-only */\n"
                      "/* generated by tools/gen_ui_layout.py from resources/ui/layout.json */\n"
                      "window.UI = " + json.dumps(js, indent=1) + ";\n")

    # ---- the C++ side: flat tables --------------------------------------
    controls, rows, sections, nodes = [], [], [], []

    def add_controls(lst):
        first = len(controls)
        controls.extend(lst)
        return first, len(lst)

    def emit_section(sec):
        first_row = len(rows)
        row_entries = []
        for row in sec["rows"]:
            row_entries.append(add_controls(row))
        rows.extend(row_entries)
        first_item, item_count = add_controls(sec["items"])
        sections.append({**sec, "firstRow": first_row, "rowCount": len(row_entries),
                         "firstItem": first_item, "itemCount": item_count})
        return len(sections) - 1

    # nodes: each container's children are contiguous
    def emit_node(node, index):
        if "section" in node:
            nodes[index] = {"dir": 0, "px": node["px"], "w": node["w"], "first": -1, "count": 0,
                            "section": emit_section(node["section"])}
            return
        first = len(nodes)
        nodes.extend([None] * len(node["items"]))
        nodes[index] = {"dir": 1 if node["dir"] == "h" else 2, "px": node["px"], "w": node["w"],
                        "first": first, "count": len(node["items"]), "section": -1}
        for i, child in enumerate(node["items"]):
            emit_node(child, first + i)

    page_roots = []
    for page in pages:
        root = len(nodes)
        nodes.append(None)
        emit_node(page["root"], root)
        page_roots.append(root)

    def cstr(s):
        if any(ord(ch) > 126 for ch in s):
            fail(f"non-ASCII text in {s!r}: JUCE takes these strings as ASCII")
        return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'

    def colour(h):
        return "0xff" + h[1:].lower() + "u"

    TYPE_ENUM = {"knob": "Ctl::knob", "knobv": "Ctl::knobv", "combo": "Ctl::combo", "toggle": "Ctl::toggle"}
    CTX_ENUM = {"": "Ctx::none", "reverb": "Ctx::reverb", "delay": "Ctx::delay"}

    L = []
    L.append("/* SPDX-License-Identifier: AGPL-3.0-only */")
    L.append("/* Generated by tools/gen_ui_layout.py from resources/ui/layout.json. Do not edit. */")
    L.append("#pragma once")
    L.append("")
    L.append("#include <cstdint>")
    L.append("")
    L.append("namespace infekt::gui::ui {")
    L.append("")
    L.append("enum class Ctl : uint8_t { knob, knobv, combo, toggle };")
    L.append("enum class Ctx : uint8_t { none, reverb, delay };")
    L.append("enum class Kind : uint8_t { rows, grid, matrix, chain, patch, state, defaults };")
    L.append("")
    L.append("struct Control {")
    L.append("    const char* id;      /* the parameter id (p017: patch byte 17) */")
    L.append("    const char* label;")
    L.append("    const char* name;    /* the display's name */")
    L.append("    const char* alt;     /* the label in a reverb mode (\"\" none) */")
    L.append("    Ctl type;")
    L.append("    Ctl type2;           /* the type in a reverb mode (the same, unless dual) */")
    L.append("    int width;")
    L.append("    int span;            /* grid columns */")
    L.append("    Ctx ctx;")
    L.append("};")
    L.append("struct Row { int first, count; };")
    L.append("struct Section {")
    L.append("    const char* title;")
    L.append("    const char* colour;  /* a theme key */")
    L.append("    uint32_t argb;")
    L.append("    const char* hint;")
    L.append("    Kind kind;")
    L.append("    bool separators, small;")
    L.append("    int cols;")
    L.append("    int firstRow, rowCount;     /* rows: kRows */")
    L.append("    int firstItem, itemCount;   /* grid: kControls */")
    L.append("};")
    L.append("struct Node {")
    L.append("    int dir;             /* 0 a section, 1 left to right, 2 top to bottom */")
    L.append("    double px, weight;   /* a fixed size, else a share of what is left */")
    L.append("    int first, count;    /* the children: kNodes[first .. first + count) */")
    L.append("    int section;")
    L.append("};")
    L.append("struct Page { const char* name; int root; };")
    L.append("struct MatrixSlot { const char* slot; int source, dest, amount; bool sharedSource; };")
    L.append("struct ChainNode { const char* label; int width; int line; const char* activity; };")
    L.append("")
    L.append("inline constexpr Control kControls[] = {")
    for c in controls:
        L.append(f"    {{{cstr(c['id'])}, {cstr(c['l'])}, {cstr(c['n'])}, {cstr(c['alt'])}, "
                 f"{TYPE_ENUM[c['t']]}, {TYPE_ENUM[c['t2']]}, {c['w']}, {c['span']}, {CTX_ENUM[c['ctx']]}}},")
    L.append("};")
    L.append("")
    L.append("inline constexpr Row kRows[] = {")
    for first, count in rows:
        L.append(f"    {{{first}, {count}}},")
    L.append("};")
    L.append("")
    L.append("inline constexpr Section kSections[] = {")
    for s in sections:
        L.append(f"    {{{cstr(s['title'])}, {cstr(s['color'])}, {colour(THEME[s['color']])}, {cstr(s['hint'])}, "
                 f"Kind::{s['kind']}, {str(s['sep']).lower()}, {str(s['small']).lower()}, {s['cols']}, "
                 f"{s['firstRow']}, {s['rowCount']}, {s['firstItem']}, {s['itemCount']}}},")
    L.append("};")
    L.append("")
    L.append("inline constexpr Node kNodes[] = {")
    for n in nodes:
        L.append(f"    {{{n['dir']}, {float(n['px'])}, {float(n['w'])}, {n['first']}, {n['count']}, {n['section']}}},")
    L.append("};")
    L.append("")
    L.append("inline constexpr Page kPages[] = {")
    for page, root in zip(pages, page_roots):
        L.append(f"    {{{cstr(page['name'])}, {root}}},")
    L.append("};")
    L.append(f"inline constexpr int kPageCount = {len(pages)};")
    L.append("")
    L.append("inline constexpr MatrixSlot kMatrix[] = {")
    for i, (slot, src, dst, amt) in enumerate(MATRIX):
        shared = i > 0 and MATRIX[i - 1][1] == src
        L.append(f"    {{{cstr(slot)}, {src}, {dst}, {amt}, {str(shared).lower()}}},")
    L.append("};")
    L.append("")
    L.append("inline constexpr ChainNode kChain[] = {")
    for li, line in enumerate(CHAIN):
        for label, width, act in line:
            L.append(f"    {{{cstr(label)}, {width}, {li}, {cstr(act)}}},")
    L.append("};")
    L.append(f"inline constexpr int kChainLines = {len(CHAIN)};")
    L.append("")
    L.append("namespace theme {")
    for k, v in THEME.items():
        L.append(f"inline constexpr uint32_t {k} = {colour(v)};")
    L.append("} // namespace theme")
    L.append("")
    L.append("namespace metrics {")
    for k, v in METRICS.items():
        if isinstance(v, float):
            L.append(f"inline constexpr float {k} = {v}f;")
        else:
            L.append(f"inline constexpr int {k} = {v};")
    L.append("} // namespace metrics")
    L.append("")
    L.append("} // namespace infekt::gui::ui")
    L.append("")
    OUT_H.write_text("\n".join(L))
    print(f"wrote {OUT_H.relative_to(ROOT)} ({len(pages)} pages, {len(sections)} sections, "
          f"{len(controls)} controls, {len(raw)} raw bytes) and {OUT_JS.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
