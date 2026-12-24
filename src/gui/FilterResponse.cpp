/* SPDX-License-Identifier: AGPL-3.0-only */
#include "FilterResponse.h"

#include <algorithm>
#include <cmath>

namespace infekt::gui {

namespace {

/* Tables copied from the engine's sy_tables.c (CUTOFF_HZ, RESO_Q, RESO_PB)
 * and synth.c (the K2A filter-2 damping law for analog filter 1). */
struct Point { float x, y; };

const Point kCutoffHz[] = {
    {0, 24.75f}, {2, 28.44f}, {4, 31.18f}, {6, 34.97f}, {8, 38.57f}, {10, 43.44f},
    {12, 48.08f}, {14, 53.65f}, {16, 59.64f}, {18, 66.45f}, {20, 74.13f}, {22, 82.37f},
    {24, 92.16f}, {28, 114.49f}, {32, 142.2f}, {36, 176.62f}, {40, 219.25f},
    {44, 271.99f}, {48, 337.35f}, {52, 418.16f}, {56, 518.02f}, {60, 641.43f},
    {64, 793.71f}, {68, 988.36f}, {72, 1230.41f}, {76, 1531.26f}, {80, 1905.07f},
    {84, 2369.28f}, {88, 2953.07f}, {92, 3660.15f}, {96, 4545.97f}, {100, 5642.88f},
    {104, 6998.23f}, {108, 8675.13f}, {112, 10739.95f}, {116, 13283.39f},
    {120, 16409.36f}, {124, 20262.f}, {127, 21807.f}
};

const Point kResoQ[] = {
    {0, 0.703f}, {16, 0.904f}, {32, 1.573f}, {48, 2.84f}, {64, 5.071f}, {80, 9.08f},
    {96, 16.08f}, {104, 27.7f}, {108, 43.3f}, {112, 101.f}, {116, 119.f},
    {120, 145.f}, {124, 182.f}, {127, 233.f}
};

const Point kResoPb[] = {
    {0, 0.f}, {16, -1.2f}, {32, -1.1f}, {48, -2.5f}, {64, -4.1f}, {80, -5.7f},
    {96, -7.8f}, {104, -8.5f}, {112, -9.2f}, {127, -11.8f}
};

const Point kK2a[] = {
    {0, 1.401f}, {10, 1.318f}, {20, 1.236f}, {30, 1.154f}, {40, 1.039f},
    {50, 0.899f}, {60, 0.759f}, {70, 0.630f}, {80, 0.548f}, {90, 0.466f},
    {100, 0.384f}, {110, 0.325f}, {120, 0.274f}, {127, 0.236f}
};

template <std::size_t N>
float interp(const Point (&pts)[N], float x)
{
    x = std::clamp(x, pts[0].x, pts[N - 1].x);
    for (std::size_t i = 0; i + 1 < N; ++i) {
        if (x <= pts[i + 1].x) {
            const float t = (x - pts[i].x) / (pts[i + 1].x - pts[i].x);
            return pts[i].y + t * (pts[i + 1].y - pts[i].y);
        }
    }
    return pts[N - 1].y;
}

constexpr float kRate = 44100.0f;

float cutoffHz(float steps)
{
    const float hz = interp(kCutoffHz, std::clamp(steps, 0.0f, 127.0f));
    const float hi = std::min(23000.0f, 0.489f * kRate);
    return std::clamp(hz, 24.7f, hi);
}

float dampingK(float resonance)
{
    return 1.0f / interp(kResoQ, std::clamp(resonance, 0.0f, 127.0f));
}

float passbandGain(float resonance)
{
    return std::pow(10.0f, interp(kResoPb, std::clamp(resonance, 0.0f, 127.0f)) / 20.0f);
}

float toDb(float mag)
{
    return 20.0f * std::log10(std::max(mag, 1.0e-5f));
}

} // namespace

float filterLinkOffset(float offsetSteps)
{
    const float a = std::abs(offsetSteps);
    const float r = a <= 16.0f ? 0.5f * a
                  : a <= 32.0f ? 8.0f + 1.5f * (a - 16.0f)
                  : a <= 48.0f ? 32.0f + 2.0f * (a - 32.0f)
                               : 64.0f + 4.0f * (a - 48.0f);
    return offsetSteps < 0.0f ? -r : r;
}

float filterResponseDb(const FilterResponseParams& params, float freqHz)
{
    const int mode = std::clamp(params.mode, 0, 7);
    if (mode == 4)
        return -120.0f;
    if (mode == 6)
        return 0.0f;

    const float reso = std::clamp(params.resonance, 0.0f, 127.0f);
    const float fc = cutoffHz(params.cutoff);

    if (mode == 5 || mode == 7) {
        /* linearised ladder: four one-pole stages, feedback from stage 4;
         * mode 5 taps stage 2, mode 7 stage 4. */
        const float x = std::clamp(freqHz, 1.0f, 22000.0f) / fc;
        const float mag1 = 1.0f / std::sqrt(1.0f + x * x);
        const float phase1 = -std::atan(x);
        const int tap = mode == 5 ? 2 : 4;
        const float magTap = std::pow(mag1, static_cast<float>(tap));
        const float mag4 = std::pow(mag1, 4.0f);
        const float phase4 = 4.0f * phase1;
        const float k0 = 0.62f;
        const float K = k0 + (3.72f - k0) * std::pow(reso / 127.0f, 1.5f);
        const float dr = 1.0f + K * mag4 * std::cos(phase4);
        const float di = K * mag4 * std::sin(phase4);
        const float denom = std::sqrt(dr * dr + di * di);
        const float mag = (magTap / std::max(denom, 1.0e-4f)) * (1.0f + k0);
        return toDb(mag);
    }

    /* digital state-variable filter; its loop is the bilinear SVF with
     * g = tan(pi fc / fs) and damping k = 1/Q. */
    const float f = std::clamp(freqHz, 1.0f, 0.49f * kRate);
    const float t = std::tan(3.14159265f * f / kRate);
    const float g = std::tan(3.14159265f * fc / kRate);
    float k, pg, bpGain;
    if (params.plainSvf) {
        k = interp(kK2a, reso);
        pg = 1.0f;
        bpGain = 1.4225f * k / 1.401f;
    } else {
        k = dampingK(reso);
        pg = passbandGain(reso);
        bpGain = 1.4225f;
    }
    const float dr = g * g - t * t;
    const float di = k * g * t;
    const float denom = std::sqrt(dr * dr + di * di);
    float mag = 1.0f;
    switch (mode) {
    case 0: mag = pg * g * g / denom; break;
    case 1: mag = pg * t * t / denom; break;
    case 2: mag = pg * bpGain * g * t / denom; break;
    default: mag = std::abs(dr) / denom; break;
    }
    return toDb(mag);
}

} // namespace infekt::gui
