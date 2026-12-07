/* SPDX-License-Identifier: AGPL-3.0-only */
/* MIDI mapping and semantic parameter layer test. */
#include "plugin.h"
#include "engine_host.h"
#include "init_patch.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "pluginterfaces/base/ustring.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

bool setup(InfektProcessor& p)
{
    if (p.initialize(nullptr) != kResultOk)
        return false;
    ProcessSetup s{};
    s.processMode = kRealtime;
    s.symbolicSampleSize = kSample32;
    s.maxSamplesPerBlock = 128;
    s.sampleRate = 44100.0;
    p.setupProcessing(s);
    p.setActive(true);
    return true;
}

bool compareRender(InfektProcessor& p, infekt::EngineHost& ref, int note, int blocks)
{
    EventList events(8);
    Event on{};
    on.type = Event::kNoteOnEvent;
    on.noteOn.channel = 0;
    on.noteOn.pitch = static_cast<int16>(note);
    on.noteOn.velocity = 100.0f / 127.0f;
    events.addEvent(on);

    float pl[128], pr[128], rl[128], rr[128];
    for (int b = 0; b < blocks; ++b) {
        std::memset(pl, 0, sizeof pl);
        std::memset(pr, 0, sizeof pr);
        float* ch[2] = {pl, pr};
        AudioBusBuffers out{};
        out.numChannels = 2;
        out.channelBuffers32 = ch;
        ProcessData data{};
        data.symbolicSampleSize = kSample32;
        data.numSamples = 128;
        data.numOutputs = 1;
        data.outputs = &out;
        data.inputEvents = &events;
        if (p.process(data) != kResultOk)
            return false;
        events.clear();
        ref.process(nullptr, nullptr, rl, rr, 128, nullptr, 0);
        for (int i = 0; i < 128; ++i) {
            if (std::memcmp(&pl[i], &rl[i], sizeof(float)) != 0 ||
                std::memcmp(&pr[i], &rr[i], sizeof(float)) != 0) {
                std::fprintf(stderr, "mismatch at block %d frame %d\n", b, i);
                return false;
            }
        }
    }
    return true;
}

std::string textOf(String128& s)
{
    char buf[128] = {0};
    UString(s, -1).toAscii(buf, sizeof buf);
    return buf;
}

} // namespace

int main()
{
    InfektProcessor p;
    if (!setup(p))
        return 1;

    ParamID tag = 0;
    if (p.getMidiControllerAssignment(0, 0, kPitchBend, tag) != kResultTrue ||
        tag != 2000 + kPitchBend) {
        std::fprintf(stderr, "pitch bend mapping missing\n");
        return 1;
    }
    if (p.getMidiControllerAssignment(0, 0, kCtrlModWheel, tag) != kResultTrue ||
        tag != 2000 + kCtrlModWheel) {
        std::fprintf(stderr, "mod wheel mapping missing\n");
        return 1;
    }
    if (p.getMidiControllerAssignment(0, 0, static_cast<CtrlNumber>(121), tag) == kResultTrue) {
        std::fprintf(stderr, "unexpected CC 121 mapping\n");
        return 1;
    }

    Parameter* shapeParam = p.getParameterObject(17);
    Parameter* satParam = p.getParameterObject(49);
    Parameter* roomParam = p.getParameterObject(117);
    if (!shapeParam || !satParam || !roomParam ||
        textOf(shapeParam->getInfo().title) != "OSC 1 SHAPE" ||
        shapeParam->getInfo().stepCount != 127 ||
        satParam->getInfo().stepCount != 127 ||
        roomParam->getInfo().stepCount != 127 ||
        (satParam->getInfo().flags & ParameterInfo::kIsList) != 0) {
        std::fprintf(stderr, "semantic parameter metadata failed\n");
        return 1;
    }

    for (int b = 0; b < 256; ++b) {
        Parameter* param = p.getParameterObject(static_cast<ParamID>(b));
        if (!param || param->getInfo().stepCount != 127) {
            std::fprintf(stderr, "patch parameter %d is not raw 0..127\n", b);
            return 1;
        }
    }

    String128 shape, sat, room;
    p.getParamStringByValue(17, 64.0 / 127.0, shape);
    p.getParamStringByValue(49, 0.0, sat);
    p.getParamStringByValue(117, 69.0 / 127.0, room);
    if (textOf(shape) != "SAW" || textOf(sat) != "OFF" || textOf(room) != "RAW 69") {
        std::fprintf(stderr, "semantic formatting failed: '%s' '%s' '%s'\n",
                     textOf(shape).c_str(), textOf(sat).c_str(),
                     textOf(room).c_str());
        return 1;
    }
    String128 saw;
    UString(saw, 128).fromAscii("SAW");
    ParamValue parsed = 0.0;
    if (p.getParamValueByString(17, saw, parsed) != kResultOk ||
        parsed < 0.49 || parsed > 0.51) {
        std::fprintf(stderr, "semantic parsing failed: %.6f\n", parsed);
        return 1;
    }

    String128 rawRoom;
    UString(rawRoom, 128).fromAscii("RAW 69");
    const double expectedRawRoom = 69.0 / 127.0;
    if (p.getParamValueByString(117, rawRoom, parsed) != kResultOk ||
        std::fabs(parsed - expectedRawRoom) > 1.0e-9) {
        std::fprintf(stderr, "raw parsing failed: %.6f\n", parsed);
        return 1;
    }

    /* UNISON's displayed value is raw + 1, with OFF for raw 0. */
    String128 uni2, uniOff, uni12;
    p.getParamStringByValue(97, 1.0 / 127.0, uni2);
    if (textOf(uni2) != "2" ||
        p.getParamValueByString(97, uni2, parsed) != kResultOk ||
        std::fabs(parsed - 1.0 / 127.0) > 1.0e-9) {
        std::fprintf(stderr, "unison numeric round-trip failed: '%s' %.6f\n",
                     textOf(uni2).c_str(), parsed);
        return 1;
    }
    UString(uniOff, 128).fromAscii("OFF");
    if (p.getParamValueByString(97, uniOff, parsed) != kResultOk ||
        std::fabs(parsed) > 1.0e-9) {
        std::fprintf(stderr, "unison OFF parsing failed: %.6f\n", parsed);
        return 1;
    }
    UString(uni12, 128).fromAscii("12");
    if (p.getParamValueByString(97, uni12, parsed) != kResultOk ||
        std::fabs(parsed - 11.0 / 127.0) > 1.0e-9) {
        std::fprintf(stderr, "unison 12 parsing failed: %.6f\n", parsed);
        return 1;
    }

    /* Pitch bend through the MIDI parameter must equal an EngineHost pitch bend. */
    p.setParamNormalized(2000 + kPitchBend, 1.0);
    infekt::EngineHost ref;
    ref.prepare(44100.0);
    ref.setPatch(INIT_PATCH);
    ref.midi(0xE0, 0x7F, 0x7F);
    ref.midi(0x90, 60, 100);
    if (!compareRender(p, ref, 60, 64))
        return 1;

    p.setActive(false);
    p.terminate();

    /* A second pair for CC 74 (identity map: patch byte 74). */
    InfektProcessor p2;
    if (!setup(p2))
        return 1;
    p2.setParamNormalized(2000 + 74, 1.0);
    infekt::EngineHost ref2;
    ref2.prepare(44100.0);
    ref2.setPatch(INIT_PATCH);
    ref2.midi(0xB0, 74, 127);
    ref2.midi(0x90, 60, 100);
    if (!compareRender(p2, ref2, 60, 64))
        return 1;
    p2.setActive(false);
    p2.terminate();

    std::printf("ok\n");
    return 0;
}
