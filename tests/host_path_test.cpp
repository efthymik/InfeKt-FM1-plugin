/* SPDX-License-Identifier: AGPL-3.0-only */
/* The plugin's EngineHost wrapper and a direct engine render agree sample
 * for sample, including host-BPM following and the reverb/shimmer switches. */
#include "engine_host.h"
#include "init_patch.h"

#include <algorithm>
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

constexpr double kLimiterCeiling = 0.9660508789898133;   /* 10^(-0.3/20) */

void startLoudChord(EngineHost& host)
{
    uint8_t patch[256];
    makeLoudPatch(patch);
    host.setPatch(patch);
    for (int note : kChordNotes)
        host.midi(0x90, static_cast<uint8_t>(note), 127);
}

bool loudChordLimitedAndMetered()
{
    EngineHost host;
    host.setLimiter(true);
    host.prepare(44100.0);
    startLoudChord(host);

    float l[kBlock], r[kBlock];
    float overall = 0.0f;
    bool meterOk = true;
    bool finite = true;
    bool aboveCeiling = false;
    bool clip = false;
    for (int b = 0; b < 96; ++b) {
        host.process(nullptr, nullptr, l, r, kBlock, nullptr, 0);
        float peakL = 0.0f, peakR = 0.0f;
        const float blockPeak = peakOf(l, r, kBlock, peakL, peakR);
        overall = std::fmax(overall, blockPeak);
        for (int i = 0; i < kBlock; ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i]))
                finite = false;
        }
        if (peakL > kLimiterCeiling || peakR > kLimiterCeiling)
            aboveCeiling = true;
        const auto m = host.meter();
        if (m.peakL != peakL || m.peakR != peakR)
            meterOk = false;
        if (m.clipL || m.clipR || m.holdL > kLimiterCeiling
            || m.holdR > kLimiterCeiling)
            clip = true;
    }
    std::printf("limited chord peak %.3f (ceiling %.3f, meter %s)\n",
                overall, kLimiterCeiling, meterOk ? "ok" : "bad");
    return overall > 0.5f && !aboveCeiling && meterOk && finite && !clip;
}

bool hostRateLimitedIncludesResamplerOvershoot()
{
    EngineHost host;
    host.setResampling(infekt::kResamplerHigh);
    host.setLimiter(true);
    host.prepare(48000.0);
    startLoudChord(host);

    float l[kBlock], r[kBlock];
    float overall = 0.0f;
    bool meterOk = true;
    bool finite = true;
    bool aboveCeiling = false;
    for (int b = 0; b < 128; ++b) {
        host.process(nullptr, nullptr, l, r, kBlock, nullptr, 0);
        float peakL = 0.0f, peakR = 0.0f;
        const float blockPeak = peakOf(l, r, kBlock, peakL, peakR);
        overall = std::fmax(overall, blockPeak);
        for (int i = 0; i < kBlock; ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i]))
                finite = false;
        }
        if (peakL > kLimiterCeiling || peakR > kLimiterCeiling)
            aboveCeiling = true;
        const auto m = host.meter();
        if (m.peakL != peakL || m.peakR != peakR)
            meterOk = false;
    }
    std::printf("48 kHz limited peak %.3f (meter %s)\n",
                overall, meterOk ? "ok" : "bad");
    return overall > 0.5f && !aboveCeiling && meterOk && finite;
}

std::vector<float> renderWithCalls(double rate, int frames, int callSize, bool limiter)
{
    EngineHost host;
    host.setResampling(infekt::kResamplerHigh);
    host.setLimiter(limiter);
    host.prepare(rate);
    startLoudChord(host);

    std::vector<float> outL(static_cast<std::size_t>(frames));
    std::vector<float> outR(static_cast<std::size_t>(frames));
    int pos = 0;
    while (pos < frames) {
        const int n = std::min(callSize, frames - pos);
        host.process(nullptr, nullptr, outL.data() + pos, outR.data() + pos, n, nullptr, 0);
        pos += n;
    }
    outL.insert(outL.end(), outR.begin(), outR.end());
    return outL;
}

bool limiterCallSizeIndependent()
{
    constexpr int kFrames = 128 * 37;
    bool ok = true;
    for (double rate : {44100.0, 48000.0}) {
        const auto a = renderWithCalls(rate, kFrames, 128, true);
        const auto b = renderWithCalls(rate, kFrames, 37, true);
        const bool same = a.size() == b.size()
            && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
        if (!same)
            ok = false;
        std::printf("%.0f Hz limiter call-size independence: %s\n",
                    rate, same ? "ok" : "bad");
    }
    return ok;
}

bool limiterStereoLinked()
{
    constexpr int kBlocks = 32;
    constexpr int kFrames = kBlocks * kBlock;
    EngineHost dry, wet;
    dry.setLimiter(false);
    dry.prepare(44100.0);
    wet.setLimiter(true);
    wet.prepare(44100.0);
    startLoudChord(dry);
    startLoudChord(wet);

    std::vector<float> dryL(static_cast<std::size_t>(kFrames));
    std::vector<float> dryR(static_cast<std::size_t>(kFrames));
    std::vector<float> wetL(static_cast<std::size_t>(kFrames));
    std::vector<float> wetR(static_cast<std::size_t>(kFrames));
    for (int b = 0; b < kBlocks; ++b) {
        dry.process(nullptr, nullptr, dryL.data() + b * kBlock, dryR.data() + b * kBlock,
                    kBlock, nullptr, 0);
        wet.process(nullptr, nullptr, wetL.data() + b * kBlock, wetR.data() + b * kBlock,
                    kBlock, nullptr, 0);
    }

    bool ok = true;
    bool bothChannels = false;
    bool limited = false;
    double worst = 0.0;
    const int lookahead = infekt::EngineHost::lookaheadFrames(44100.0);
    for (int i = lookahead; i < kFrames; ++i) {
        const float dl = dryL[static_cast<std::size_t>(i - lookahead)];
        const float dr = dryR[static_cast<std::size_t>(i - lookahead)];
        const float wl = wetL[static_cast<std::size_t>(i)];
        const float wr = wetR[static_cast<std::size_t>(i)];
        if (std::fabs(dl) > 1.0f || std::fabs(dr) > 1.0f)
            limited = true;
        if (std::fabs(dl) < 1.0e-3f || std::fabs(dr) < 1.0e-3f)
            continue;
        bothChannels = true;
        const double gainL = std::fabs(static_cast<double>(wl) / dl);
        const double gainR = std::fabs(static_cast<double>(wr) / dr);
        const double diff = std::fabs(gainL - gainR);
        worst = std::fmax(worst, diff);
        if (diff > 1.0e-4 || gainL > 1.00001 || gainR > 1.00001)
            ok = false;
    }
    if (!bothChannels || !limited)
        ok = false;
    std::printf("limiter stereo link worst gain diff %.2g\n", worst);
    return ok;
}

bool limiterToggleTransition()
{
    constexpr int kBlocks = 96;
    constexpr int kFrames = kBlocks * kBlock;
    EngineHost baseline, toggled;
    baseline.setLimiter(false);
    baseline.prepare(44100.0);
    toggled.setLimiter(false);
    toggled.prepare(44100.0);
    startLoudChord(baseline);
    startLoudChord(toggled);

    std::vector<float> baseL(static_cast<std::size_t>(kFrames));
    std::vector<float> baseR(static_cast<std::size_t>(kFrames));
    std::vector<float> outL(static_cast<std::size_t>(kFrames));
    std::vector<float> outR(static_cast<std::size_t>(kFrames));

    bool preExact = true;
    bool finite = true;
    bool bounded = true;
    bool postExact = true;
    float baselinePeak = 0.0f;
    for (int b = 0; b < kBlocks; ++b) {
        if (b == 32)
            toggled.setLimiter(true);
        if (b == 64)
            toggled.setLimiter(false);
        baseline.process(nullptr, nullptr, baseL.data() + b * kBlock,
                         baseR.data() + b * kBlock, kBlock, nullptr, 0);
        toggled.process(nullptr, nullptr, outL.data() + b * kBlock,
                        outR.data() + b * kBlock, kBlock, nullptr, 0);
        for (int i = 0; i < kBlock; ++i) {
            const int idx = b * kBlock + i;
            baselinePeak = std::fmax(baselinePeak,
                std::fmax(std::fabs(baseL[static_cast<std::size_t>(idx)]),
                          std::fabs(baseR[static_cast<std::size_t>(idx)])));
            if (!std::isfinite(outL[static_cast<std::size_t>(idx)])
                || !std::isfinite(outR[static_cast<std::size_t>(idx)]))
                finite = false;
            if (b < 32
                && (outL[static_cast<std::size_t>(idx)] != baseL[static_cast<std::size_t>(idx)]
                    || outR[static_cast<std::size_t>(idx)] != baseR[static_cast<std::size_t>(idx)]))
                preExact = false;
        }
    }
    for (int i = 0; i < kFrames; ++i) {
        if (std::fabs(outL[static_cast<std::size_t>(i)]) > baselinePeak + 1.0e-5f
            || std::fabs(outR[static_cast<std::size_t>(i)]) > baselinePeak + 1.0e-5f)
            bounded = false;
    }
    /* After the 5 ms crossfade back to off, the path is exact again. */
    for (int b = 66; b < kBlocks; ++b) {
        for (int i = 0; i < kBlock; ++i) {
            const int idx = b * kBlock + i;
            if (outL[static_cast<std::size_t>(idx)] != baseL[static_cast<std::size_t>(idx)]
                || outR[static_cast<std::size_t>(idx)] != baseR[static_cast<std::size_t>(idx)]) {
                if (postExact)
                    std::printf("toggle post-off difference at block %d frame %d\n", b, i);
                postExact = false;
            }
        }
    }
    const bool ok = preExact && finite && bounded && postExact && baselinePeak > 1.0f;
    std::printf("limiter toggle: pre %d finite %d bounded %d post %d dry peak %.3f\n",
                preExact, finite, bounded, postExact, baselinePeak);
    return ok;
}

bool hostTempoCallSizeIndependent()
{
    /* A clocked delay under host tempo: the engine's 1 s clock watchdog
     * must not drop the host clock after the first second, and the tempo
     * must apply to every 128-frame engine block even inside a larger host
     * call. Compare 128-frame calls against 512-frame calls beyond 1 s. */
    uint8_t patch[256];
    std::memcpy(patch, INIT_PATCH, 256);
    patch[112] = 1;    /* DELAY */
    patch[148] = 5;    /* CLOCK 1/4 */
    patch[144] = 57;   /* patch tempo 120 */
    patch[113] = 100;  /* SEND */
    patch[115] = 70;   /* FEEDBACK */
    patch[116] = 30;   /* RATE */
    patch[117] = 20;   /* DEPTH */
    patch[118] = 0;    /* SHAPE */
    patch[119] = 64;   /* COLOUR */

    constexpr int kBlocksTotal = 1280;   /* 163840 frames (~3.7 s), > 1 s */
    constexpr int kFramesTotal = kBlocksTotal * kBlock;
    std::vector<float> smallL(kFramesTotal), smallR(kFramesTotal);
    std::vector<float> bigL(kFramesTotal), bigR(kFramesTotal);
    std::vector<float> offL(kFramesTotal), offR(kFramesTotal);

    EngineHost small;
    small.prepare(44100.0);
    small.setPatch(patch);
    small.setHostTempo(150.0, true);
    small.midi(0x90, 60, 100);
    for (int off = 0; off < kFramesTotal; off += kBlock) {
        small.process(nullptr, nullptr, smallL.data() + off, smallR.data() + off,
                      kBlock, nullptr, 0);
    }

    EngineHost big;
    big.prepare(44100.0);
    big.setPatch(patch);
    big.setHostTempo(150.0, true);
    big.midi(0x90, 60, 100);
    float bl[512], br[512];
    for (int off = 0; off < kFramesTotal; off += 512) {
        const int n = std::min(512, kFramesTotal - off);
        big.process(nullptr, nullptr, bl, br, n, nullptr, 0);
        std::memcpy(bigL.data() + off, bl, static_cast<std::size_t>(n) * sizeof(float));
        std::memcpy(bigR.data() + off, br, static_cast<std::size_t>(n) * sizeof(float));
    }

    EngineHost off;
    off.prepare(44100.0);
    off.setPatch(patch);
    off.setHostTempo(150.0, false);
    off.midi(0x90, 60, 100);
    for (int at = 0; at < kFramesTotal; at += 512) {
        const int n = std::min(512, kFramesTotal - at);
        off.process(nullptr, nullptr, offL.data() + at, offR.data() + at, n, nullptr, 0);
    }

    const bool sameCalls = std::memcmp(smallL.data(), bigL.data(),
                                       static_cast<std::size_t>(kFramesTotal) * sizeof(float)) == 0
                        && std::memcmp(smallR.data(), bigR.data(),
                                       static_cast<std::size_t>(kFramesTotal) * sizeof(float)) == 0;
    const bool hostTempoMatters = std::memcmp(bigL.data(), offL.data(),
                                              static_cast<std::size_t>(kFramesTotal) * sizeof(float)) != 0;
    std::printf("host tempo call-size independence: %s, tempo audible: %s\n",
                sameCalls ? "ok" : "bad", hostTempoMatters ? "yes" : "no");
    return sameCalls && hostTempoMatters;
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
    ok &= hostTempoCallSizeIndependent();
    ok &= loudChordUnclippedAndMetered();
    ok &= hostRateMeterIncludesResamplerOvershoot();
    ok &= partVolumeDecoupled();
    ok &= loudChordLimitedAndMetered();
    ok &= hostRateLimitedIncludesResamplerOvershoot();
    ok &= limiterCallSizeIndependent();
    ok &= limiterStereoLinked();
    ok &= limiterToggleTransition();
    std::printf(ok ? "ok\n" : "mismatch\n");
    return ok ? 0 : 1;
}
