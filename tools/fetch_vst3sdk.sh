#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Fetch the pinned VST3 SDK. The SDK is not vendored into this repository.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
DST="$HERE/third_party/vst3sdk"
PIN=3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96
if [ ! -d "$DST/.git" ]; then
    mkdir -p "$HERE/third_party"
    git clone --recurse-submodules https://github.com/steinbergmedia/vst3sdk.git "$DST"
fi
git -C "$DST" fetch --tags --force
git -C "$DST" checkout "$PIN"
git -C "$DST" submodule update --init --recursive
echo "VST3 SDK ready at $DST ($PIN)"
