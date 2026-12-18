/* SPDX-License-Identifier: AGPL-3.0-only */
/* The audio-thread path of EngineHost performs no C++ heap allocation after
 * prepare(): the engine's blocks use the instance's fixed storage and the
 * wrapper's preallocated queues. */
#include "engine_host.h"
#include "init_patch.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace {

std::atomic<long> g_newCalls{0};
std::atomic<bool> g_count{false};

void makeLoudPatch(uint8_t* patch)
{
    std::memcpy(patch, INIT_PATCH, 256);
    patch[17] = 127; patch[18] = 0; patch[19] = 0;
    patch[22] = 127; patch[23] = 0; patch[24] = 0;
    patch[25] = 64; patch[26] = 80;
    patch[33] = 64; patch[34] = 0; patch[35] = 0; patch[36] = 127;
    patch[37] = 0; patch[38] = 0;
    patch[91] = 127; patch[10] = 64;
    patch[112] = 0; patch[113] = 0;
    patch[59] = 0; patch[60] = 64; patch[61] = 127; patch[63] = 0;
    patch[97] = 7; patch[98] = 48; patch[99] = 127;
}

} // namespace

void* operator new(std::size_t n)
{
    if (g_count.load(std::memory_order_relaxed))
        g_newCalls.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}

void* operator new[](std::size_t n) { return ::operator new(n); }

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

int main()
{
    infekt::EngineHost host;
    host.setLimiter(true);
    host.prepare(44100.0);
    if (!host.valid())
        return 1;
    uint8_t patch[256];
    makeLoudPatch(patch);
    host.setPatch(patch);
    for (int note : {36, 48, 55, 60, 64})
        host.midi(0x90, static_cast<uint8_t>(note), 127);

    float l[128], r[128];
    /* The first block applies the pending patch and switches; it is setup,
     * not the steady-state audio path. */
    host.process(nullptr, nullptr, l, r, 128, nullptr, 0);

    g_newCalls.store(0, std::memory_order_relaxed);
    g_count.store(true, std::memory_order_relaxed);
    for (int b = 0; b < 256; ++b) {
        if (b == 64)
            host.setLimiter(false);
        if (b == 128)
            host.setLimiter(true);
        if (b == 192)
            host.setHostTempo(90.0, true);
        host.process(nullptr, nullptr, l, r, 128, nullptr, 0);
    }
    g_count.store(false, std::memory_order_relaxed);

    const long calls = g_newCalls.load(std::memory_order_relaxed);
    std::printf("audio-thread allocations: %ld\n", calls);
    return calls == 0 ? 0 : 1;
}
