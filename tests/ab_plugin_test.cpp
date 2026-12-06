/* SPDX-License-Identifier: AGPL-3.0-only */
/* Compare the VST3 process path against the engine host path, sample for sample. */
#include "plugin.h"
#include "engine_host.h"
#include "init_patch.h"
#include "public.sdk/source/vst/hosting/eventlist.h"

#include <cstdio>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

int main()
{
    InfektProcessor proc;
    if (proc.initialize(nullptr) != kResultOk)
        return 1;
    ProcessSetup setup{};
    setup.processMode = kRealtime;
    setup.symbolicSampleSize = kSample32;
    setup.maxSamplesPerBlock = 128;
    setup.sampleRate = 44100.0;
    proc.setupProcessing(setup);
    proc.setActive(true);
    proc.setParamNormalized(405, 1.0);   /* Host BPM Sync (kHostBpmId) */

    infekt::EngineHost ref;
    ref.prepare(44100.0);
    ref.setPatch(INIT_PATCH);
    ref.setHostTempo(120.0, true);
    ref.midi(0x90, 60, 100);

    ProcessContext context{};
    context.state = ProcessContext::kPlaying | ProcessContext::kTempoValid;
    context.tempo = 120.0;

    EventList events(16);
    Event on{};
    on.type = Event::kNoteOnEvent;
    on.noteOn.channel = 0;
    on.noteOn.pitch = 60;
    on.noteOn.velocity = 100.0f / 127.0f;
    events.addEvent(on);

    bool ok = true;
    float pl[128], pr[128], rl[128], rr[128];
    for (int b = 0; b < 128; ++b) {
        if (b == 64) {
            context.tempo = 90.0;
            ref.setHostTempo(90.0, true);
        }
        std::memset(pl, 0, sizeof pl);
        std::memset(pr, 0, sizeof pr);
        float* chans[2] = {pl, pr};
        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = chans;
        ProcessData data{};
        data.symbolicSampleSize = kSample32;
        data.numSamples = 128;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputEvents = &events;
        data.processContext = &context;
        if (proc.process(data) != kResultOk)
            return 1;
        events.clear();

        ref.process(nullptr, nullptr, rl, rr, 128, nullptr, 0);

        for (int i = 0; i < 128; ++i) {
            if (std::memcmp(&pl[i], &rl[i], sizeof(float)) != 0 ||
                std::memcmp(&pr[i], &rr[i], sizeof(float)) != 0) {
                if (ok)
                    std::fprintf(stderr, "first difference at block %d frame %d\n", b, i);
                ok = false;
            }
        }
    }

    proc.setActive(false);
    proc.terminate();

    std::printf(ok ? "ok\n" : "mismatch\n");
    return ok ? 0 : 1;
}
