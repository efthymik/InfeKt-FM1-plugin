/* SPDX-License-Identifier: AGPL-3.0-only */
/* Offline scenario renderer for the oracle comparison.
 *
 * One source builds against either engine:
 *   - the plugin's per-instance engine (src/engine, the default), or
 *   - the upstream 1.26 engine (-DINFEKT_UPSTREAM, the read-only firmware
 *     sources).
 *
 * Usage: engine_cli SCENARIO OUT.f32
 *
 * The scenario is a text file, one command per line:
 *   rate HZ                 engine rate (must precede every other command)
 *   max_voices N            the MAX VOICES setting
 *   start_budget N          START_SPREAD's voice starts a block
 *   opt N                   the option flags (0 for the oracle)
 *   osc_clean 0|1           OSC CLEAN (runtime; ignored in a SY_OSC_CLEAN=0 build)
 *   filter_smooth 0|1       FILT KNOBS SMOOTH
 *   reverb_full 0|1         REVERB FULL / HALF
 *   shimmer v0,...,v7       FX > SHIMMER bytes
 *   routes r0,...,r11       the shimmer routes
 *   patch FILE              256 raw patch bytes
 *   host_bpm BPM            DAW host tempo (0: no clock)
 *   midi ST D1 D2           a MIDI event at the next block boundary
 *   run N                   render N blocks of 128 frames
 *
 * The output is interleaved little-endian float32 L/R, 128 frames a block.
 * Nothing in this file is part of the plugin. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Windows spells the reentrant tokenizer strtok_s. */
#if defined(_WIN32) && !defined(strtok_r)
#define strtok_r strtok_s
#endif

#include "synth.h"

static sy_synth S;
static double g_rate = 44100.0;
static double g_bpm = 0.0;

#ifdef INFEKT_UPSTREAM
#define ENGINE_SET_MAX_VOICES(n) ((void)(S.max_voices = (n)))
#define ENGINE_SET_START_BUDGET(n) ((void)(sy_start_budget = (uint8_t)(n)))
#define ENGINE_RV_FULL(v) hyb_rv_set_full(v)
#define ENGINE_RV_SHIM(v) hyb_rv_shim(v)
#define ENGINE_SET_XCLK_UL(v) ((void)(sy_xclk_ul = (uint8_t)(v)))
#else
#define ENGINE_SET_MAX_VOICES(n) sy_set_max_voices(&S, (n))
#define ENGINE_SET_START_BUDGET(n) ((void)(S.start_budget = (uint32_t)(n)))
#define ENGINE_RV_FULL(v) hyb_rv_set_full(&S, (v))
#define ENGINE_RV_SHIM(v) hyb_rv_shim(&S, (v))
#ifdef INFEKT_ENGINE_HAS_XCLK_UL
#define ENGINE_SET_XCLK_UL(v) ((void)(S.xclk_ul = (uint8_t)(v)))
#else
#define ENGINE_SET_XCLK_UL(v) ((void)0)
#endif
#endif

static void set_osc_clean(double v)
{
#if defined(SY_OSC_CLEAN) && !SY_OSC_CLEAN
    (void)v;
#else
    S.osc_clean = (float)v;
#endif
}

static void apply_clock(void)
{
    if (g_bpm >= 1.0) {
        const float p = (float)(g_rate * 60.0 / (24.0 * g_bpm));
        S.xclk_on = 1;
        S.xclk_per = p;
        S.xclk_arp = p;
#ifdef INFEKT_ENGINE_HAS_XCLK_PW
        S.xclk_pw = p;
#endif
        ENGINE_SET_XCLK_UL(1);
    } else {
        S.xclk_on = 0;
        ENGINE_SET_XCLK_UL(1);
    }
}

static int read_patch(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t p[256];
    if (!f || fread(p, 1, sizeof p, f) != sizeof p) {
        if (f) fclose(f);
        fprintf(stderr, "patch %s: unreadable\n", path);
        return 0;
    }
    fclose(f);
    sy_load_patch(&S, p);
    return 1;
}

static int parse_ints(const char *s, int *out, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        char *end;
        long v = strtol(s, &end, 10);
        if (end == s) return 0;
        out[i] = (int)v;
        s = end;
        if (*s == ',') s++;
        else if (i + 1 < n) return 0;
    }
    return 1;
}

static int run_blocks(FILE *out, int n)
{
    float l[SY_BLOCK], r[SY_BLOCK];
    float frame[2 * SY_BLOCK];
    int b, i;
    for (b = 0; b < n; b++) {
        apply_clock();
        sy_render(&S, l, r, 0, 0);
        for (i = 0; i < SY_BLOCK; i++) {
            frame[2 * i] = l[i];
            frame[2 * i + 1] = r[i];
        }
        if (fwrite(frame, sizeof(float), 2u * SY_BLOCK, out) != 2u * SY_BLOCK) {
            fprintf(stderr, "write failed\n");
            return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    FILE *sc, *out;
    char line[1024];
    int first = 1;

    if (argc != 3) {
        fprintf(stderr, "usage: %s SCENARIO OUT.f32\n", argv[0]);
        return 2;
    }
    sc = fopen(argv[1], "r");
    if (!sc) {
        perror(argv[1]);
        return 1;
    }
    out = fopen(argv[2], "wb");
    if (!out) {
        perror(argv[2]);
        fclose(sc);
        return 1;
    }

    while (fgets(line, sizeof line, sc)) {
        char *tok, *save = 0;
        tok = strtok_r(line, " \t\r\n", &save);
        if (!tok || tok[0] == '#') continue;

        if (!strcmp(tok, "rate")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            if (!v || !first) {
                fprintf(stderr, "rate must be the first command\n");
                fclose(out);
                fclose(sc);
                return 2;
            }
            g_rate = atof(v);
            sy_init(&S, (float)g_rate);
            /* The plugin engine host's defaults (src/host/engine_host.cpp). */
            S.opt = 0;
            S.channel = -1;
            ENGINE_SET_MAX_VOICES(32);
            ENGINE_SET_START_BUDGET(8);
#ifdef SY_UNI_CAP
            S.uni_max = 12;
            S.uni_mono = 12;
            S.uni_auto = 0;
            S.uni_steal = 1;
#endif
            set_osc_clean(0.0);
            S.flt_sm = 0;
            first = 0;
            continue;
        }
        if (first) {
            fprintf(stderr, "the first command must be rate\n");
            fclose(out);
            fclose(sc);
            return 2;
        }

        if (!strcmp(tok, "max_voices")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            ENGINE_SET_MAX_VOICES(atoi(v));
        } else if (!strcmp(tok, "start_budget")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            ENGINE_SET_START_BUDGET(atoi(v));
        } else if (!strcmp(tok, "opt")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            S.opt = (uint32_t)strtoul(v, 0, 0);
        } else if (!strcmp(tok, "osc_clean")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            set_osc_clean(atof(v));
        } else if (!strcmp(tok, "filter_smooth")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            S.flt_sm = (uint8_t)atoi(v);
        } else if (!strcmp(tok, "reverb_full")) {
            char *v = strtok_r(0, " \t\r\n", &save);
#ifdef HYB_RV_SWITCH
            ENGINE_RV_FULL(atoi(v));
#else
            (void)v;
#endif
        } else if (!strcmp(tok, "shimmer")) {
            char *v = strtok_r(0, " \t\r\n", &save);
#ifdef HYB_SHIMMER
            int q[HYB_SHIM_N];
            if (!v || !parse_ints(v, q, HYB_SHIM_N)) {
                fprintf(stderr, "shimmer: 8 values expected\n");
                fclose(sc);
                fclose(out);
                return 2;
            }
            {
                uint8_t b[HYB_SHIM_N];
                int i;
                for (i = 0; i < HYB_SHIM_N; i++) b[i] = (uint8_t)q[i];
                ENGINE_RV_SHIM(b);
            }
#else
            (void)v;
#endif
        } else if (!strcmp(tok, "routes")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            int q[12];
            if (!v || !parse_ints(v, q, 12)) {
                fprintf(stderr, "routes: 12 values expected\n");
                fclose(out);
                fclose(sc);
                return 2;
            }
#ifdef HYB_SHIMMER
            {
                int i;
                for (i = 0; i < 12; i++) S.shx_rt[i] = (uint8_t)q[i];
            }
#endif
        } else if (!strcmp(tok, "patch")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            if (!v || !read_patch(v)) {
                fclose(out);
                fclose(sc);
                return 1;
            }
        } else if (!strcmp(tok, "host_bpm")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            g_bpm = atof(v);
        } else if (!strcmp(tok, "midi")) {
            char *a = strtok_r(0, " \t\r\n", &save);
            char *b = strtok_r(0, " \t\r\n", &save);
            char *c = strtok_r(0, " \t\r\n", &save);
            if (!a || !b || !c) {
                fprintf(stderr, "midi: 3 values expected\n");
                fclose(out);
                fclose(sc);
                return 2;
            }
            sy_midi(&S, (uint8_t)strtol(a, 0, 0), (uint8_t)atoi(b), (uint8_t)atoi(c));
        } else if (!strcmp(tok, "run")) {
            char *v = strtok_r(0, " \t\r\n", &save);
            if (!run_blocks(out, atoi(v))) {
                fclose(out);
                fclose(sc);
                return 1;
            }
        } else if (!strcmp(tok, "dump")) {
            fprintf(stderr, "dump %u %.9g %.9g %d %.9g %.9g %.9g %.9g\n",
                    S.block, S.bpm_now, S.dl_bpm, (int)S.xclk_on,
                    S.xclk_per, S.xclk_arp, S.xclk_pw, S.xclk_frames);
        } else {
            fprintf(stderr, "unknown command %s\n", tok);
            fclose(out);
            fclose(sc);
            return 2;
        }
    }

    fclose(out);
    fclose(sc);
    return 0;
}
