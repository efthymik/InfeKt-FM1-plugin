#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Extract the two factory banks from app.html's factdata block.

The web page embeds the installer's factory .syx files as base64.  This tool
writes them to resources/factory/ and verifies their SHA-256 values.  It is a
one-shot provenance/update tool; the build uses the committed .syx files.

Usage:
    python3 tools/extract_factory_banks.py          # write the files
    python3 tools/extract_factory_banks.py --check  # verify the files already there
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
APP_HTML = ROOT.parent / "app.html"
OUT_DIR = ROOT / "resources" / "factory"

EXPECTED = {
    "factory_InfeKt_A_001-128.syx":
        "453a4b2e43f2fb721224c39ce520752d9d6680f6a2578a538fb5307842468bf4",
    "factory_InfeKt_B_001-128.syx":
        "7284cbed723834fce1448fd5c5a9405f7fc5d01d2b18ba659c8046cbd8769045",
}


def factdata() -> dict:
    if not APP_HTML.exists():
        raise SystemExit(f"{APP_HTML}: app.html not found")
    text = APP_HTML.read_text(encoding="utf-8")
    match = re.search(
        r'<script id="factdata" type="application/json">(.*?)</script>',
        text,
        re.S,
    )
    if not match:
        raise SystemExit(f"{APP_HTML}: no factdata block")
    data = json.loads(match.group(1))
    if not data or not data.get("banks"):
        raise SystemExit(f"{APP_HTML}: factdata has no factory banks")
    return data


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true",
                        help="verify the committed files instead of writing them")
    args = parser.parse_args()

    data = factdata()
    banks = data["banks"]
    if len(banks) < 2:
        raise SystemExit("factdata has fewer than two banks")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    failed = False
    for bank in banks[:2]:
        name = pathlib.Path(bank["file"]).name
        raw = base64.b64decode(bank["syx"])
        digest = hashlib.sha256(raw).hexdigest()
        expected = EXPECTED.get(name)
        if expected is None:
            raise SystemExit(f"{name}: unexpected factory bank name")
        if digest != expected:
            raise SystemExit(f"{name}: SHA-256 {digest}, expected {expected}")

        target = OUT_DIR / name
        if args.check:
            if not target.exists():
                print(f"missing: {target}")
                failed = True
            elif target.read_bytes() != raw:
                print(f"differs: {target}")
                failed = True
            else:
                print(f"ok: {target} ({len(raw)} bytes)")
        else:
            target.write_bytes(raw)
            print(f"wrote {target} ({len(raw)} bytes, {digest})")

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
