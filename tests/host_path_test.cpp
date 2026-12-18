/* SPDX-License-Identifier: AGPL-3.0-only */
/* The plugin's EngineHost wrapper and a direct engine render agree sample
 * for sample, including host-BPM following and the reverb/shimmer switches. */
#include "engine_host.h"
#include "init_patch.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace {

constexpr int kBlock = 128;
constexpr int kBlocksA = 64;
constexpr int kBlocksB = 64;
constexpr int kBlocksC = 128;

using infekt::EngineHost;

void setHostClock(sy_synth* s, float framesPerTick)
{
    s->xclk_on = 1;
    s->xclk_per = framesPerTick;
    s->xclk_arp = framesPerTick;
    s->xclk_pw = framesPerTick;
    s->xclk_ul = 1;
}

bool compareBlock(const float* aL, const float* aR, const float* bL, const float* bR,
                  int block, bool& reported)
{
    for (int i = 0; i < kBlock; ++i) {
        if (std::memcmp(&aL[i], &bL[i], sizeof(float)) != 0 ||
            std::memcmp(&aR[i], &bR[i], sizeof(float)) != 0) {
            if (!reported) {
                std::printf("first difference at block %d frame %d\n", block, i);
                reported = true;
            }
            return false;
        }
    }
    return true;
}

void makeLoudPatch(uint8_t* patch)
{
    std::memcpy(patch, INIT_PATCH, 256);
    /* two detuned pulse/square oscillators, max volumes, unison, fast amp env */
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

const int kChordNotes[] = {36, 48, 55, 60, 64};

float peakOf(const float* l, const float* r, int n, float& peakL, float& peakR)
{
    peakL = 0.0f;
    peakR = 0.0f;
    for (int i = 0; i < n; ++i) {
        peakL = std::fmax(peakL, std::fabs(l[i]));
        peakR = std::fmax(peakR, std::fabs(r[i]));
    }
    return std::fmax(peakL, peakR);
}

bool loudChordUnclippedAndMetered()
{
    EngineHost host;
    host.prepare(44100.0);
    uint8_t patch[256];
    makeLoudPatch(patch);
    host.setPatch(patch);
    for (int note : kChordNotes)
        host.midi(0x90, static_cast<uint8_t>(note), 127);

    float l[kBlock], r[kBlock];
    float overall = 0.0f;
    bool meterOk = true;
    bool above = false;
    bool clipL = false;
    bool clipR = false;
    for (int b = 0; b < 64; ++b) {
        host.process(nullptr, nullptr, l, r, kBlock, nullptr, 0);
        float peakL = 0.0f, peakR = 0.0f;
        const float blockPeak = peakOf(l, r, kBlock, peakL, peakR);
        overall = std::fmax(overall, blockPeak);
        if (peakL > 1.0f)
            clipL = true;
        if (peakR > 1.0f)
            clipR = true;
        const auto m = host.meter();
        if (m.peakL != peakL || m.peakR != peakR)
            meterOk = false;
        if (m.clipL != clipL || m.clipR != clipR)
            meterOk = false;
        if (m.holdL < m.levelL - 1e-6f || m.holdR < m.levelR - 1e-6f)
            meterOk = false;
        if (m.peakL > 1.0f || m.peakR > 1.0f)
            above = true;
    }
    std::printf("loud chord peak %.3f (meter %s)\n", overall, meterOk ? "ok" : "bad");
    return overall > 1.0f && above && meterOk && clipL && clipR;
}

bool hostRateMeterIncludesResamplerOvershoot()
{
    EngineHost host;
    host.setResampling(infekt::kResamplerHigh);
    host.prepare(48000.0);
    uint8_t patch[256];
    makeLoudPatch(patch);
    host.setPatch(patch);
    for (int note : kChordNotes)
        host.midi(0x90, static_cast<uint8_t>(note), 127);

    float l[kBlock], r[kBlock];
    float overall = 0.0f;
    bool meterOk = true;
    bool above = false;
    for (int b = 0; b < 96; ++b) {
        host.process(nullptr, nullptr, l, r, kBlock, nullptr, 0);
        float peakL = 0.0f, peakR = 0.0f;
        const float blockPeak = peakOf(l, r, kBlock, peakL, peakR);
        overall = std::fmax(overall, blockPeak);
        const auto m = host.meter();
        if (m.peakL != peakL || m.peakR != peakR)
            meterOk = false;
        if (m.peakL > 1.0f || m.peakR > 1.0f)
            above = true;
    }
    std::printf("48 kHz host-rate peak %.3f (meter %s)\n", overall, meterOk ? "ok" : "bad");
    return overall > 1.0f && above && meterOk;
}

std::vector<float> renderPartVolumeCase(uint8_t byte7, bool setParam7,
                                        bool hostCc7, bool externalCc7)
{
    EngineHost host;
    host.prepare(44100.0);
    uint8_t patch[256];
    makeLoudPatch(patch);
    patch[7] = byte7;
    host.setPatch(patch);
    if (setParam7)
        host.setParam(7, 0);
    if (externalCc7)
        host.midi(0xB0, 7, 0);
    for (int note : kChordNotes)
        host.midi(0x90, static_cast<uint8_t>(note), 127);

    infekt::MidiEvent events[6];
    int eventCount = 0;
    if (hostCc7) {
        events[eventCount].sampleOffset = 0;
        events[eventCount].status = 0xB0;
        events[eventCount].d1 = 7;
        events[eventCount].d2 = 0;
        ++eventCount;
    }

    std::vector<float> out;
    float l[kBlock], r[kBlock];
    for (int b = 0; b < 24; ++b) {
        host.process(nullptr, nullptr, l, r, kBlock,
                     b == 0 ? events : nullptr, b == 0 ? eventCount : 0);
        out.insert(out.end(), l, l + kBlock);
        out.insert(out.end(), r, r + kBlock);
    }
    uint8_t got[256];
    host.getPatch(got);
    if (setParam7 || hostCc7 || externalCc7) {
        if (got[7] != (setParam7 ? 0 : byte7))
            out.push_back(-12345.0f);   /* sentinel: patch byte was overwritten */
    }
    return out;
}

bool partVolumeDecoupled()
{
    const auto reference = renderPartVolumeCase(127, false, false, false);
    const auto dataByte = renderPartVolumeCase(0, false, false, false);
    const auto rawParam = renderPartVolumeCase(127, true, false, false);
    const auto hostCc = renderPartVolumeCase(127, false, true, false);
    const auto externalCc = renderPartVolumeCase(127, false, false, true);
    bool ok = reference == dataByte;
    ok &= reference == rawParam;
    ok &= reference == hostCc;
    ok &= reference == externalCc;
    return ok;
}

} // namespace

int main()
{
    /* The direct reference, set up exactly as EngineHost::initEngine does. */
    std::unique_ptr<sy_synth> ref(new sy_synth{});
    sy_init(ref.get(), 44100.0f);
    ref->opt = 0;
    ref->channel = -1;
    ref->max_voices = 32;
    ref->uni_max = 12;
    ref->uni_mono = 12;
    ref->uni_auto = 0;
    ref->uni_steal = 1;
    ref->osc_clean = 0.0f;
    ref->flt_sm = 0;
    ref->clip_in_render = 0;   /* the plugin's unclipped signal path */
    sy_set_max_voices(ref.get(), 32);
    hyb_rv_set_full(ref.get(), 0);
    const uint8_t shim[8] = {0, 0, 100, 64, 0, 0, 0, 57};
    hyb_rv_shim(ref.get(), shim);
    for (int i = 0; i < 12; ++i)
        ref->shx_rt[i] = 0;
    sy_load_patch(ref.get(), INIT_PATCH);

    EngineHost host;
    host.prepare(44100.0);
    if (!host.valid())
        return 1;
    host.setHostTempo(120.0, true);

    const double rate = 44100.0;
    const float tick120 = static_cast<float>(rate * 60.0 / (24.0 * 120.0));
    const float tick90 = static_cast<float>(rate * 60.0 / (24.0 * 90.0));

    sy_midi(ref.get(), 0x90, 60, 100);
    host.midi(0x90, 60, 100);

    bool ok = true;
    bool reported = false;
    float hl[kBlock], hr[kBlock], rl[kBlock], rr[kBlock];

    for (int b = 0; b < kBlocksA + kBlocksB + kBlocksC; ++b) {
        if (b == kBlocksA) {
            host.setHostTempo(90.0, true);
        }
        if (b == kBlocksA + kBlocksB) {
            sy_midi(ref.get(), 0x80, 60, 0);
            host.midi(0x80, 60, 0);
        }
        setHostClock(ref.get(), b < kBlocksA ? tick120 : tick90);

        host.process(nullptr, nullptr, hl, hr, kBlock, nullptr, 0);
        sy_render(ref.get(), rl, rr, nullptr, nullptr);
        if (!compareBlock(hl, hr, rl, rr, b, reported))
            ok = false;
    }

    sy_all_off(ref.get());
    ok &= loudChordUnclippedAndMetered();
    ok &= hostRateMeterIncludesResamplerOvershoot();
    ok &= partVolumeDecoupled();
    std::printf(ok ? "ok\n" : "mismatch\n");
    return ok ? 0 : 1;
}
