/* SPDX-License-Identifier: AGPL-3.0-only */
/* Every MIDI event of a host call reaches the engine, wherever its offset
 * falls (an event after the call's last 128-frame render used to be dropped),
 * and a controller the engine writes into a patch byte is mirrored into the
 * host's patch bytes. */
#include "engine_host.h"
#include "init_patch.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using infekt::EngineHost;
using infekt::MidiEvent;

/* One note-on at noteOffset in the first call, then silence in. */
double energyAfterNote(int framesPerCall, int noteOffset, int calls)
{
    EngineHost host;
    host.prepare(44100.0);
    host.setPatch(INIT_PATCH);

    std::vector<float> l(static_cast<std::size_t>(framesPerCall));
    std::vector<float> r(static_cast<std::size_t>(framesPerCall));
    MidiEvent on;
    on.sampleOffset = noteOffset;
    on.status = 0x90;
    on.d1 = 60;
    on.d2 = 100;

    double energy = 0.0;
    for (int c = 0; c < calls; ++c) {
        host.process(nullptr, nullptr, l.data(), r.data(), framesPerCall,
                     c == 0 ? &on : nullptr, c == 0 ? 1 : 0);
        for (int i = 0; i < framesPerCall; ++i)
            energy += static_cast<double>(l[static_cast<std::size_t>(i)]) * l[static_cast<std::size_t>(i)]
                    + static_cast<double>(r[static_cast<std::size_t>(i)]) * r[static_cast<std::size_t>(i)];
    }
    return energy;
}

bool check(bool ok, const char* what)
{
    if (!ok)
        std::printf("FAIL: %s\n", what);
    return ok;
}

/* More than SY_EVQ events before the first render: the note-off at the end
 * must still reach the engine, not be dropped with the burst. */
bool noteOffAfterBurstIsApplied()
{
    infekt::EngineHost host;
    host.prepare(44100.0);

    uint8_t patch[256];
    std::memcpy(patch, INIT_PATCH, sizeof patch);
    patch[61] = 127;   /* AE_S: hold the note */
    patch[63] = 0;     /* AE_R: release at once */
    patch[112] = 0;    /* no delay/reverb tail */
    patch[113] = 0;
    host.setPatch(patch);

    std::vector<MidiEvent> events;
    MidiEvent e{};
    e.status = 0x90; e.d1 = 60; e.d2 = 100;
    events.push_back(e);
    for (int i = 0; i < 80; ++i) {
        e.status = 0xB0; e.d1 = 1; e.d2 = 0;   /* mod wheel: no patch byte */
        events.push_back(e);
    }
    e.status = 0x80; e.d1 = 60; e.d2 = 0;
    events.push_back(e);

    float l[128], r[128];
    host.process(nullptr, nullptr, l, r, 128, events.data(), static_cast<int>(events.size()));

    double tail = 0.0;
    for (int b = 0; b < 16; ++b) {
        host.process(nullptr, nullptr, l, r, 128, nullptr, 0);
        if (b >= 8)
            for (int i = 0; i < 128; ++i)
                tail += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
    }
    return tail < 1.0e-9;
}

} // namespace

int main()
{
    bool ok = true;

    ok &= check(energyAfterNote(128, 0, 64) > 0.0, "a note at offset 0 sounds");
    ok &= check(energyAfterNote(128, 100, 64) > 0.0, "a note at offset 100 of a 128-frame call sounds");
    ok &= check(energyAfterNote(512, 450, 16) > 0.0, "a note at offset 450 of a 512-frame call sounds");
    ok &= check(energyAfterNote(37, 30, 256) > 0.0, "a note at offset 30 of a 37-frame call sounds");
    ok &= check(noteOffAfterBurstIsApplied(), "a note-off after a queue-filling burst is applied");

    /* A controller 0..119 is a patch byte: process() mirrors it. */
    {
        EngineHost host;
        host.prepare(44100.0);
        host.setPatch(INIT_PATCH);
        float l[128], r[128];
        MidiEvent cc[4];
        cc[0].sampleOffset = 5;   cc[0].status = 0xB0; cc[0].d1 = 40; cc[0].d2 = 10;   /* cutoff 1 */
        cc[1].sampleOffset = 120; cc[1].status = 0xB3; cc[1].d1 = 42; cc[1].d2 = 99;   /* reso 1, channel 4 */
        cc[2].sampleOffset = 121; cc[2].status = 0xB0; cc[2].d1 = 1;  cc[2].d2 = 77;   /* the mod wheel: no byte */
        cc[3].sampleOffset = 122; cc[3].status = 0xB0; cc[3].d1 = 7;  cc[3].d2 = 0;    /* PART VOL: ignored */
        const uint32_t before = host.controllerEdits();
        host.process(nullptr, nullptr, l, r, 128, cc, 4);
        uint8_t bytes[256];
        host.getPatch(bytes);
        ok &= check(bytes[40] == 10, "CC 40 mirrored into byte 40");
        ok &= check(bytes[42] == 99, "CC 42 mirrored into byte 42");
        ok &= check(bytes[1] == INIT_PATCH[1], "the mod wheel does not write byte 1");
        ok &= check(bytes[7] == INIT_PATCH[7], "CC 7 does not write opaque byte 7");
        ok &= check(host.controllerEdits() - before == 2, "two controller edits counted");
    }

    if (ok)
        std::printf("ok (events at any offset reach the engine; controllers mirrored)\n");
    return ok ? 0 : 1;
}
