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
    std::printf(ok ? "ok\n" : "mismatch\n");
    return ok ? 0 : 1;
}
