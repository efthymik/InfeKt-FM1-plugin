/* SPDX-License-Identifier: AGPL-3.0-only */
/* Factory A001 must use its LFO 3 -> SHIM MOD extension route. */
#include "engine_host.h"
#include "patch/factory_bank.h"
#include "patch/patch.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> readFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "cannot open %s\n", path.c_str());
        return {};
    }
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>());
}

struct RenderResult {
    double energy = 0.0;
    uint64_t hash = 1469598103934665603ull;
};

RenderResult render(const infekt::Patch& patch, bool useRoutes)
{
    infekt::EngineHost host;
    host.prepare(44100.0);
    host.setPatch(patch.bytes.data());
    host.setShimmer(patch.shim.data(), patch.wGlide);

    std::array<uint8_t, 12> routes{};
    if (useRoutes)
        routes = patch.routes;
    host.setShimRoutes(routes.data());

    infekt::MidiEvent noteOn{};
    noteOn.status = 0x90;
    noteOn.d1 = 60;
    noteOn.d2 = 100;

    RenderResult result;
    float left[128];
    float right[128];
    /* 192 blocks: the shimmer's pitch modulation arms after RVS_ARM (80)
     * blocks and ramps in over the next ~70; 64 was too short for a fresh
     * instance (the old expectation relied on state leaking between the two
     * renders of one process -- the engine's statics are per-instance now). */
    for (int block = 0; block < 192; ++block) {
        host.process(nullptr, nullptr, left, right, 128,
                     block == 0 ? &noteOn : nullptr,
                     block == 0 ? 1 : 0);

        for (int i = 0; i < 128; ++i) {
            result.energy += static_cast<double>(left[i]) * left[i]
                           + static_cast<double>(right[i]) * right[i];

            uint32_t bits = 0;
            std::memcpy(&bits, &left[i], sizeof bits);
            result.hash ^= bits;
            result.hash *= 1099511628211ull;
            std::memcpy(&bits, &right[i], sizeof bits);
            result.hash ^= bits;
            result.hash *= 1099511628211ull;
        }
    }
    return result;
}

} // namespace

int main()
{
    const std::string dir = INFEKT_FACTORY_DIR;
    const auto bytesA = readFile(dir + "/factory_InfeKt_A_001-128.syx");
    const auto bytesB = readFile(dir + "/factory_InfeKt_B_001-128.syx");
    if (bytesA.empty() || bytesB.empty())
        return 1;

    infekt::FactoryBank factory;
    std::string error;
    if (!factory.load(bytesA.data(), bytesA.size(),
                      bytesB.data(), bytesB.size(), &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }

    const auto& a001 = factory.bank(0).slots[0];
    const auto routes = a001.routes;
    if (routes[11] != 2) {
        std::fprintf(stderr, "A001 does not carry LFO 3 -> SHIM MOD\n");
        return 1;
    }

    {
        infekt::EngineHost probe;
        probe.prepare(44100.0);
        probe.setShimmer(a001.shim.data(), a001.wGlide);
        probe.setShimRoutes(a001.routes.data());
        std::array<uint8_t, 12> got{};
        probe.getShimRoutes(got.data());
        if (got[11] != 2 || probe.getWGlide() != 5) {
            std::fprintf(stderr, "EngineHost did not keep A001's extension\n");
            return 1;
        }
    }

    const auto withRoute = render(a001, true);
    const auto withoutRoute = render(a001, false);

    if (withRoute.energy <= 0.0 || withoutRoute.energy <= 0.0) {
        std::fprintf(stderr, "A001 render is silent\n");
        return 1;
    }
    if (withRoute.hash == withoutRoute.hash) {
        std::fprintf(stderr, "A001 LFO 3 -> SHIM MOD route has no effect\n");
        return 1;
    }

    std::printf("ok (route %.6f / no-route %.6f)\n",
                withRoute.energy, withoutRoute.energy);
    return 0;
}
