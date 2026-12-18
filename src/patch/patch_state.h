/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pre-stable version-1 state: the patch, its extension, the engine globals and
 * a display-only source hint.  The layout may change while the plugin is
 * pre-stable; the version stays 1.  New engine globals are appended, and a
 * state that stops early (an older layout) gets the missing globals' legacy
 * defaults. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "patch/patch.h"

namespace infekt {

inline constexpr uint32_t kPatchStateMagic = 0x49464D31u; // IFM1
inline constexpr uint32_t kPatchStateVersion = 1u;

/* reverb full, osc clean, filter smooth, max voices, resampling (ResamplerMode),
 * host BPM sync, output limiter */
inline constexpr std::size_t kPatchStateGlobals = 7;
/* the oldest layout still read: the first three globals */
inline constexpr std::size_t kPatchStateMinGlobals = 3;
/* a global an older state does not carry takes this value (a state saved
 * before resampling ran the engine at the host rate: it still does; the
 * limiter default is off) */
inline constexpr uint8_t kPatchStateLegacyGlobals[kPatchStateGlobals] = {0, 0, 0, 32, 0, 0, 0};

struct PatchState {
    Patch patch;
    std::array<uint8_t, kPatchStateGlobals> globals{};
    uint8_t bypass = 0;
    int8_t sourceBank = -1;
    int8_t sourceSlot = -1;
};

class PatchStateCodec {
public:
    static constexpr std::size_t size()
    {
        /* magic + version + patch + shim + routes + wGlide + globals + bypass
         * + source bank + source slot */
        return 4 + 4 + kPatchBytes + kShimValues + kShimRoutes + 1
             + sizeof(PatchState::globals) + 1 + 1 + 1;
    }

    /* the shortest state decode() accepts */
    static constexpr std::size_t minSize()
    {
        return size() - (kPatchStateGlobals - kPatchStateMinGlobals);
    }

    static std::vector<uint8_t> encode(const PatchState& state);
    static bool decode(const uint8_t* data, std::size_t size, PatchState& state);
};

} // namespace infekt
