#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Write mockup/data.js from tools/params.json (enums, init patch, per-byte kind)."""
import json
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
data = json.loads((ROOT / "tools" / "params.json").read_text())

meta = {}
for row in data["rows"]:
    if row.get("f") == "shim":
        continue
    for p in row["p"]:
        b = p.get("b", -1)
        if 0 <= b < 256 and b not in meta:
            meta[b] = {"k": p.get("k", "NUM"), "e": p.get("e"), "l": p.get("l", "").strip(),
                       "m": int(p.get("m", 0) or 0)}

def bank_names(path):
    raw = path.read_bytes()
    names = []
    i = 0
    while True:
        i = raw.find(b"\xF0\x00\x20\x33\x01", i)
        if i < 0:
            break
        frame = raw[i:i + 267]
        if len(frame) == 267 and frame[6] == 0x10:
            name = bytes(c if 32 <= c < 127 else 32 for c in frame[9 + 240:9 + 250])
            names.append(name.decode().rstrip())
        i += 1
    return names


factory = ROOT / "resources" / "factory"
out = {"enums": data["enums"], "init": data["init"], "meta": meta,
       "factory": [bank_names(factory / "factory_InfeKt_A_001-128.syx"),
                   bank_names(factory / "factory_InfeKt_B_001-128.syx")]}
(pathlib.Path(__file__).parent / "data.js").write_text(
    "/* SPDX-License-Identifier: AGPL-3.0-only */\nwindow.FM1 = " + json.dumps(out, separators=(",", ":")) + ";\n")
print("wrote data.js")
