/* SPDX-License-Identifier: AGPL-3.0-only */
/* VST3 state round-trip test. */
#include "plugin.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/utility/memoryibstream.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

struct Result {
    double energy = 0.0;
    double hash = 0.0;
};

void setup(InfektProcessor& p)
{
    p.initialize(nullptr);
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = 512;
    setup.sampleRate = 44100.0;
    p.setupProcessing(setup);
    p.setActive(true);
}

Result render(InfektProcessor& p, int note)
{
    EventList events(16);
    Event on{};
    on.type = Event::kNoteOnEvent;
    on.noteOn.channel = 0;
    on.noteOn.pitch = static_cast<int16>(note);
    on.noteOn.velocity = 0.8f;
    events.addEvent(on);

    Result r;
    float l[512], rr[512];
    float* chans[2] = {l, rr};

    for (int b = 0; b < 32; ++b) {
        std::memset(l, 0, sizeof l);
        std::memset(rr, 0, sizeof rr);
        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = chans;
        ProcessData data{};
        data.symbolicSampleSize = kSample32;
        data.numSamples = 512;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputEvents = &events;

        if (p.process(data) != kResultOk)
            break;
        for (int i = 0; i < 512; ++i) {
            r.energy += static_cast<double>(l[i]) * l[i] + static_cast<double>(rr[i]) * rr[i];
            r.hash += (i + 1) * (static_cast<double>(l[i]) + 2.0 * rr[i]) + b;
        }
        events.clear();
    }
    return r;
}

} // namespace

int main()
{
    InfektProcessor a;
    setup(a);
    a.setParamNormalized(40, 100.0 / 127.0);

    ResizableMemoryIBStream state;
    if (a.getState(&state) != kResultOk) {
        std::fprintf(stderr, "getState failed\n");
        return 1;
    }
    state.rewind();

    InfektProcessor b;
    setup(b);
    if (b.setState(&state) != kResultOk) {
        std::fprintf(stderr, "setState failed\n");
        return 1;
    }

    const double cutoff = b.getParamNormalized(40);
    const Result ra = render(a, 60);
    const Result rb = render(b, 60);

    std::printf("cutoff %.9f (expected %.9f)\n", cutoff, 100.0 / 127.0);
    std::printf("a energy %.12g hash %.12g\n", ra.energy, ra.hash);
    std::printf("b energy %.12g hash %.12g\n", rb.energy, rb.hash);

    /* Held reverb decay reports an unbounded tail. */
    a.setParamNormalized(116, 1.0);
    if (a.getTailSamples() != kInfiniteTail) {
        std::fprintf(stderr, "held reverb decay did not report an infinite tail\n");
        return 1;
    }
    a.setParamNormalized(116, 16.0 / 127.0);
    if (a.getTailSamples() != 441000) {
        std::fprintf(stderr, "finite reverb decay did not report a 10 s tail\n");
        return 1;
    }

    /* Non-finite host parameter values and a null text buffer are handled. */
    a.setParamNormalized(40, std::numeric_limits<double>::quiet_NaN());
    a.setParamNormalized(40, std::numeric_limits<double>::infinity());
    if (a.getParamStringByValue(40, 0.5, nullptr) != kResultFalse) {
        std::fprintf(stderr, "null parameter string was not rejected\n");
        return 1;
    }
    a.setParamNormalized(40, 100.0 / 127.0);

    /* Bypassed and unprepared output is marked silent on both channels. */
    {
        float left[128], right[128];
        float* chans[2] = {left, right};
        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = chans;
        ProcessData data{};
        data.symbolicSampleSize = kSample32;
        data.numSamples = 128;
        data.numOutputs = 1;
        data.outputs = &out;

        a.setParamNormalized(1000, 1.0);
        if (a.process(data) != kResultOk || data.outputs[0].silenceFlags != 3u) {
            std::fprintf(stderr, "bypassed output is not marked silent\n");
            return 1;
        }
        a.setParamNormalized(1000, 0.0);

        InfektProcessor unprepared;
        if (unprepared.process(data) != kResultOk || data.outputs[0].silenceFlags != 3u) {
            std::fprintf(stderr, "unprepared output is not marked silent\n");
            return 1;
        }

        /* A host that hands null buffers must not crash the plugin. */
        AudioBusBuffers nullOut{};
        nullOut.numChannels = 2;
        nullOut.channelBuffers32 = nullptr;
        ProcessData nullData{};
        nullData.symbolicSampleSize = kSample32;
        nullData.numSamples = 128;
        nullData.numOutputs = 1;
        nullData.outputs = &nullOut;
        if (a.process(nullData) != kResultOk) {
            std::fprintf(stderr, "null output buffers failed\n");
            return 1;
        }

        AudioBusBuffers nullIn{};
        nullIn.numChannels = 2;
        nullIn.channelBuffers32 = nullptr;
        nullData.outputs = &out;
        nullData.numInputs = 1;
        nullData.inputs = &nullIn;
        if (a.process(nullData) != kResultOk) {
            std::fprintf(stderr, "null input buffers failed\n");
            return 1;
        }

        nullData.inputs = nullptr;
        nullData.numInputs = 0;
        nullData.outputs = nullptr;
        if (a.process(nullData) != kResultOk) {
            std::fprintf(stderr, "null output bus failed\n");
            return 1;
        }
    }

    a.setActive(false);
    a.terminate();
    b.setActive(false);
    b.terminate();

    if (std::fabs(cutoff - 100.0 / 127.0) > 1e-6) {
        std::fprintf(stderr, "state did not restore the parameter\n");
        return 1;
    }
    if (ra.energy != rb.energy || ra.hash != rb.hash) {
        std::fprintf(stderr, "state did not restore the render\n");
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
