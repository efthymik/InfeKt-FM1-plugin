/* SPDX-License-Identifier: AGPL-3.0-only */
/* PatchStateCodec: version 1 carries the patch extension and six engine
 * globals.  The layout is pre-stable: MAX VOICES and then RESAMPLING each
 * widened it by one byte, so a legacy three-global state decodes with MAX
 * VOICES 32 and a four-global one with resampling off, while anything shorter
 * is rejected. */
#include "patch/patch_state.h"
#include "plugin/init_patch.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

bool check(bool ok, const char* what)
{
    if (!ok)
        std::fprintf(stderr, "FAIL: %s\n", what);
    return ok;
}

} // namespace

int main()
{
    bool ok = true;

    const uint8_t shim[8] = {119, 1, 94, 43, 37, 0, 1, 57};
    uint8_t routes[12] = {};
    routes[11] = 2;

    infekt::PatchState state;
    std::memcpy(state.patch.bytes.data(), INIT_PATCH, 256);
    state.patch.bytes[7] = 113;      /* preserved part-volume/raw byte */
    state.patch.bytes[40] = 101;
    state.patch.bytes[117] = 69;     /* a real factory value above the UI room max */
    for (int i = 0; i < 8; ++i)
        state.patch.shim[static_cast<std::size_t>(i)] = shim[i];
    for (int i = 0; i < 12; ++i)
        state.patch.routes[static_cast<std::size_t>(i)] = routes[i];
    state.patch.wGlide = 9;
    state.patch.hasExtension = true;
    state.globals = {1, 0, 1, 32, 2, 1};
    state.bypass = 0;
    state.sourceBank = 0;
    state.sourceSlot = 7;

    const auto encoded = infekt::PatchStateCodec::encode(state);
    ok &= check(encoded.size() == infekt::PatchStateCodec::size(),
                "encoded state has the expected size");
    ok &= check(infekt::PatchStateCodec::size() == 294,
                "state layout is 294 bytes");

    infekt::PatchState decoded;
    ok &= check(infekt::PatchStateCodec::decode(encoded.data(), encoded.size(), decoded),
                "state round-trips");
    ok &= check(decoded.patch == state.patch, "patch bytes and extension round-trip");
    ok &= check(decoded.patch.bytes[7] == 113, "raw byte 7 is preserved exactly");
    ok &= check(decoded.patch.bytes[117] == 69, "byte 117 is not clamped by the codec");
    ok &= check(decoded.globals == state.globals, "engine globals round-trip");
    ok &= check(decoded.bypass == 0, "bypass round-trips");
    ok &= check(decoded.sourceBank == 0 && decoded.sourceSlot == 7,
                "source bank/slot round-trip");

    /* MAX VOICES 128 is reachable and not masked or clamped. */
    {
        infekt::PatchState top = state;
        top.globals[3] = 128;
        const auto topBytes = infekt::PatchStateCodec::encode(top);
        infekt::PatchState topDecoded;
        ok &= check(infekt::PatchStateCodec::decode(topBytes.data(), topBytes.size(), topDecoded)
                        && topDecoded.globals[3] == 128,
                    "MAX VOICES 128 round-trips");
    }

    /* Legacy four-global state (before RESAMPLING): MAX VOICES is kept and
     * resampling / host-BPM get their legacy defaults. */
    {
        const std::size_t globalsOffset = 4 + 4 + 256 + 8 + 12 + 1;
        infekt::PatchState sourceState;
        sourceState.globals = {1, 0, 1, 9, 3, 0};
        auto fourBytes = infekt::PatchStateCodec::encode(sourceState);
        fourBytes.erase(fourBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 4),
                        fourBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 6));
        infekt::PatchState fourDecoded;
        ok &= check(infekt::PatchStateCodec::decode(fourBytes.data(), fourBytes.size(),
                                                    fourDecoded)
                        && fourDecoded.globals[3] == 9 && fourDecoded.globals[4] == 0
                        && fourDecoded.globals[5] == 0,
                    "legacy four-global state decodes");

        auto threeBytes = infekt::PatchStateCodec::encode(sourceState);
        threeBytes.erase(threeBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 3),
                         threeBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 6));
        infekt::PatchState threeDecoded;
        ok &= check(infekt::PatchStateCodec::decode(threeBytes.data(), threeBytes.size(),
                                                    threeDecoded)
                        && threeDecoded.globals[0] == 1 && threeDecoded.globals[2] == 1
                        && threeDecoded.globals[3] == 32 && threeDecoded.globals[4] == 0
                        && threeDecoded.globals[5] == 0,
                    "legacy three-global state decodes");
        ok &= check(threeBytes.size() == infekt::PatchStateCodec::minSize(),
                    "three-global state is the minimum accepted size");

        threeBytes.pop_back();
        ok &= check(!infekt::PatchStateCodec::decode(threeBytes.data(), threeBytes.size(),
                                                     threeDecoded),
                    "too-short state is rejected");
    }

    /* Bad magic / version are rejected. */
    {
        auto bad = encoded;
        bad[0] ^= 0xFF;
        infekt::PatchState ignored;
        ok &= check(!infekt::PatchStateCodec::decode(bad.data(), bad.size(), ignored),
                    "bad magic is rejected");
        bad = encoded;
        bad[4] ^= 0x01;
        ok &= check(!infekt::PatchStateCodec::decode(bad.data(), bad.size(), ignored),
                    "bad version is rejected");
    }

    if (ok)
        std::printf("ok\n");
    return ok ? 0 : 1;
}
