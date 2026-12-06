#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Fail when the compiled plugin engine keeps mutable file-scope or
# function-local state.  The engine's whole mutable state belongs to the
# instance (sy_synth / sy_rv_t / sy_work_t / sy_voice_t / sy_vblk_t).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${BUILD:-$ROOT/build}"

if [ ! -f "$BUILD/libinfekt_engine.a" ]; then
    cmake --build "$BUILD" --target infekt_engine -j"$(nproc)"
fi

# b/B: .bss, d/D: .data, c/C: common.  const tables and code are r/R/t/T.
mutable="$(nm -S --defined-only "$BUILD/libinfekt_engine.a" 2>/dev/null \
    | awk '$3 ~ /^[bBdDcC]$/ {print}')"
if [ -n "$mutable" ]; then
    echo "mutable engine data found:" >&2
    echo "$mutable" >&2
    exit 1
fi

# The known 1.26 statics must not come back even in code excluded from this
# build.  (rv_bpm is a sy_synth member; sy_xclk_ul is xclk_ul.)
bad="$(grep -RInE \
    '^[[:space:]]*static[[:space:]]+(volatile[[:space:]]+)?(float|double|int|unsigned|uint[0-9]+_t|int[0-9]+_t)[[:space:]]+(blepx_k|rv_bpm|sy_xclk_ul|sy_fx_why|sy_fx_wakes|hyb_rv_why)\b' \
    "$ROOT/src/engine" || true)"
if [ -n "$bad" ]; then
    echo "forbidden mutable engine statics:" >&2
    echo "$bad" >&2
    exit 1
fi

echo "ok (no mutable engine data; no known forbidden statics)"
