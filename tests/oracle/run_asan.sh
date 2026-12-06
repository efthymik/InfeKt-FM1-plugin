#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Build the engine tools with ASan + UBSan and run the concurrent/host tests
# and every oracle corpus scenario through the instrumented engine.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${BUILD_ASAN:-$ROOT/build-asan}"
CORPUS="$ROOT/build/oracle/corpus"

cmake -S "$ROOT" -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DINFEKT_JUCE=OFF \
    -DCMAKE_C_FLAGS="-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -g" \
    -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -g" \
    -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined,float-cast-overflow"
cmake --build "$BUILD" --target infekt_oracle_cli infekt_concurrent_instance_test \
    infekt_host_path_test -j"$(nproc)"

ASAN_OPTIONS="detect_leaks=0:halt_on_error=1" "$BUILD/infekt_concurrent_instance_test"
ASAN_OPTIONS="detect_leaks=0:halt_on_error=1" "$BUILD/infekt_host_path_test"

if [ ! -d "$CORPUS/scenarios" ]; then
    echo "corpus missing: run tests/oracle/run_oracle.sh first" >&2
    exit 1
fi
n=0
for scn in "$CORPUS"/scenarios/*.scn; do
    ASAN_OPTIONS="detect_leaks=0:halt_on_error=1" \
        "$BUILD/infekt_oracle_cli" "$scn" /tmp/infekt-asan-out.f32
    n=$((n + 1))
done
echo "asan/ubsan: $n scenarios clean"
