/* SPDX-License-Identifier: AGPL-3.0-only */
/* Plugin-level factory/init patch loading: A001 renders exactly like an
 * EngineHost loaded with the same extension. */
#include "plugin.h"
#include "engine_host.h"
#include "init_patch.h"
#include "public.sdk/source/vst/hosting/eventlist.h"

#include <cstdio>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

bool setup(InfektProcessor& p)
{
    if (p.initialize(nullptr) != kResultOk)
        return false;
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = 128;
    setup.sampleRate = 44100.0;
    p.setupProcessing(setup);
    p.setActive(true);
    return true;
}

bool sameSound(const infekt::Patch& a, const infekt::Patch& b)
{
    return a == b;
}

} // namespace

int main()
{
    InfektProcessor proc;
    if (!setup(proc))
        return 1;

    infekt::Patch initial;
    proc.getCurrentPatch(initial);
    if (std::memcmp(initial.bytes.data(), INIT_PATCH, 256) != 0
        || !initial.isDefaultExtension()) {
        std::fprintf(stderr, "fresh plugin does not start on Init Saw\n");
        return 1;
    }

    if (!proc.loadFactoryPatch(0, 0)) {
        std::fprintf(stderr, "loadFactoryPatch(A001) failed\n");
        return 1;
    }

    const auto& a001 = proc.factoryBank().bank(0).slots[0];
    infekt::Patch current;
    proc.getCurrentPatch(current);
    if (!sameSound(current, a001) || !current.hasExtension) {
        std::fprintf(stderr, "A001 did not load into the current patch\n");
        return 1;
    }

    if (proc.loadFactoryPatch(0, 128) || proc.loadFactoryPatch(2, 0)
        || proc.loadFactoryPatch(0, -1)) {
        std::fprintf(stderr, "invalid factory slot was accepted\n");
        return 1;
    }

    infekt::EngineHost ref;
    ref.prepare(44100.0);
    ref.setPatch(a001.bytes.data());
    ref.setShimmer(a001.shim.data(), a001.wGlide);
    ref.setShimRoutes(a001.routes.data());
    ref.midi(0x90, 60, 100);

    EventList events(16);
    Event on{};
    on.type = Event::kNoteOnEvent;
    on.noteOn.channel = 0;
    on.noteOn.pitch = 60;
    on.noteOn.velocity = 100.0f / 127.0f;
    events.addEvent(on);

    bool ok = true;
    float pl[128], pr[128], rl[128], rr[128];
    for (int block = 0; block < 64; ++block) {
        std::memset(pl, 0, sizeof pl);
        std::memset(pr, 0, sizeof pr);
        float* channels[2] = {pl, pr};
        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = channels;
        ProcessData data{};
        data.symbolicSampleSize = kSample32;
        data.numSamples = 128;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputEvents = &events;
        if (proc.process(data) != kResultOk)
            return 1;
        events.clear();

        ref.process(nullptr, nullptr, rl, rr, 128, nullptr, 0);
        for (int i = 0; i < 128; ++i) {
            if (std::memcmp(&pl[i], &rl[i], sizeof(float)) != 0
                || std::memcmp(&pr[i], &rr[i], sizeof(float)) != 0) {
                if (ok)
                    std::fprintf(stderr, "difference at block %d frame %d\n", block, i);
                ok = false;
            }
        }
    }

    if (!proc.loadInitPatch()) {
        std::fprintf(stderr, "loadInitPatch failed\n");
        return 1;
    }
    proc.getCurrentPatch(current);
    if (std::memcmp(current.bytes.data(), INIT_PATCH, 256) != 0
        || !current.isDefaultExtension()) {
        std::fprintf(stderr, "Init Saw did not load exactly\n");
        return 1;
    }

    proc.setActive(false);
    proc.terminate();

    std::printf(ok ? "ok\n" : "mismatch\n");
    return ok ? 0 : 1;
}
