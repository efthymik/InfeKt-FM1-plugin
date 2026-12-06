/* SPDX-License-Identifier: AGPL-3.0-only */
/* The audio-thread path of EngineHost performs no C++ heap allocation after
 * prepare(): the engine's blocks use the instance's fixed storage and the
 * wrapper's preallocated queues. */
#include "engine_host.h"
#include "init_patch.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {

std::atomic<long> g_newCalls{0};
std::atomic<bool> g_count{false};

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
    host.prepare(44100.0);
    if (!host.valid())
        return 1;
    host.setPatch(INIT_PATCH);
    host.midi(0x90, 60, 100);

    float l[128], r[128];
    /* The first block applies the pending patch and switches; it is setup,
     * not the steady-state audio path. */
    host.process(nullptr, nullptr, l, r, 128, nullptr, 0);

    g_newCalls.store(0, std::memory_order_relaxed);
    g_count.store(true, std::memory_order_relaxed);
    for (int b = 0; b < 256; ++b) {
        if (b == 64)
            host.setHostTempo(90.0, true);
        host.process(nullptr, nullptr, l, r, 128, nullptr, 0);
    }
    g_count.store(false, std::memory_order_relaxed);

    const long calls = g_newCalls.load(std::memory_order_relaxed);
    std::printf("audio-thread allocations: %ld\n", calls);
    return calls == 0 ? 0 : 1;
}
