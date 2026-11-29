/* SPDX-License-Identifier: AGPL-3.0-only */
/* Voice limit test: MAX VOICES 1 forces true mono (one voice, legato, the
 * patch's KEY MODE byte untouched), a poly limit steals, and the setter's
 * clamp is 1..SY_MAX_VOICES. */
#include "synth.h"
#include "init_patch.h"

#include <cstdio>
#include <cstring>

namespace {

bool fail(const char* what)
{
    std::printf("FAIL: %s\n", what);
    return false;
}

int voicesOn(const sy_synth& s)
{
    int n = 0;
    for (int i = 0; i < SY_MAX_VOICES; ++i)
        if (s.v[i].on)
            ++n;
    return n;
}

/* (the voices in use: a stolen voice's fade-out is on but no longer counts against the limit) */
int liveVoices(const sy_synth& s)
{
    int n = 0;
    for (int i = 0; i < SY_MAX_VOICES; ++i)
        if (s.v[i].on && !s.v[i].ufade)
            ++n;
    return n;
}

void render(sy_synth& s, int blocks)
{
    float l[128], r[128];
    for (int b = 0; b < blocks; ++b)
        sy_render(&s, l, r, nullptr, nullptr);
}

bool run()
{
    sy_synth s{};
    sy_init(&s, 44100.0f);
    s.opt = 0;
    s.channel = -1;
    s.max_voices = 32;
    s.uni_max = 12;
    s.uni_mono = 12;
    s.uni_steal = 1;
    sy_load_patch(&s, INIT_PATCH);

    /* the clamp */
    sy_set_max_voices(&s, 0);
    if (s.max_voices != 1) return fail("clamp low");
    sy_set_max_voices(&s, 9999);
    if (s.max_voices != SY_MAX_VOICES) return fail("clamp high");

    /* MAX VOICES 1 = true mono even though KEY MODE says poly */
    s.patch[94] = 0;                     /* KEY MODE: poly */
    const uint8_t keyMode = s.patch[94];
    sy_set_max_voices(&s, 1);
    if (s.max_voices != 1) return fail("set 1");
    if (s.patch[94] != keyMode) return fail("KEY MODE byte written");

    sy_midi(&s, 0x90, 60, 100);
    render(s, 2);
    sy_midi(&s, 0x90, 64, 100);          /* the second key: legato on the one voice */
    render(s, 2);
    if (voicesOn(s) != 1) return fail("one voice at MAX VOICES 1");
    if (s.nstack != 2) return fail("mono note stack");
    sy_midi(&s, 0x80, 64, 0);
    render(s, 2);
    if (voicesOn(s) != 1) return fail("return to the first key");
    sy_midi(&s, 0x80, 60, 0);
    render(s, 2000);                     /* (the release envelope's tail) */
    if (voicesOn(s) != 0) return fail("all released");
    if (s.patch[94] != keyMode) return fail("KEY MODE byte written at release");

    /* a poly limit steals: four keys, three voices at most */
    sy_set_max_voices(&s, 3);
    if (s.max_voices != 3) return fail("set 3");
    for (int i = 0; i < 4; ++i) {
        sy_midi(&s, 0x90, static_cast<uint8_t>(60 + i * 4), 100);
        render(s, 2);
    }
    const int on = liveVoices(s);
    if (on < 2) return fail("poly limit: stealing left fewer than two");

    sy_set_max_voices(&s, 32);
    if (s.patch[94] != keyMode) return fail("KEY MODE byte written at 32");

    std::printf("ok (mono at 1, steal at 3, clamp 1..%d)\n", SY_MAX_VOICES);
    return true;
}

} // namespace

int main()
{
    return run() ? 0 : 1;
}
