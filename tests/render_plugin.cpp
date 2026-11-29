/* SPDX-License-Identifier: AGPL-3.0-only */
/* Direct plugin-class smoke test: no VST3 host. Renders notes through two plugin
 * instances and checks that both produce signal without sharing state. */
#include "plugin.h"
#include "public.sdk/source/vst/hosting/eventlist.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

struct RunResult {
    double energy = 0.0;
    double first = 0.0;
    double last = 0.0;
};

bool setupProcessor(InfektProcessor& proc)
{
    if (proc.initialize(nullptr) != kResultOk) {
        std::fprintf(stderr, "initialize failed\n");
        return false;
    }
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = 512;
    setup.sampleRate = 44100.0;
    proc.setupProcessing(setup);
    proc.setActive(true);
    return true;
}

RunResult renderNote(InfektProcessor& proc, int note, int blocks)
{
    EventList events(64);
    Event on{};
    on.type = Event::kNoteOnEvent;
    on.sampleOffset = 0;
    on.noteOn.channel = 0;
    on.noteOn.pitch = static_cast<int16>(note);
    on.noteOn.velocity = 0.8f;
    events.addEvent(on);

    RunResult result;
    float l[512], r[512];
    float* chans[2] = {l, r};

    for (int b = 0; b < blocks; ++b) {
        std::memset(l, 0, sizeof l);
        std::memset(r, 0, sizeof r);

        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = chans;
        out.silenceFlags = 0;

        ProcessData data{};
        data.symbolicSampleSize = kSample32;
        data.numSamples = 512;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputEvents = &events;

        if (proc.process(data) != kResultOk) {
            std::fprintf(stderr, "process failed\n");
            break;
        }

        for (int i = 0; i < 512; ++i) {
            const double x = static_cast<double>(l[i]) + static_cast<double>(r[i]);
            result.energy += x * x;
            if (b == 0 && i == 0)
                result.first = x;
            result.last = x;
        }

        events.clear();
    }

    return result;
}

} // namespace

int main()
{
    InfektProcessor pa, pb;
    if (!setupProcessor(pa) || !setupProcessor(pb))
        return 1;

    const RunResult a = renderNote(pa, 60, 128);
    const RunResult b = renderNote(pb, 67, 128);

    pa.setActive(false); pa.terminate();
    pb.setActive(false); pb.terminate();

    std::printf("a energy %.12g first %.12g last %.12g\n", a.energy, a.first, a.last);
    std::printf("b energy %.12g first %.12g last %.12g\n", b.energy, b.first, b.last);

    if (!(a.energy > 0.0) || !(b.energy > 0.0)) {
        std::fprintf(stderr, "no signal\n");
        return 1;
    }
    if (a.energy == b.energy) {
        std::fprintf(stderr, "instances appear to share state\n");
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
