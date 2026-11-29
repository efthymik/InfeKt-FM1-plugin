/* SPDX-License-Identifier: AGPL-3.0-only */
/* The hardware-rate resampling:
 * - the sinc converter reproduces sines in its pass band (44.1 -> 48 / 96 kHz
 *   out, 48 / 96 -> 44.1 kHz in) at each quality, a 19 kHz one at HIGH too
 * - at 44.1 kHz an EngineHost renders bit for bit the same with resampling
 *   off or on (nothing is converted)
 * - at 48 kHz the converted render does not depend on how the host splits its
 *   calls, sounds, and differs from the host-rate render
 * - the reported latency: 128 frames off or at 44.1 kHz, more when converting
 * - a resampling change while running restarts the engine at the new rate
 * - the input bus reaches the engine through the input converter */
#include "engine_host.h"
#include "resampler.h"
#include "init_patch.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using infekt::EngineHost;
using infekt::SincKernel;
using infekt::StreamResampler;

constexpr double kPi = 3.14159265358979323846;

bool check(bool ok, const char* what)
{
    if (!ok)
        std::printf("FAIL: %s\n", what);
    return ok;
}

/* The worst error of a converted sine against the ideal one at the output
 * rate (after the start, where the history is still zeros). */
double sineError(double inRate, double outRate, int quality, double hz)
{
    SincKernel kernel;
    kernel.build(inRate, outRate, quality);
    StreamResampler rs;
    rs.allocate(kernel.halfWidth(), 64);
    rs.configure(&kernel, inRate, outRate);

    const double amp = 0.5;
    const int outFrames = 3000;
    long long in = 0;
    double worst = 0.0;
    for (int n = 0; n < outFrames; ++n) {
        while (!rs.ready()) {
            float block[64];
            for (int i = 0; i < 64; ++i, ++in)
                block[i] = static_cast<float>(amp * std::sin(2.0 * kPi * hz * static_cast<double>(in) / inRate));
            rs.push(block, block, 64);
        }
        float l = 0.0f, r = 0.0f;
        rs.pull(l, r);
        if (n >= 600) {
            const double ideal = amp * std::sin(2.0 * kPi * hz * n / outRate);
            worst = std::fmax(worst, std::fabs(l - ideal));
            worst = std::fmax(worst, std::fabs(r - ideal));
        }
    }
    return worst;
}

struct Render {
    std::vector<float> l, r;
};

Render render(double rate, int resampling, int framesPerCall, int totalFrames,
              bool withInput = false, int inMode = 0)
{
    EngineHost host;
    host.setResampling(resampling);
    host.prepare(rate);
    host.setPatch(INIT_PATCH);
    if (withInput)
        host.setParam(101, inMode);
    host.midi(0x90, 57, 100);

    Render out;
    out.l.resize(static_cast<std::size_t>(totalFrames));
    out.r.resize(static_cast<std::size_t>(totalFrames));
    std::vector<float> inL(static_cast<std::size_t>(framesPerCall));
    std::vector<float> inR(static_cast<std::size_t>(framesPerCall));
    long long t = 0;
    for (int pos = 0; pos < totalFrames; pos += framesPerCall) {
        const int n = std::min(framesPerCall, totalFrames - pos);
        for (int i = 0; i < n; ++i, ++t) {
            const float s = static_cast<float>(0.3 * std::sin(2.0 * kPi * 440.0 * static_cast<double>(t) / rate));
            inL[static_cast<std::size_t>(i)] = s;
            inR[static_cast<std::size_t>(i)] = s;
        }
        host.process(withInput ? inL.data() : nullptr, withInput ? inR.data() : nullptr,
                     out.l.data() + pos, out.r.data() + pos, n, nullptr, 0);
    }
    return out;
}

double energy(const Render& r)
{
    double e = 0.0;
    for (std::size_t i = 0; i < r.l.size(); ++i)
        e += static_cast<double>(r.l[i]) * r.l[i] + static_cast<double>(r.r[i]) * r.r[i];
    return e;
}

bool same(const Render& a, const Render& b)
{
    return a.l == b.l && a.r == b.r;
}

bool finite(const Render& r)
{
    for (std::size_t i = 0; i < r.l.size(); ++i)
        if (!std::isfinite(r.l[i]) || !std::isfinite(r.r[i]))
            return false;
    return true;
}

} // namespace

int main()
{
    bool ok = true;

    /* the converter */
    const double e48h = sineError(44100.0, 48000.0, 3, 1000.0);
    const double e48m = sineError(44100.0, 48000.0, 2, 1000.0);
    const double e48l = sineError(44100.0, 48000.0, 1, 1000.0);
    const double e48top = sineError(44100.0, 48000.0, 3, 19000.0);
    const double e96 = sineError(44100.0, 96000.0, 3, 10000.0);
    const double eIn48 = sineError(48000.0, 44100.0, 3, 1000.0);
    const double eIn96 = sineError(96000.0, 44100.0, 3, 15000.0);
    std::printf("sine errors: 48k high %.2e medium %.2e low %.2e, 19 kHz %.2e, 96k %.2e, "
                "in 48k %.2e, in 96k %.2e\n", e48h, e48m, e48l, e48top, e96, eIn48, eIn96);
    ok &= check(e48h < 2e-5, "44.1 -> 48 kHz HIGH reproduces 1 kHz");
    ok &= check(e48m < 2e-4, "44.1 -> 48 kHz MEDIUM reproduces 1 kHz");
    ok &= check(e48l < 2e-3, "44.1 -> 48 kHz LOW reproduces 1 kHz");
    ok &= check(e48top < 2e-4, "44.1 -> 48 kHz HIGH reproduces 19 kHz");
    ok &= check(e96 < 2e-5, "44.1 -> 96 kHz HIGH reproduces 10 kHz");
    ok &= check(eIn48 < 2e-5, "48 -> 44.1 kHz HIGH reproduces 1 kHz");
    ok &= check(eIn96 < 2e-5, "96 -> 44.1 kHz HIGH reproduces 15 kHz");

    /* the latency */
    ok &= check(EngineHost::latencyFor(44100.0, infekt::kResamplerHigh) == 128, "44.1 kHz: 128 frames");
    ok &= check(EngineHost::latencyFor(48000.0, infekt::kResamplerOff) == 128, "off: 128 frames");
    ok &= check(EngineHost::latencyFor(48000.0, infekt::kResamplerHigh) > 140, "48 kHz high: more than a block");
    ok &= check(EngineHost::latencyFor(48000.0, infekt::kResamplerLow)
                < EngineHost::latencyFor(48000.0, infekt::kResamplerHigh), "low converts with less latency");

    const int total = 48000;

    /* 44.1 kHz: nothing converted, the render is the host-rate render */
    ok &= check(same(render(44100.0, infekt::kResamplerOff, 128, total),
                     render(44100.0, infekt::kResamplerHigh, 128, total)),
                "44.1 kHz renders bit-identically with resampling on and off");

    /* 48 kHz converted: independent of the host's call sizes */
    const Render a = render(48000.0, infekt::kResamplerHigh, 128, total);
    const Render b = render(48000.0, infekt::kResamplerHigh, 37, total);
    const Render c = render(48000.0, infekt::kResamplerHigh, 1024, total);
    ok &= check(finite(a), "48 kHz converted render is finite");
    ok &= check(energy(a) > 0.0, "48 kHz converted render sounds");
    ok &= check(same(a, b) && same(a, c), "48 kHz converted render does not depend on the call size");
    const Render native = render(48000.0, infekt::kResamplerOff, 128, total);
    ok &= check(energy(native) > 0.0 && !same(a, native), "48 kHz: host rate and hardware rate differ");

    /* the input bus through the input converter (IN MODE 3: to the effects) */
    const Render dry = render(48000.0, infekt::kResamplerHigh, 128, total, false, 3);
    const Render wet = render(48000.0, infekt::kResamplerHigh, 128, total, true, 3);
    ok &= check(finite(wet) && energy(wet) > energy(dry) * 1.01, "48 kHz: the input reaches the engine");

    /* switching while running */
    {
        EngineHost host;
        host.setResampling(infekt::kResamplerHigh);
        host.prepare(48000.0);
        host.setPatch(INIT_PATCH);
        host.midi(0x90, 60, 100);
        float l[256], r[256];
        host.process(nullptr, nullptr, l, r, 256, nullptr, 0);
        ok &= check(host.engineRate() == 44100.0, "high: the engine runs at 44.1 kHz");
        host.setResampling(infekt::kResamplerOff);
        host.process(nullptr, nullptr, l, r, 256, nullptr, 0);
        ok &= check(host.engineRate() == 48000.0, "off: the engine runs at the host rate");
        host.setResampling(infekt::kResamplerLow);
        host.process(nullptr, nullptr, l, r, 256, nullptr, 0);   /* (the switch starts the engine again) */
        host.midi(0x90, 60, 100);
        double e = 0.0;
        for (int i = 0; i < 64; ++i) {
            host.process(nullptr, nullptr, l, r, 256, nullptr, 0);
            for (int j = 0; j < 256; ++j)
                e += static_cast<double>(l[j]) * l[j] + static_cast<double>(r[j]) * r[j];
        }
        ok &= check(host.engineRate() == 44100.0 && std::isfinite(e) && e > 0.0,
                    "back to 44.1 kHz: the engine plays again");
    }

    if (ok)
        std::printf("ok (converter, latency, bit-identity at 44.1 kHz, call-size independence, switching)\n");
    return ok ? 0 : 1;
}
