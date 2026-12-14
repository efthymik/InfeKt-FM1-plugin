#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive

apt-get update
apt-get install -y \
    ca-certificates wget git software-properties-common gnupg \
    build-essential ninja-build pkg-config

add-apt-repository -y universe
add-apt-repository -y ppa:ubuntu-toolchain-r/test

apt-get update
apt-get install -y \
    libasound2-dev libjack-jackd2-dev ladspa-sdk libcurl4-openssl-dev \
    libfreetype6-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev \
    libxrandr-dev libxrender-dev \
    libgtk-3-dev libwebkit2gtk-4.0-dev \
    libglu1-mesa-dev mesa-common-dev \
    xvfb xauth fonts-dejavu-core \
    gcc-11 g++-11

cd /tmp
wget -q https://github.com/Kitware/CMake/releases/download/v3.25.0/cmake-3.25.0-linux-x86_64.tar.gz
tar zxf cmake-3.25.0-linux-x86_64.tar.gz
export PATH="/tmp/cmake-3.25.0-linux-x86_64/bin:$PATH"

cmake --version
gcc-11 --version | head -1
g++-11 --version | head -1

# JUCE's juceaide sub-configure does not pass CMAKE_CXX_COMPILER through.
# Export CC/CXX so the nested build also uses GCC 11 instead of /usr/bin/c++ (GCC 9).
export CC=gcc-11
export CXX=g++-11

git config --global --add safe.directory /src
cd /src

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER=gcc-11 \
    -DCMAKE_CXX_COMPILER=g++-11

cmake --build build -j"$(nproc)" -- -k 0
cmake --build build --target infekt-fm1 infekt-fm1-juce_All infekt-fm1-juce_CLAP validator \
    -j"$(nproc)"

# Strip the deliverable binaries before validation so the shipped files are tested.
deliverables=(
    build/VST3/Release/InfeKt-FM1.vst3/Contents/x86_64-linux/InfeKt-FM1.so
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

for t in render state state_extension ab_plugin midi patch factory_render \
         factory_plugin voices input multi_instance concurrent_instance host_path allocation \
         events resampler robustness; do
    echo "== infekt_${t}_test"
    ./build/infekt_${t}_test
done

echo "== infekt-juce-processor-test"
./build/infekt-juce-processor-test_artefacts/Release/infekt-juce-processor-test

echo "== validator (raw VST3)"
./build/bin/Release/validator build/VST3/Release/InfeKt-FM1.vst3

echo "== validator (JUCE VST3)"
./build/bin/Release/validator build/infekt-fm1-juce_artefacts/Release/VST3/InfeKt-FM1.vst3

echo "== static audit"
bash tests/oracle/audit_statics.sh
