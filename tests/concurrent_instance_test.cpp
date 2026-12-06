/* SPDX-License-Identifier: AGPL-3.0-only */
/* Concurrent instances are independent: every instance rendered on its own
 * thread is bit-identical to the same instance rendered alone. */
#include "engine_host.h"
#include "init_patch.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

namespace {

constexpr int kInstances = 32;
constexpr int kThreads = 16;
constexpr int kBlocks = 64;

using infekt::EngineHost;

struct Instance {
    std::unique_ptr<EngineHost> host;
    uint64_t hash = 0;
};

void makePatch(int instance, uint8_t* patch)
{
    std::memcpy(patch, INIT_PATCH, 256);
    patch[17] = static_cast<uint8_t>(instance % 4);           /* OSC 1 wave */
    patch[19] = static_cast<uint8_t>(40 + instance * 3 % 80); /* shape */
    patch[22] = static_cast<uint8_t>((instance * 7) % 4);     /* OSC 2 wave */
    patch[60] = static_cast<uint8_t>(50 + instance % 40);     /* amp attack */
    patch[97] = static_cast<uint8_t>(instance % 4);           /* unison voices */
    patch[112] = static_cast<uint8_t>(instance % 5 == 0 ? 2 : 0); /* some reverbs */
    patch[113] = static_cast<uint8_t>(instance % 5 == 0 ? 80 : 0);
}

void prepare(Instance& inst, int index)
{
    uint8_t patch[256];
    makePatch(index, patch);
    inst.host = std::make_unique<EngineHost>();
    inst.host->prepare(44100.0);
    inst.host->setPatch(patch);
    inst.host->midi(0x90, static_cast<uint8_t>(45 + index % 24), 100);
}

uint64_t render(Instance& inst)
{
    uint64_t h = 1469598103934665603ull;
    float l[128], r[128];
    for (int b = 0; b < kBlocks; ++b) {
        inst.host->process(nullptr, nullptr, l, r, 128, nullptr, 0);
        for (int i = 0; i < 128; ++i) {
            uint32_t bits;
            std::memcpy(&bits, &l[i], sizeof bits);
            h ^= bits;
            h *= 1099511628211ull;
            std::memcpy(&bits, &r[i], sizeof bits);
            h ^= bits;
            h *= 1099511628211ull;
        }
    }
    return h;
}

} // namespace

int main()
{
    /* Two identical sets: one rendered alone, one concurrently.  A fresh
     * engine starts from the same state, so the comparison is exact. */
    std::vector<Instance> soloSet(kInstances), concSet(kInstances);
    for (int i = 0; i < kInstances; ++i) {
        prepare(soloSet[static_cast<std::size_t>(i)], i);
        prepare(concSet[static_cast<std::size_t>(i)], i);
    }

    std::vector<uint64_t> solo(kInstances);
    for (int i = 0; i < kInstances; ++i)
        solo[static_cast<std::size_t>(i)] = render(soloSet[static_cast<std::size_t>(i)]);

    /* The concurrent set, each instance on one of kThreads threads. */
    std::atomic<int> next{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&]() {
            for (;;) {
                const int i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= kInstances)
                    return;
                concSet[static_cast<std::size_t>(i)].hash =
                    render(concSet[static_cast<std::size_t>(i)]);
            }
        });
    }
    for (auto& th : threads)
        th.join();

    bool ok = true;
    for (int i = 0; i < kInstances; ++i) {
        if (solo[static_cast<std::size_t>(i)] != concSet[static_cast<std::size_t>(i)].hash) {
            std::printf("FAIL: instance %d differs from its solo render\n", i);
            ok = false;
        }
    }
    if (ok)
        std::printf("ok (%d instances, %d threads, each bit-identical alone)\n", kInstances, kThreads);
    return ok ? 0 : 1;
}
