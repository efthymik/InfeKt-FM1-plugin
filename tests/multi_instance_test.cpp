/* SPDX-License-Identifier: AGPL-3.0-only */
/* Instances are independent: rendering 64 of them interleaved gives each one
 * exactly the samples it gets alone (no mutable state is shared). */
#include "engine_host.h"
#include "init_patch.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace {

constexpr int kInstances = 64;
constexpr int kBlocks = 48;

using infekt::EngineHost;

void makePatch(int instance, uint8_t* patch)
{
    std::memcpy(patch, INIT_PATCH, 256);
    patch[17] = static_cast<uint8_t>(instance % 4);          /* OSC 1 wave */
    patch[19] = static_cast<uint8_t>(40 + instance * 3 % 80); /* shape */
    patch[22] = static_cast<uint8_t>((instance * 7) % 4);    /* OSC 2 wave */
    patch[60] = static_cast<uint8_t>(50 + instance % 40);    /* amp attack */
}

void prepare(EngineHost& host, int instance)
{
    uint8_t patch[256];
    makePatch(instance, patch);
    host.prepare(44100.0);
    host.setPatch(patch);
    host.midi(0x90, static_cast<uint8_t>(45 + instance % 24), 100);
}

/* a checksum that keeps every sample (so a one-LSB difference shows) */
void addTo(std::array<double, 3>& sum, const float* l, const float* r, int n)
{
    for (int i = 0; i < n; ++i) {
        sum[0] += l[i];
        sum[1] += r[i];
        sum[2] += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
    }
}

bool check(bool ok, const char* what)
{
    if (!ok)
        std::printf("FAIL: %s\n", what);
    return ok;
}

} // namespace

int main()
{
    bool ok = true;
    std::vector<std::unique_ptr<EngineHost>> hosts;
    hosts.reserve(kInstances);
    for (int i = 0; i < kInstances; ++i) {
        hosts.push_back(std::make_unique<EngineHost>());
        prepare(*hosts.back(), i);
    }

    std::array<std::array<double, 3>, kInstances> interleaved{};
    float l[128], r[128];
    for (int b = 0; b < kBlocks; ++b) {
        for (int i = 0; i < kInstances; ++i) {
            hosts[static_cast<std::size_t>(i)]->process(nullptr, nullptr, l, r, 128, nullptr, 0);
            addTo(interleaved[static_cast<std::size_t>(i)], l, r, 128);
        }
    }

    /* every instance differs from its neighbours (the patches and notes do) */
    int differing = 0;
    for (int i = 1; i < kInstances; ++i)
        if (interleaved[static_cast<std::size_t>(i)][2]
            != interleaved[static_cast<std::size_t>(i - 1)][2])
            ++differing;
    ok &= check(differing == kInstances - 1, "instances render distinct output");

    /* and each one is bit-identical to its solo render */
    for (int i = 0; i < kInstances; ++i) {
        EngineHost solo;
        prepare(solo, i);
        std::array<double, 3> alone{};
        for (int b = 0; b < kBlocks; ++b) {
            solo.process(nullptr, nullptr, l, r, 128, nullptr, 0);
            addTo(alone, l, r, 128);
        }
        if (alone != interleaved[static_cast<std::size_t>(i)]) {
            std::printf("FAIL: instance %d differs from its solo render\n", i);
            return 1;
        }
    }

    std::printf("ok (%d interleaved instances, each bit-identical alone)\n", kInstances);
    return ok ? 0 : 1;
}
