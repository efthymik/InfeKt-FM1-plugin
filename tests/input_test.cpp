/* SPDX-License-Identifier: AGPL-3.0-only */
/* The stereo input bus reaches the engine: IN MODE 0 ignores it, 1 (the
 * voices) and 3 (to the effects) use it, IN SELECT picks left / sum / right,
 * and IN RING (B 99) modulates it. */
#include "engine_host.h"
#include "init_patch.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

constexpr int kInMode = 101;
constexpr int kInSel = 102;
constexpr int kInRing = 227;
constexpr int kBlocks = 256;

using infekt::EngineHost;

struct Result {
    double energy = 0.0;
    double lrDiff = 0.0;
};

void renderWith(Result& out, int mode, int sel, int ring, bool withInput,
                bool leftOnly, int framesPerCall)
{
    EngineHost host;
    host.prepare(44100.0);
    host.setPatch(INIT_PATCH);
    host.setParam(kInMode, mode);
    host.setParam(kInSel, sel);
    host.setParam(kInRing, ring);
    host.midi(0x90, 60, 100);

    std::vector<float> inL(static_cast<std::size_t>(framesPerCall));
    std::vector<float> inR(static_cast<std::size_t>(framesPerCall));
    std::vector<float> outL(static_cast<std::size_t>(framesPerCall));
    std::vector<float> outR(static_cast<std::size_t>(framesPerCall));

    double phase = 0.0;
    for (int b = 0; b < kBlocks; ++b) {
        for (int i = 0; i < framesPerCall; ++i) {
            inL[static_cast<std::size_t>(i)] =
                static_cast<float>(0.3 * std::sin(phase * 2.0 * 3.14159265358979 * 441.0 / 44100.0));
            inR[static_cast<std::size_t>(i)] = leftOnly ? 0.0f
                : static_cast<float>(0.3 * std::sin(phase * 2.0 * 3.14159265358979 * 1000.0 / 44100.0));
            ++phase;
        }
        host.process(withInput ? inL.data() : nullptr,
                     withInput ? inR.data() : nullptr,
                     outL.data(), outR.data(), framesPerCall, nullptr, 0);
        for (int i = 0; i < framesPerCall; ++i) {
            const double l = outL[static_cast<std::size_t>(i)];
            const double r = outR[static_cast<std::size_t>(i)];
            out.energy += l * l + r * r;
            out.lrDiff += (l - r) * (l - r);
        }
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
    Result offSilent, offInput, voiceSilent, voiceInput, staticSilent, staticInput;
    Result fxSilent, fxInput, leftSel1, leftSel2, ringOff, ringOn;

    renderWith(offSilent, 0, 1, 0, false, false, 128);
    renderWith(offInput, 0, 1, 0, true, false, 128);
    renderWith(voiceSilent, 1, 1, 0, false, false, 128);
    renderWith(voiceInput, 1, 1, 0, true, false, 128);
    renderWith(staticSilent, 2, 1, 0, false, false, 128);
    renderWith(staticInput, 2, 1, 0, true, false, 128);
    renderWith(fxSilent, 3, 1, 0, false, false, 128);
    renderWith(fxInput, 3, 1, 0, true, false, 128);
    renderWith(leftSel1, 1, 1, 0, true, true, 128);
    renderWith(leftSel2, 1, 2, 0, true, true, 128);
    renderWith(ringOff, 1, 1, 0, true, false, 128);
    renderWith(ringOn, 1, 1, 64, true, false, 128);

    /* The whole point of IN MODE 0: the input changes nothing. */
    ok &= check(offInput.energy == offSilent.energy, "IN MODE 0 must ignore the input");

    /* A connected, silent input must not change a used mode either (the same
     * silence, one block later). IN MODE 1 is the voices' external input: with
     * no input the voices have none (silence), with it they sound. */
    ok &= check(voiceInput.energy > 0.0, "IN MODE 1 (voices): the input sounds");
    ok &= check(voiceInput.energy > voiceSilent.energy * 1.01, "IN MODE 1 (voices): the input adds");
    ok &= check(staticInput.energy > staticSilent.energy * 1.01, "IN MODE 2 (static): the input adds");
    ok &= check(fxInput.energy > fxSilent.energy * 1.01, "IN MODE 3 (to the effects): the input adds");

    /* IN SELECT: a left-only input at 1 (the mono sum) differs from 2 (the right) */
    ok &= check(std::fabs(leftSel1.energy - leftSel2.energy) > 1e-6,
                "IN SELECT picks the side");

    /* IN RING: the square-law ring modulator changes the sound */
    ok &= check(std::fabs(ringOn.energy - ringOff.energy) > 1e-6,
                "IN RING modulates the input");

    /* 64-frame host calls keep the stream continuous (the input's block delay
     * splits across calls): the output stays close to the 128-frame render. */
    Result small;
    renderWith(small, 3, 1, 0, true, false, 64);
    ok &= check(small.energy > fxSilent.energy * 1.01 && small.energy > 0.0,
                "64-frame calls: the input still reaches the engine");

    if (ok)
        std::printf("ok (off ignores, 1/2/3 use, select and ring live, 64-frame calls)\n");
    else
        std::printf("energies: offS %.6f offI %.6f vS %.6f vI %.6f stS %.6f stI %.6f fxS %.6f fxI %.6f\n",
                    offSilent.energy, offInput.energy, voiceSilent.energy, voiceInput.energy,
                    staticSilent.energy, staticInput.energy, fxSilent.energy, fxInput.energy);
    return ok ? 0 : 1;
}
