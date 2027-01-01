#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
set -euo pipefail

# Dependencies, GCC 11 and CMake 3.25 are baked into the shared
# ghcr.io/efthymik/ubuntu20.04-ci image; this script only builds and tests.

# JUCE's juceaide sub-configure does not pass CMAKE_CXX_COMPILER through.
# Keep CC/CXX set to GCC 11 for the nested build.
export CC=gcc-11
export CXX=g++-11

git config --global --add safe.directory /src
cd /src

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=gcc-11 \
    -DCMAKE_CXX_COMPILER=g++-11

cmake --build build -j"$(nproc)" -- -k 0
cmake --build build --target infekt-fm1-juce_All infekt-fm1-juce_CLAP validator \
    -j"$(nproc)"

# Strip the deliverable binaries before validation so the shipped files are tested.
deliverables=(
    build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3/Contents/x86_64-linux/InfeKt-FM1.so
    build/infekt-fm1-juce_artefacts/Release/CLAP/InfeKt-FM1.clap
    build/infekt-fm1-juce_artefacts/Release/Standalone/InfeKt-FM1
)
for f in "${deliverables[@]}"; do
    if [ ! -f "$f" ]; then
        echo "missing deliverable: $f" >&2
        exit 1
    fi
    strip --strip-unneeded "$f"
done

Xvfb :99 -screen 0 1920x1080x24 >/tmp/xvfb.log 2>&1 &
XVFB_PID=$!
trap 'kill "$XVFB_PID" 2>/dev/null || true' EXIT
export DISPLAY=:99
sleep 1

for t in state_extension patch factory_render \
         voices input multi_instance concurrent_instance host_path allocation \
         events resampler robustness; do
    echo "== infekt_${t}_test"
    ./build/infekt_${t}_test
done

echo "== infekt-juce-processor-test"
./build/infekt-juce-processor-test_artefacts/Release/infekt-juce-processor-test

echo "== validator (JUCE VST3)"
./build/bin/Release/validator build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3

echo "== static audit"
bash tests/oracle/audit_statics.sh
