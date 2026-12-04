/* SPDX-License-Identifier: AGPL-3.0-only */
#include "patch/patch_state.h"

#include <cstring>

namespace infekt {

namespace {

void put32(std::vector<uint8_t>& out, std::size_t& at, uint32_t value)
{
    out[at++] = static_cast<uint8_t>(value & 0xFF);
    out[at++] = static_cast<uint8_t>((value >> 8) & 0xFF);
    out[at++] = static_cast<uint8_t>((value >> 16) & 0xFF);
    out[at++] = static_cast<uint8_t>((value >> 24) & 0xFF);
}

uint32_t get32(const uint8_t* data, std::size_t& at)
{
    const uint32_t value = static_cast<uint32_t>(data[at])
                         | (static_cast<uint32_t>(data[at + 1]) << 8)
                         | (static_cast<uint32_t>(data[at + 2]) << 16)
                         | (static_cast<uint32_t>(data[at + 3]) << 24);
    at += 4;
    return value;
}

void putBytes(std::vector<uint8_t>& out, std::size_t& at,
              const void* data, std::size_t size)
{
    std::memcpy(out.data() + at, data, size);
    at += size;
}

void getBytes(const uint8_t* data, std::size_t& at, void* out, std::size_t size)
{
    std::memcpy(out, data + at, size);
    at += size;
}

} // namespace

std::vector<uint8_t> PatchStateCodec::encode(const PatchState& state)
{
    std::vector<uint8_t> out(size());
    std::size_t at = 0;

    put32(out, at, kPatchStateMagic);
    put32(out, at, kPatchStateVersion);
    putBytes(out, at, state.patch.bytes.data(), state.patch.bytes.size());
    putBytes(out, at, state.patch.shim.data(), state.patch.shim.size());
    putBytes(out, at, state.patch.routes.data(), state.patch.routes.size());
    out[at++] = state.patch.wGlide;
    putBytes(out, at, state.globals.data(), state.globals.size());
    out[at++] = state.bypass;
    out[at++] = static_cast<uint8_t>(state.sourceBank);
    out[at++] = static_cast<uint8_t>(state.sourceSlot);
    return out;
}

bool PatchStateCodec::decode(const uint8_t* data, std::size_t dataSize,
                             PatchState& state)
{
    if (!data || dataSize < minSize())
        return false;
    /* an older layout stops after fewer globals */
    const std::size_t missing = dataSize >= size() ? 0 : size() - dataSize;
    const std::size_t stored = kPatchStateGlobals - missing;

    std::size_t at = 0;
    if (get32(data, at) != kPatchStateMagic)
        return false;
    if (get32(data, at) != kPatchStateVersion)
        return false;

    getBytes(data, at, state.patch.bytes.data(), state.patch.bytes.size());
    getBytes(data, at, state.patch.shim.data(), state.patch.shim.size());
    getBytes(data, at, state.patch.routes.data(), state.patch.routes.size());
    /* The engine's patch bytes are 7-bit; a hand-edited or corrupt project
     * state must not feed it values outside that range. */
    for (auto& byte : state.patch.bytes)
        byte &= 0x7F;
    for (auto& value : state.patch.shim)
        value &= 0x7F;
    for (auto& route : state.patch.routes)
        route = route <= 2 ? route : 0;
    state.patch.wGlide = static_cast<uint8_t>(data[at++] & 0x0F);
    getBytes(data, at, state.globals.data(), stored);
    for (std::size_t i = stored; i < kPatchStateGlobals; ++i)
        state.globals[i] = kPatchStateLegacyGlobals[i];
    state.bypass = data[at++];
    state.sourceBank = static_cast<int8_t>(data[at++]);
    state.sourceSlot = static_cast<int8_t>(data[at++]);
    state.patch.hasExtension = !state.patch.isDefaultExtension();
    return true;
}

} // namespace infekt
