/* SPDX-License-Identifier: AGPL-3.0-only */
/* State version 1 carries the patch extension and six engine globals.  The
 * layout is pre-stable: MAX VOICES and then RESAMPLING each widened it by one
 * byte, so a legacy three-global state decodes with MAX VOICES 32 and a
 * four-global one with resampling off, while anything shorter is rejected. */
#include "plugin.h"
#include "init_patch.h"
#include "patch/patch_state.h"
#include "public.sdk/source/vst/utility/memoryibstream.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr uint32_t kMagic = 0x49464D31u; // IFM1
constexpr uint32_t kVersion = 1u;

void writeBytes(ResizableMemoryIBStream& stream, const void* data, int32 size)
{
    int32 written = 0;
    stream.write(const_cast<void*>(data), size, &written);
}

template <typename T>
void writeValue(ResizableMemoryIBStream& stream, const T& value)
{
    writeBytes(stream, &value, static_cast<int32>(sizeof value));
}

bool checkBytes(const std::vector<uint8_t>& got, std::size_t offset,
                const void* expected, std::size_t size)
{
    if (offset + size > got.size())
        return false;
    return std::memcmp(got.data() + offset, expected, size) == 0;
}

} // namespace

int main()
{
    InfektProcessor processor;
    if (processor.initialize(nullptr) != kResultOk) {
        std::fprintf(stderr, "initialize failed\n");
        return 1;
    }

    const uint8_t shim[8] = {119, 1, 94, 43, 37, 0, 1, 57};
    uint8_t routes[12] = {};
    routes[11] = 2;
    const uint8_t wGlide = 9;
    const uint8_t globals[6] = {1, 0, 1, 32, 2, 1};
    const uint8_t bypass = 0;
    const int8_t sourceBank = 0;
    const int8_t sourceSlot = 0;

    uint8_t patch[256];
    std::memcpy(patch, INIT_PATCH, sizeof patch);
    patch[40] = 101;
    /* A real factory value above the semantic room maximum. */
    patch[117] = 69;

    ResizableMemoryIBStream input;
    writeValue(input, kMagic);
    writeValue(input, kVersion);
    writeBytes(input, patch, sizeof patch);
    writeBytes(input, shim, sizeof shim);
    writeBytes(input, routes, sizeof routes);
    writeValue(input, wGlide);
    writeBytes(input, globals, sizeof globals);
    writeValue(input, bypass);
    writeValue(input, sourceBank);
    writeValue(input, sourceSlot);
    input.rewind();

    const tresult loaded = processor.setState(&input);
    if (loaded != kResultOk) {
        std::fprintf(stderr, "setState failed: %d\n", static_cast<int>(loaded));
        return 1;
    }

    /* the decoded MAX VOICES global reaches the parameter (1..128 in 127 steps) */
    if (std::fabs(processor.getParamNormalized(403) - 31.0 / 127.0) > 1.0e-9) {
        std::fprintf(stderr, "MAX VOICES global did not decode\n");
        return 1;
    }
    /* and a changed value is encoded back into the 4th global */
    processor.setParamNormalized(403, 6.0 / 127.0);
    /* the 5th global (resampling 2: medium) reaches its parameter */
    if (std::fabs(processor.getParamNormalized(404) - 2.0 / 3.0) > 1.0e-9) {
        std::fprintf(stderr, "RESAMPLING global did not decode\n");
        return 1;
    }
    if (processor.getParamNormalized(405) < 0.5) {
        std::fprintf(stderr, "HOST BPM global did not decode\n");
        return 1;
    }

    ResizableMemoryIBStream output;
    if (processor.getState(&output) != kResultOk) {
        std::fprintf(stderr, "getState failed\n");
        return 1;
    }

    const uint8_t globalsOut[6] = {1, 0, 1, 7, 2, 1};

    const auto bytes = output.take();
    const std::size_t patchOffset = 8;
    const std::size_t shimOffset = patchOffset + 256;
    const std::size_t routesOffset = shimOffset + 8;
    const std::size_t wGlideOffset = routesOffset + 12;
    const std::size_t globalsOffset = wGlideOffset + 1;
    const std::size_t bypassOffset = globalsOffset + 6;
    const std::size_t sourceBankOffset = bypassOffset + 1;
    const std::size_t sourceSlotOffset = sourceBankOffset + 1;

    if (!checkBytes(bytes, patchOffset, patch, sizeof patch)
        || !checkBytes(bytes, shimOffset, shim, sizeof shim)
        || !checkBytes(bytes, routesOffset, routes, sizeof routes)
        || !checkBytes(bytes, wGlideOffset, &wGlide, sizeof wGlide)
        || !checkBytes(bytes, globalsOffset, globalsOut, sizeof globalsOut)
        || !checkBytes(bytes, bypassOffset, &bypass, sizeof bypass)
        || !checkBytes(bytes, sourceBankOffset, &sourceBank, sizeof sourceBank)
        || !checkBytes(bytes, sourceSlotOffset, &sourceSlot, sizeof sourceSlot)) {
        std::fprintf(stderr, "state extension did not round-trip\n");
        return 1;
    }

    const double expectedRoom = 69.0 / 127.0;
    if (std::fabs(processor.getParamNormalized(117) - expectedRoom) > 1.0e-9) {
        std::fprintf(stderr, "byte 117 was clamped in the host parameter\n");
        return 1;
    }

    /* The old pre-stable layout (no routes/W GLIDE/source/MAX VOICES) must be
     * rejected by the raw plugin's fixed-size short read, even though the
     * version is still 1. */
    ResizableMemoryIBStream oldInput;
    writeValue(oldInput, kMagic);
    writeValue(oldInput, kVersion);
    writeBytes(oldInput, patch, sizeof patch);
    writeBytes(oldInput, shim, sizeof shim);
    writeBytes(oldInput, globals, sizeof globals);
    writeValue(oldInput, bypass);
    oldInput.rewind();
    if (processor.setState(&oldInput) == kResultOk) {
        std::fprintf(stderr, "short old state was accepted\n");
        return 1;
    }

    /* MAX VOICES 128 is reachable: the top step is 128, not 127 */
    processor.setParamNormalized(403, 1.0);
    {
        ResizableMemoryIBStream top;
        if (processor.getState(&top) != kResultOk) {
            std::fprintf(stderr, "getState failed\n");
            return 1;
        }
        const auto topBytes = top.take();
        if (topBytes.size() <= globalsOffset + 3 || topBytes[globalsOffset + 3] != 128) {
            std::fprintf(stderr, "MAX VOICES 128 did not encode\n");
            return 1;
        }
    }

    /* The raw plugin reads a state saved before MAX VOICES (three globals) too:
     * the stream is shorter, MAX VOICES comes back as 32, resampling off. */
    {
        infekt::PatchState sourceState;
        sourceState.patch.bytes[40] = 77;
        sourceState.globals = {1, 0, 1, 9, 3, 0};
        auto legacyBytes = infekt::PatchStateCodec::encode(sourceState);
        legacyBytes.erase(legacyBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 3),
                          legacyBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 6));
        ResizableMemoryIBStream legacyInput;
        writeBytes(legacyInput, legacyBytes.data(), static_cast<int32>(legacyBytes.size()));
        legacyInput.rewind();
        if (processor.setState(&legacyInput) != kResultOk) {
            std::fprintf(stderr, "the raw plugin rejected a legacy three-global state\n");
            return 1;
        }
        if (std::fabs(processor.getParamNormalized(403) - 31.0 / 127.0) > 1.0e-9
            || std::fabs(processor.getParamNormalized(40) - 77.0 / 127.0) > 1.0e-9
            || processor.getParamNormalized(404) != 0.0) {
            std::fprintf(stderr, "the legacy state did not load\n");
            return 1;
        }
    }

    /* The codec: a state saved before RESAMPLING (four globals) keeps MAX
     * VOICES and runs at the host rate; one saved before MAX VOICES (three)
     * gets 32 as well; anything shorter fails. */
    {
        infekt::PatchState sourceState;
        sourceState.globals = {1, 0, 1, 9, 3, 0};
        auto fourBytes = infekt::PatchStateCodec::encode(sourceState);
        fourBytes.erase(fourBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 4),
                        fourBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 6));
        infekt::PatchState fourDecoded;
        if (!infekt::PatchStateCodec::decode(fourBytes.data(), fourBytes.size(), fourDecoded)
            || fourDecoded.globals[3] != 9 || fourDecoded.globals[4] != 0
            || fourDecoded.globals[5] != 0) {
            std::fprintf(stderr, "legacy four-global state did not decode\n");
            return 1;
        }

        auto legacyBytes = infekt::PatchStateCodec::encode(sourceState);
        legacyBytes.erase(legacyBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 3),
                          legacyBytes.begin() + static_cast<std::ptrdiff_t>(globalsOffset + 6));
        infekt::PatchState legacyDecoded;
        if (!infekt::PatchStateCodec::decode(legacyBytes.data(), legacyBytes.size(),
                                             legacyDecoded)
            || legacyDecoded.globals[0] != 1 || legacyDecoded.globals[2] != 1
            || legacyDecoded.globals[3] != 32 || legacyDecoded.globals[4] != 0
            || legacyDecoded.globals[5] != 0) {
            std::fprintf(stderr, "legacy three-global state did not decode\n");
            return 1;
        }
        legacyBytes.pop_back();
        if (infekt::PatchStateCodec::decode(legacyBytes.data(), legacyBytes.size(),
                                            legacyDecoded)) {
            std::fprintf(stderr, "a too-short state was accepted\n");
            return 1;
        }
    }

    std::printf("ok\n");
    return 0;
}
