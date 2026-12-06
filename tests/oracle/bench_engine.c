/* SPDX-License-Identifier: AGPL-3.0-only */
/* A small CPU benchmark for the plugin engine, the 1.19.5 baseline and the
 * upstream 1.26 engine.  Build with -DBENCH_BASELINE for the pre-port plugin
 * engine, -DBENCH_UPSTREAM for the upstream 1.26 sources; the default is the
 * final plugin engine. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "synth.h"

static sy_synth S;

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

int main(int argc, char **argv)
{
    const char *patch = argc > 1 ? argv[1] : 0;
    const int blocks = argc > 2 ? atoi(argv[2]) : 2000;
    const int note = argc > 3 ? atoi(argv[3]) : 1;
    const double bpm = argc > 4 ? atof(argv[4]) : 120.0;
    uint8_t p[256];
    float l[SY_BLOCK], r[SY_BLOCK];
    double t0, t1;
    int b;
    FILE *f;

    if (!patch) {
        fprintf(stderr, "usage: %s PATCH BLOCKS NOTE BPM\n", argv[0]);
        return 2;
    }
    f = fopen(patch, "rb");
    if (!f || fread(p, 1, sizeof p, f) != sizeof p) {
        fprintf(stderr, "patch unreadable\n");
        return 2;
    }
    fclose(f);

    sy_init(&S, 44100.0f);
    S.opt = 0;
    S.channel = -1;
#ifdef BENCH_UPSTREAM
    S.max_voices = 32;
#else
    sy_set_max_voices(&S, 32);
#endif
#ifdef SY_UNI_CAP
    S.uni_max = 12;
    S.uni_mono = 12;
    S.uni_auto = 0;
    S.uni_steal = 1;
#endif
#if defined(SY_OSC_CLEAN) && SY_OSC_CLEAN
    S.osc_clean = 0.0f;
#endif
    S.flt_sm = 0;
    {
        const uint8_t shim[8] = {0, 0, 100, 64, 0, 0, 0, 57};
#ifdef BENCH_UPSTREAM
        hyb_rv_set_full(0);
        hyb_rv_shim(shim);
        sy_xclk_ul = 1;
#else
        hyb_rv_set_full(&S, 0);
        hyb_rv_shim(&S, shim);
#endif
    }
    sy_load_patch(&S, p);
    if (note)
        sy_midi(&S, 0x90, 60, 100);

    t0 = now();
    for (b = 0; b < blocks; b++) {
        const float tick = (float)(44100.0 * 60.0 / (24.0 * bpm));
        S.xclk_on = 1;
        S.xclk_per = tick;
        S.xclk_arp = tick;
#if !defined(BENCH_BASELINE) && !defined(BENCH_UPSTREAM)
        S.xclk_pw = tick;
        S.xclk_ul = 1;
#endif
        sy_render(&S, l, r, 0, 0);
    }
    t1 = now();
    printf("%.3f ns/block  %.2f blocks/s  (%.3f s for %d blocks)\n",
           (t1 - t0) * 1e9 / (double)blocks, (double)blocks / (t1 - t0), t1 - t0, blocks);
    return 0;
}
