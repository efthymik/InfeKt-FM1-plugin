/* SPDX-License-Identifier: AGPL-3.0-only */
/* Every MIDI event of a host call reaches the engine, wherever its offset
 * falls (an event after the call's last 128-frame render used to be dropped),
 * and a controller the engine writes into a patch byte is mirrored into the
 * host's patch bytes. */
#include "engine_host.h"
#include "init_patch.h"

#include <cstdio>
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

} // namespace

int main()
{
    bool ok = true;

    ok &= check(energyAfterNote(128, 0, 64) > 0.0, "a note at offset 0 sounds");
    ok &= check(energyAfterNote(128, 100, 64) > 0.0, "a note at offset 100 of a 128-frame call sounds");
    ok &= check(energyAfterNote(512, 450, 16) > 0.0, "a note at offset 450 of a 512-frame call sounds");
    ok &= check(energyAfterNote(37, 30, 256) > 0.0, "a note at offset 30 of a 37-frame call sounds");

    /* A controller 0..119 is a patch byte: process() mirrors it. */
    {
        EngineHost host;
        host.prepare(44100.0);
        host.setPatch(INIT_PATCH);
        float l[128], r[128];
        MidiEvent cc[3];
        cc[0].sampleOffset = 5;   cc[0].status = 0xB0; cc[0].d1 = 40; cc[0].d2 = 10;   /* cutoff 1 */
        cc[1].sampleOffset = 120; cc[1].status = 0xB3; cc[1].d1 = 42; cc[1].d2 = 99;   /* reso 1, channel 4 */
        cc[2].sampleOffset = 121; cc[2].status = 0xB0; cc[2].d1 = 1;  cc[2].d2 = 77;   /* the mod wheel: no byte */
        const uint32_t before = host.controllerEdits();
        host.process(nullptr, nullptr, l, r, 128, cc, 3);
        uint8_t bytes[256];
        host.getPatch(bytes);
        ok &= check(bytes[40] == 10, "CC 40 mirrored into byte 40");
        ok &= check(bytes[42] == 99, "CC 42 mirrored into byte 42");
        ok &= check(bytes[1] == INIT_PATCH[1], "the mod wheel does not write byte 1");
        ok &= check(host.controllerEdits() - before == 2, "two controller edits counted");
    }

    if (ok)
        std::printf("ok (events at any offset reach the engine; controllers mirrored)\n");
    return ok ? 0 : 1;
}
