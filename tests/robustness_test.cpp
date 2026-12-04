/* SPDX-License-Identifier: AGPL-3.0-only */
/* Host-boundary and engine robustness: non-finite rates/tempos, extreme pulse
 * width modulation, and project-state byte validation. */
#include "engine_host.h"
#include "init_patch.h"
#include "patch/patch_state.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

bool finitePair(const float* l, const float* r, int n)
{
    for (int i = 0; i < n; ++i)
        if (!std::isfinite(l[i]) || !std::isfinite(r[i]))
            return false;
    return true;
}

void testHostRates()
{
    const double rates[] = {
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(),
        1e-300, 1e12, 0.0, -1.0
    };
    for (double rate : rates) {
        infekt::EngineHost host;
        host.prepare(rate);
        check(host.hostRate() == infekt::EngineHost::kHardwareRate,
              "invalid host rate falls back to 44.1 kHz");
        float l[128], r[128];
        host.process(nullptr, nullptr, l, r, 128, nullptr, 0);
        check(finitePair(l, r, 128), "invalid host rate renders finite output");
    }
}

void testHostTempo()
{
    const double bpms[] = {
        1e-300, 1e-9, 1e9,
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity()
    };
    for (double bpm : bpms) {
        uint8_t patch[256];
        std::memcpy(patch, INIT_PATCH, sizeof patch);
        patch[148] = 5;   /* delay/reverb clock on */
        patch[112] = 2;   /* reverb mode */

        infekt::EngineHost host;
        host.prepare(44100.0);
        host.setPatch(patch);
        host.setHostTempo(bpm, true);
        host.midi(0x90, 60, 100);
        float l[128], r[128];
        for (int b = 0; b < 8; ++b) {
            host.process(nullptr, nullptr, l, r, 128, nullptr, 0);
            check(finitePair(l, r, 128), "extreme host tempo renders finite output");
        }
    }
}

void testPulseWidthPhase()
{
    uint8_t patch[256];
    std::memcpy(patch, INIT_PATCH, sizeof patch);
    patch[20] = 127;   /* osc 1 semitone */
    patch[21] = 127;   /* osc 1 keytrack */
    patch[18] = 127;   /* osc 1 pulse width */
    patch[76] = 127;   /* LFO 1 -> pulse width */
    patch[67] = 127;   /* LFO 1 rate */
    patch[68] = 0;     /* LFO 1 shape: sine */
    patch[93] = 127;   /* transpose */

    infekt::EngineHost host;
    host.prepare(44100.0);
    host.setPatch(patch);
    host.midi(0x90, 100, 100);

    float l[128], r[128];
    for (int b = 0; b < 64; ++b) {
        host.process(nullptr, nullptr, l, r, 128, nullptr, 0);
        check(finitePair(l, r, 128), "extreme pulse-width modulation renders finite output");
    }
}

void testStateBytes()
{
    infekt::PatchState state;
    for (auto& byte : state.patch.bytes)
        byte = 0xFF;
    for (auto& value : state.patch.shim)
        value = 0xFF;
    for (auto& route : state.patch.routes)
        route = 0xFF;
    state.patch.wGlide = 0xFF;

    const auto encoded = infekt::PatchStateCodec::encode(state);
    infekt::PatchState decoded;
    check(infekt::PatchStateCodec::decode(encoded.data(), encoded.size(), decoded),
          "state decodes");

    bool bytesOk = true, shimOk = true, routesOk = true;
    for (auto byte : decoded.patch.bytes)
        bytesOk = bytesOk && byte <= 0x7F;
    for (auto value : decoded.patch.shim)
        shimOk = shimOk && value <= 0x7F;
    for (auto route : decoded.patch.routes)
        routesOk = routesOk && route <= 2;
    check(bytesOk, "state patch bytes are 7-bit");
    check(shimOk, "state shimmer values are 7-bit");
    check(routesOk, "state routes are 0..2");
    check(decoded.patch.wGlide <= 0x0F, "state W GLIDE is 0..15");
}

} // namespace

int main()
{
    testHostRates();
    testHostTempo();
    testPulseWidthPhase();
    testStateBytes();

    if (failures == 0)
        std::printf("ok\n");
    return failures == 0 ? 0 : 1;
}
