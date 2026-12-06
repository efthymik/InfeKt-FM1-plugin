#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Build and run the concurrent-instance test under ThreadSanitizer.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${BUILD_TSAN:-$ROOT/build-tsan}"

cmake -S "$ROOT" -B "$BUILD" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DINFEKT_JUCE=OFF \
    -DCMAKE_C_FLAGS="-fsanitize=thread -g" \
    -DCMAKE_CXX_FLAGS="-fsanitize=thread -g" \
    -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread"
cmake --build "$BUILD" --target infekt_concurrent_instance_test -j"$(nproc)"
TSAN_OPTIONS="halt_on_error=1 second_deadlock_stack=1" \
    "$BUILD/infekt_concurrent_instance_test"
