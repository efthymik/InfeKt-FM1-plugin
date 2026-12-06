#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Build and run the 1.26 oracle corpus.
#
#   tests/oracle/run_oracle.sh [--no-build] [--case PATTERN]
#
# The plugin engine and the upstream engine are rendered from the same
# scenario files and compared sample for sample.  The upstream sources are
# read from the firmware repository and are never modified.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${BUILD:-$ROOT/build}"
FW="${INFEKT_FW:-/mnt/hdd_ext4/Development/builds/InfeKt-FM1}"
ENGINE="$FW/firmware/cleaner/engine"
CC="${CC:-cc}"
PLUGIN_CLI="${PLUGIN_CLI:-$BUILD/infekt_oracle_cli}"
NO_BUILD=0
PATTERN=""

while [ $# -gt 0 ]; do
    case "$1" in
        --no-build) NO_BUILD=1 ;;
        --case) shift; PATTERN="${1:-}" ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
    shift
done

if [ ! -d "$ENGINE" ]; then
    echo "upstream engine not found: $ENGINE" >&2
    exit 1
fi

ORACLE="$BUILD/oracle"
CORPUS="$ORACLE/corpus"
RESULTS="$ORACLE/results"
mkdir -p "$ORACLE" "$CORPUS" "$RESULTS"

if [ "$NO_BUILD" -eq 0 ]; then
    cmake --build "$BUILD" --target infekt_oracle_cli infekt_oracle_cli_osc0 infekt_oracle_corpus -j"$(nproc)"
    "$CC" -O2 -std=c99 -Wall -Wextra -Wno-unused-parameter \
        -ffp-contract=off -fno-fast-math -fno-math-errno \
        -DSY_OSC_CLEAN=0 -DSY_MAX_VOICES=128 -DSY_DELAY_FRAMES=32768 \
        -DSY_UNI_CAP -DHYB_RV_BITS=32 -DINFEKT_UPSTREAM \
        -DINFEKT_ENGINE_HAS_XCLK_PW=1 -DINFEKT_ENGINE_HAS_XCLK_UL=1 \
        -I"$ENGINE" \
        -o "$ORACLE/engine_upstream" \
        "$ROOT/tests/oracle/engine_cli.c" \
        "$ENGINE/synth.c" "$ENGINE/sy_voice.c" "$ENGINE/sy_tables.c" \
        "$ENGINE/sy_fx.c" "$ENGINE/sy_waves.c" "$ENGINE/sy_dist_tab.c" \
        "$ENGINE/sy_arp_tab.c" "$ENGINE/sy_hyb_lfow.c" "$ENGINE/sy_cln_rv.c" \
        -lm
    "$BUILD/infekt_oracle_corpus" "$CORPUS"
fi

total=0
pass=0
fail=0
failed_cases=()
HASHES="$RESULTS/hashes.tsv"
printf 'case\tplugin_sha256\tupstream_sha256\tidentical\n' > "$HASHES"

while IFS=$'\t' read -r case patch scenario blocks; do
    [ "$case" = "case" ] && continue
    if [ -n "$PATTERN" ] && [[ "$case" != *"$PATTERN"* ]]; then
        continue
    fi
    total=$((total + 1))
    "$PLUGIN_CLI" "$scenario" "$RESULTS/$case.plugin.f32"
    "$ORACLE/engine_upstream" "$scenario" "$RESULTS/$case.upstream.f32"
    ph=$(sha256sum "$RESULTS/$case.plugin.f32" | cut -d' ' -f1)
    uh=$(sha256sum "$RESULTS/$case.upstream.f32" | cut -d' ' -f1)
    if [ "$ph" = "$uh" ]; then
        pass=$((pass + 1))
        printf '%s\t%s\t%s\t%s\n' "$case" "$ph" "$uh" "yes" >> "$HASHES"
    else
        fail=$((fail + 1))
        failed_cases+=("$case")
        printf '%s\t%s\t%s\t%s\n' "$case" "$ph" "$uh" "no" >> "$HASHES"
    fi
done < "$CORPUS/manifest.tsv"

echo "oracle: $pass/$total identical, $fail differing"
echo "hashes: $HASHES"
if [ "$fail" -ne 0 ]; then
    printf 'first differing cases:\n'
    printf '  %s\n' "${failed_cases[@]:0:20}"
    exit 1
fi
