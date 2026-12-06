/* SPDX-License-Identifier: AGPL-3.0-only */
/* Generate the 1.26 oracle corpus: INIT, all 256 factory patches and the
 * targeted feature patches, with one scenario file each.
 *
 * Usage: infekt_oracle_corpus OUTDIR
 *
 * The patch byte numbers below mirror the enum at the top of synth.c.  The
 * generator is build-time tooling; it is not part of the plugin. */
#include <cstdint>

#include "init_patch.h"
#include "patch/factory_bank.h"
#include "patch/patch.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using infekt::Patch;

namespace {

enum {
    PORTA = 5, PAN = 10,
    O1_SHAPE = 17, O1_PW, O1_WAVE, O1_SEMI, O1_KF, O2_SHAPE, O2_PW, O2_WAVE, O2_SEMI, O2_DET, O2_FM, O2_SYNC,
    O2_FENV_PITCH, O2_FENV_FM, O2_KF,
    OSC_BAL = 33, SUB_VOL, SUB_SHAPE, OSC_VOL, NOISE_VOL, RING_VOL, NOISE_COL,
    CUT1 = 40, CUT2, RESO1, RESO2, FENV1, FENV2, FKF1, FKF2, FBAL, SAT_TYPE, A50, F1_MODE, F2_MODE, ROUTE,
    FE_A = 54, FE_D, FE_S, FE_ST, FE_R, AE_A, AE_D, AE_S, AE_ST, AE_R,
    L1_RATE = 67, L1_SHAPE, L1_ENV, L1_MODE, L1_SYM, L1_KF, L1_TRIG, L1_O1, L1_O2, L1_PW, L1_RESO, L1_FGAIN,
    L2_RATE = 79, L2_SHAPE, L2_ENV, L2_MODE, L2_SYM, L2_KF, L2_TRIG, L2_SHAPEAMT, L2_FM, L2_CUT1, L2_CUT2, L2_PAN,
    PATCH_VOL = 91, TRANSPOSE = 93, KEY_MODE = 94, UNISON = 97, UNI_DET, UNI_SPREAD, UNI_PHASE, IN_MODE, IN_SEL,
    B_ARP = 129, B_ARP_PAT, B_ARP_OCT, B_ARP_HOLD, B_ARP_LEN, B_ARP_SWING,
    B_L3_RATE = 135, B_L3_SHAPE, B_L3_MODE, B_L3_KF, B_L3_DEST, B_L3_AMT, B_L3_FADE,
    B_TEMPO = 144, B_CLK_ARP, B_CLK_L1, B_CLK_L2, B_CLK_DL, B_CLK_L3,
    B_SMOOTH = 153, B_BEND_UP, B_BEND_DN,
    B_FPOL1 = 158, B_FPOL2, B_LINK, B_FBASE, B_FM_MODE, B_INIT_PH, B_PUNCH,
    /* (B_INIT_PH is 163; the enum above keeps the same numbering) */
    B_O3_MODE = 169, B_O3_VOL, B_O3_SEMI, B_O3_DET,
    B_V_O1SH = 175, B_V_O2SH, B_V_PW, B_V_FM, B_V_FE1, B_V_FE2, B_V_RES1, B_V_RES2,
    B_OUT2 = 186, B_V_AMP = 188, B_V_PAN = 189,
    B_MX = 192,
    B_L1_DEST = 207, B_L1_AMT, B_L2_DEST, B_L2_AMT,
    /* the matrix slots 4-6 (synth.h's slot bytes, page B 64-71) */
    MX4_SRC = 231, MX4_DST, MX4_AMT, MX5_SRC, MX5_DST, MX5_AMT, MX6_SRC, MX6_DST, MX6_AMT,
    /* the effects */
    FX_MODE = 112, FX_SEND = 113, FX_TIME = 114, FX_FB = 115, FX_DECAY = 116, FX_ROOM = 117, FX_DAMP = 118,
    FX_COLOUR = 119, CH_MIX = 105, CH_RATE, CH_DEPTH, CH_DELAY, CH_FB, CH_SHAPE
};

using Bytes = std::array<uint8_t, 256>;

const std::array<uint8_t, 8> kShimDefault = {0, 0, 100, 64, 0, 0, 0, 57};
const std::array<uint8_t, 12> kRoutesZero{};

struct Case {
    std::string name;
    Bytes bytes;
    std::array<uint8_t, 8> shim = kShimDefault;
    std::array<uint8_t, 12> routes = kRoutesZero;
    std::string body;
    int blocks = 64;
    double bpm = 0.0;
    int maxVoices = 32;
    int startBudget = 8;
    int reverbFull = 0;
    int oscClean = 0;
    int filterSmooth = 0;
};

std::string join(const uint8_t* p, int n)
{
    std::string s;
    for (int i = 0; i < n; ++i) {
        if (i) s += ',';
        s += std::to_string(p[i]);
    }
    return s;
}

void writeFile(const fs::path& path, const void* data, std::size_t n)
{
    std::ofstream f(path, std::ios::binary);
    if (!f) {
        std::fprintf(stderr, "cannot write %s\n", path.c_str());
        std::exit(1);
    }
    f.write(static_cast<const char*>(data), static_cast<std::streamsize>(n));
}

void writePatch(const fs::path& dir, const std::string& name, const Bytes& bytes)
{
    writeFile(dir / (name + ".bin"), bytes.data(), bytes.size());
}

void writeScenario(const fs::path& dir, const fs::path& patchDir, const Case& c)
{
    std::ofstream f(dir / (c.name + ".scn"));
    if (!f) {
        std::fprintf(stderr, "cannot write scenario %s\n", c.name.c_str());
        std::exit(1);
    }
    f << "rate 44100\n";
    f << "max_voices " << c.maxVoices << "\n";
    f << "start_budget " << c.startBudget << "\n";
    f << "opt 0\n";
    f << "osc_clean " << c.oscClean << "\n";
    f << "filter_smooth " << c.filterSmooth << "\n";
    f << "reverb_full " << c.reverbFull << "\n";
    f << "shimmer " << join(c.shim.data(), static_cast<int>(c.shim.size())) << "\n";
    f << "routes " << join(c.routes.data(), static_cast<int>(c.routes.size())) << "\n";
    f << "patch " << fs::absolute(patchDir / (c.name + ".bin")).string() << "\n";
    if (c.bpm > 0.0)
        f << "host_bpm " << c.bpm << "\n";
    f << c.body;
    if (c.body.empty() || c.body.back() != '\n')
        f << "\n";
}

Bytes initPatch()
{
    Bytes b{};
    std::memcpy(b.data(), INIT_PATCH, b.size());
    return b;
}

Bytes with(const Bytes& base, std::initializer_list<std::pair<int, int>> changes)
{
    Bytes b = base;
    for (const auto& c : changes)
        b[static_cast<std::size_t>(c.first)] = static_cast<uint8_t>(c.second);
    return b;
}

std::string note(int key, int vel)
{
    return "midi 0x90 " + std::to_string(key) + " " + std::to_string(vel) + "\n";
}

std::string off(int key)
{
    return "midi 0x80 " + std::to_string(key) + " 0\n";
}

std::string run(int n)
{
    return "run " + std::to_string(n) + "\n";
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s OUTDIR\n", argv[0]);
        return 2;
    }
    const fs::path out = argv[1];
    const fs::path patchDir = out / "patches";
    const fs::path scenarioDir = out / "scenarios";
    std::error_code ec;
    fs::create_directories(patchDir, ec);
    fs::create_directories(scenarioDir, ec);
    if (ec) {
        std::fprintf(stderr, "cannot create %s: %s\n", out.c_str(), ec.message().c_str());
        return 1;
    }

    std::vector<Case> cases;

    /* INIT and the factory banks. */
    {
        Case c;
        c.name = "init";
        c.bytes = initPatch();
        c.body = note(60, 100) + run(64) + off(60) + run(8);
        cases.push_back(c);
    }

    infekt::FactoryBank factory;
    std::string error;
    if (!factory.loadEmbedded(&error)) {
        std::fprintf(stderr, "factory banks: %s\n", error.c_str());
        return 1;
    }
    for (int bank = 0; bank < 2; ++bank) {
        const auto& b = factory.bank(bank);
        for (int slot = 0; slot < 128; ++slot) {
            if (!b.present[static_cast<std::size_t>(slot)])
                continue;
            const Patch& p = b.slots[static_cast<std::size_t>(slot)];
            Case c;
            char name[32];
            std::snprintf(name, sizeof name, "%c%03d", bank ? 'B' : 'A', slot + 1);
            c.name = name;
            std::memcpy(c.bytes.data(), p.bytes.data(), c.bytes.size());
            c.shim = p.shim;
            c.routes = p.routes;
            c.body = note(60, 100) + run(64) + off(60) + run(8);
            cases.push_back(c);
        }
    }

    /* Oscillators, tuning and portamento. */
    {
        const Bytes init = initPatch();
        auto add = [&](const char* name, Bytes bytes, std::string body, int blocks = 64) {
            Case c;
            c.name = name;
            c.bytes = std::move(bytes);
            c.body = std::move(body);
            c.blocks = blocks;
            cases.push_back(std::move(c));
        };
        add("osc2_alone", with(init, {{OSC_BAL, 127}}), note(60, 100) + run(64) + off(60) + run(8));
        add("osc2_sync", with(init, {{OSC_BAL, 127}, {O2_SYNC, 1}}), note(60, 100) + run(64) + off(60) + run(8));
        add("osc3_mode1", with(init, {{B_O3_MODE, 1}, {B_O3_VOL, 100}}), note(60, 100) + run(64) + off(60) + run(8));
        add("osc3_mode2", with(init, {{B_O3_MODE, 2}, {B_O3_VOL, 100}}), note(60, 100) + run(64) + off(60) + run(8));
        add("osc3_mode3", with(init, {{B_O3_MODE, 3}, {B_O3_VOL, 100}}), note(60, 100) + run(64) + off(60) + run(8));
        add("osc3_mode10", with(init, {{B_O3_MODE, 10}, {B_O3_VOL, 100}}), note(60, 100) + run(64) + off(60) + run(8));
        add("sub_square", with(init, {{SUB_VOL, 100}, {SUB_SHAPE, 0}}), note(60, 100) + run(64) + off(60) + run(8));
        add("sub_tri", with(init, {{SUB_VOL, 100}, {SUB_SHAPE, 127}}), note(60, 100) + run(64) + off(60) + run(8));
        add("ring", with(init, {{OSC_BAL, 64}, {RING_VOL, 100}}), note(60, 100) + run(64) + off(60) + run(8));
        add("noise_dark", with(init, {{NOISE_VOL, 100}, {NOISE_COL, 0}}), note(60, 100) + run(64) + off(60) + run(8));
        add("noise_bright", with(init, {{NOISE_VOL, 100}, {NOISE_COL, 127}}), note(60, 100) + run(64) + off(60) + run(8));
        add("tuning_chord", init, note(48, 100) + note(52, 100) + note(55, 100) + note(60, 100) + run(64)
                + off(48) + off(52) + off(55) + off(60) + run(8));
        add("porta_12", with(init, {{PORTA, 100}, {KEY_MODE, 1}}),
            note(60, 100) + run(16) + note(72, 100) + run(32) + off(72) + run(8), 64);
        add("porta_36", with(init, {{PORTA, 100}, {KEY_MODE, 1}}),
            note(60, 100) + run(16) + note(96, 100) + run(48) + off(96) + run(8), 72);
        for (int mode = 1; mode <= 4; mode++) {
            add(("porta_mode" + std::to_string(mode)).c_str(),
                with(init, {{PORTA, 100}, {KEY_MODE, mode}}),
                note(60, 100) + run(16) + note(72, 100) + run(32) + off(72) + run(16), 64);
        }
        add("porta_down", with(init, {{PORTA, 100}, {KEY_MODE, 1}}),
            note(72, 100) + run(16) + note(60, 100) + run(32) + off(60) + run(16), 64);
        add("iph_sub_square", with(init, {{B_INIT_PH, 64}, {SUB_VOL, 100}, {SUB_SHAPE, 0}}),
            note(60, 100) + run(32) + off(60) + run(8));
        add("iph_sub_tri", with(init, {{B_INIT_PH, 64}, {SUB_VOL, 100}, {SUB_SHAPE, 127}}),
            note(60, 100) + run(32) + off(60) + run(8));
        add("det2", with(init, {{OSC_BAL, 64}, {O2_DET, 100}}),
            note(60, 100) + run(48) + off(60) + run(8));
        add("det3", with(init, {{B_O3_MODE, 2}, {B_O3_DET, 100}, {B_O3_VOL, 100}}),
            note(60, 100) + run(48) + off(60) + run(8));
        add("osc2_shape", with(init, {{OSC_BAL, 127}, {O2_SHAPE, 100}}),
            note(60, 100) + run(32) + off(60) + run(8));
        add("osc2_square", with(init, {{OSC_BAL, 127}, {O2_WAVE, 64}}),
            note(60, 100) + run(32) + off(60) + run(8));
        add("osc2_sync_pitch", with(init, {{OSC_BAL, 127}, {O2_SYNC, 1}, {O2_SEMI, 76}}),
            note(60, 100) + run(32) + off(60) + run(8));
        add("chord8", init, note(48, 100) + note(50, 100) + note(52, 100) + note(53, 100) + note(55, 100)
                + note(57, 100) + note(59, 100) + note(60, 100) + run(32)
                + off(48) + off(50) + off(52) + off(53) + off(55) + off(57) + off(59) + off(60) + run(8));
        add("high_key", init, note(108, 100) + run(32) + off(108) + run(8));
        add("low_key", init, note(24, 100) + run(32) + off(24) + run(8));

        /* FM. */
        for (int mode : {0, 1, 2, 3, 4, 5, 12, 13, 127}) {
            add(("fm_mode_" + std::to_string(mode)).c_str(),
                with(init, {{OSC_BAL, 64}, {O2_FM, 100}, {B_FM_MODE, mode}}),
                note(60, 100) + run(64) + off(60) + run(8));
        }
        add("fm_lfo2", with(init, {{OSC_BAL, 64}, {O2_FM, 100}, {B_FM_MODE, 0}, {L2_FM, 100}, {L2_RATE, 64}, {L2_SHAPE, 1}}),
            note(60, 100) + run(96) + off(60) + run(8), 104);
        add("fm_vel", with(init, {{OSC_BAL, 64}, {O2_FM, 64}, {B_FM_MODE, 0}, {B_V_FM, 100}}),
            note(60, 1) + run(32) + off(60) + note(60, 127) + run(32) + off(60) + run(8));

        /* LFOs, envelopes, matrix. */
        add("lfo1_trig", with(init, {{L1_TRIG, 64}, {L1_O1, 100}, {L1_RATE, 64}, {L1_SHAPE, 2}}),
            note(60, 100) + run(96) + off(60) + run(8), 104);
        add("lfo1_env", with(init, {{L1_ENV, 1}, {L1_O1, 100}, {L1_RATE, 64}, {L1_SHAPE, 2}}),
            note(60, 100) + run(96) + off(60) + run(8), 104);
        add("lfo1_trem", with(init, {{L1_FGAIN, 100}, {L1_RATE, 64}, {L1_SHAPE, 0}}),
            note(60, 100) + run(96) + off(60) + run(8), 104);
        add("legato_lfo", with(init, {{KEY_MODE, 1}, {L1_ENV, 1}, {L1_O1, 100}, {L1_RATE, 64}, {L1_SHAPE, 2}}),
            note(60, 100) + run(8) + note(64, 100) + run(16) + off(64) + off(60) + run(8), 48);
        add("mx_rnd", with(init, {{MX5_SRC, 27}, {MX5_DST, 9}, {MX5_AMT, 72}}),
            note(60, 100) + run(32) + off(60) + note(64, 100) + run(32) + off(64) + run(8));
        add("mx_vol", with(init, {{MX5_SRC, 24}, {MX5_DST, 1}, {MX5_AMT, 127}, {PATCH_VOL, 0}}),
            note(60, 1) + run(32) + off(60) + note(60, 127) + run(32) + off(60) + run(8));
        for (int dest = 0; dest <= 3; dest++) {
            add(("lfo3_dest" + std::to_string(dest)).c_str(),
                with(init, {{B_L3_DEST, dest}, {B_L3_AMT, 100}, {B_L3_RATE, 64}, {B_L3_MODE, 0}}),
                note(60, 100) + run(96) + off(60) + run(8), 104);
        }
        for (int trig : {1, 64, 127}) {
            add(("lfo1_trig_phase" + std::to_string(trig)).c_str(),
                with(init, {{L1_TRIG, trig}, {L1_O1, 100}, {L1_RATE, 64}, {L1_SHAPE, 2}}),
                note(60, 100) + run(64) + off(60) + run(8));
        }
        add("lfo2_pan", with(init, {{L2_PAN, 100}, {L2_RATE, 64}, {L2_SHAPE, 1}}),
            note(60, 100) + run(96) + off(60) + run(8), 104);

        /* Filters, pan, split and patch interpretation. */
        for (int pan : {0, 32, 64, 96, 127}) {
            add(("pan_" + std::to_string(pan)).c_str(), with(init, {{PAN, pan}}),
                note(60, 100) + run(32) + off(60) + run(8));
        }
        for (int spread : {0, 32, 127}) {
            for (int uni : {0, 3}) {
                add(("split_u" + std::to_string(uni) + "_s" + std::to_string(spread)).c_str(),
                    with(init, {{ROUTE, 3}, {PAN, 64}, {UNISON, uni}, {UNI_SPREAD, spread}}),
                    note(60, 100) + run(48) + off(60) + run(8), 64);
            }
        }
        add("split_pan32", with(init, {{ROUTE, 3}, {PAN, 32}, {UNISON, 3}, {UNI_SPREAD, 64}}),
            note(60, 100) + run(48) + off(60) + run(8), 64);
        add("serial6", with(init, {{ROUTE, 1}, {RESO1, 100}, {CUT1, 40}}),
            note(60, 100) + run(48) + off(60) + run(8), 64);
        add("f1mode_51", with(init, {{F1_MODE, 51}}), note(60, 100) + run(32) + off(60) + run(8));
        for (int sat : {15, 17, 33, 49}) {
            add(("sat_" + std::to_string(sat)).c_str(), with(init, {{SAT_TYPE, sat}}),
                note(60, 100) + run(32) + off(60) + run(8));
        }
        {
            Case c;
            c.name = "v56";
            const Patch& p = factory.bank(1).slots[0];
            std::memcpy(c.bytes.data(), p.bytes.data(), c.bytes.size());
            c.bytes[0] = 6;
            c.shim = p.shim;
            c.routes = p.routes;
            c.body = note(60, 100) + run(64) + off(60) + run(8);
            cases.push_back(c);
        }
        {
            Case c;
            c.name = "v56_raw";
            c.bytes = with(init, {{F1_MODE, 51}, {SAT_TYPE, 17}});
            c.bytes[0] = 5;
            c.body = note(60, 100) + run(32) + off(60) + run(8);
            cases.push_back(c);
        }

        /* Arpeggiator and host clock. */
        for (int hold : {0, 1}) {
            for (int swing : {0, 64, 127}) {
                Case c;
                c.name = "arp_h" + std::to_string(hold) + "_sw" + std::to_string(swing);
                c.bytes = with(init, {{B_ARP, 1}, {B_ARP_PAT, 0}, {B_ARP_OCT, 1}, {B_ARP_HOLD, hold},
                                      {B_ARP_LEN, 64}, {B_ARP_SWING, swing}, {B_TEMPO, 57}, {B_CLK_ARP, 4}});
                c.body = note(48, 100) + note(52, 100) + note(55, 100) + run(96)
                       + off(48) + off(52) + off(55) + run(32);
                c.blocks = 128;
                cases.push_back(c);
            }
        }
        add("arp_chord", with(init, {{B_ARP, 6}, {B_ARP_PAT, 0}, {B_ARP_OCT, 0}, {B_TEMPO, 57}, {B_CLK_ARP, 4}}),
            note(48, 100) + note(52, 100) + note(55, 100) + run(96) + off(48) + off(52) + off(55) + run(32), 128);
        for (int pat : {1, 2, 61}) {
            add(("arp_pat" + std::to_string(pat)).c_str(),
                with(init, {{B_ARP, 1}, {B_ARP_PAT, pat}, {B_ARP_OCT, 1}, {B_ARP_LEN, 64}, {B_ARP_SWING, 64},
                            {B_TEMPO, 57}, {B_CLK_ARP, 4}}),
                note(48, 100) + note(52, 100) + note(55, 100) + run(128) + off(48) + off(52) + off(55) + run(32), 160);
        }
        for (int mode : {2, 3, 4, 5}) {
            add(("arp_mode" + std::to_string(mode)).c_str(),
                with(init, {{B_ARP, mode}, {B_ARP_PAT, 0}, {B_ARP_OCT, 1}, {B_TEMPO, 57}, {B_CLK_ARP, 4}}),
                note(48, 100) + note(52, 100) + note(55, 100) + run(96) + off(48) + off(52) + off(55) + run(32), 128);
        }
        for (int len : {0, 127}) {
            add(("arp_len" + std::to_string(len)).c_str(),
                with(init, {{B_ARP, 1}, {B_ARP_PAT, 0}, {B_ARP_OCT, 1}, {B_ARP_LEN, len}, {B_TEMPO, 57}, {B_CLK_ARP, 4}}),
                note(48, 100) + note(52, 100) + run(96) + off(48) + off(52) + run(32), 128);
        }
        {
            Case c;
            c.name = "arp_sustain";
            c.bytes = with(init, {{B_ARP, 1}, {B_ARP_PAT, 0}, {B_ARP_OCT, 1}, {B_ARP_HOLD, 0},
                                  {B_TEMPO, 57}, {B_CLK_ARP, 4}});
            c.body = note(48, 100) + note(52, 100) + run(16) + "midi 0xB0 64 127\n"
                   + off(48) + off(52) + run(64) + "midi 0xB0 64 0\n" + run(32);
            c.blocks = 112;
            cases.push_back(c);
        }
        add("arp_rnd", with(init, {{B_ARP, 5}, {B_ARP_PAT, 0}, {B_ARP_OCT, 2}, {B_TEMPO, 57}, {B_CLK_ARP, 4}}),
            note(48, 100) + note(52, 100) + note(55, 100) + run(128) + off(48) + off(52) + off(55) + run(32), 160);
        {
            Case c;
            c.name = "arp_bpm";
            c.bytes = with(init, {{B_ARP, 1}, {B_ARP_PAT, 0}, {B_ARP_OCT, 1}, {B_TEMPO, 57}, {B_CLK_ARP, 4}});
            c.body = "host_bpm 120\n" + note(48, 100) + note(52, 100) + note(55, 100) + run(64)
                   + "host_bpm 90\n" + run(64) + "host_bpm 150\n" + run(64)
                   + off(48) + off(52) + off(55) + run(32);
            c.blocks = 192;
            cases.push_back(c);
        }

        /* Effects and reverb. */
        for (int room = 0; room < 4; ++room) {
            for (int damp : {0, 64, 96, 127}) {
                add(("rv_room" + std::to_string(room) + "_d" + std::to_string(damp)).c_str(),
                    with(init, {{FX_MODE, 2}, {FX_SEND, 100}, {FX_DECAY, 100}, {FX_ROOM, room}, {FX_DAMP, damp}}),
                    note(60, 100) + run(64) + off(60) + run(192), 256);
            }
        }
        add("rv_colour127", with(init, {{FX_MODE, 2}, {FX_SEND, 100}, {FX_DECAY, 100}, {FX_ROOM, 2},
                                        {FX_COLOUR, 127}}),
            note(60, 100) + run(64) + off(60) + run(192), 256);
        add("rv_fb", with(init, {{FX_MODE, 4}, {FX_SEND, 100}, {FX_DECAY, 100}, {FX_ROOM, 1},
                                 {FX_FB, 100}, {FX_COLOUR, 100}}),
            note(60, 100) + run(64) + off(60) + run(192), 256);
        {
            Case c;
            c.name = "rv_shimmer";
            c.bytes = with(init, {{FX_MODE, 2}, {FX_SEND, 100}, {FX_DECAY, 100}, {FX_ROOM, 2}});
            c.shim = {100, 2, 100, 64, 0, 0, 0, 57};
            c.body = note(60, 100) + run(64) + off(60) + run(192);
            c.blocks = 256;
            cases.push_back(c);
        }
        {
            Case c;
            c.name = "delay_bpm";
            c.bytes = with(init, {{FX_MODE, 1}, {FX_SEND, 100}, {FX_TIME, 64}, {FX_FB, 64}, {B_CLK_DL, 4}});
            c.body = "host_bpm 120\n" + note(60, 100) + run(64) + "host_bpm 90\n" + run(64)
                   + off(60) + "host_bpm 150\n" + run(128);
            c.blocks = 256;
            cases.push_back(c);
        }
        add("chorus", with(init, {{CH_MIX, 100}, {CH_RATE, 69}, {CH_DEPTH, 64}, {CH_DELAY, 64}}),
            note(60, 100) + run(64) + off(60) + run(8));
        add("chorus_extreme", with(init, {{CH_MIX, 127}, {CH_RATE, 127}, {CH_DEPTH, 127}, {CH_DELAY, 0}}),
            note(60, 100) + run(64) + off(60) + run(8));
        add("rv_held_d127", with(init, {{FX_MODE, 2}, {FX_SEND, 100}, {FX_DECAY, 127}, {FX_ROOM, 2},
                                        {FX_DAMP, 127}}),
            note(60, 100) + run(64) + off(60) + run(256), 320);
        add("rv_damp_low", with(init, {{FX_MODE, 2}, {FX_SEND, 100}, {FX_DECAY, 64}, {FX_ROOM, 0},
                                       {FX_DAMP, 96}}),
            note(60, 100) + run(64) + off(60) + run(192), 256);
        add("rv_damp_high", with(init, {{FX_MODE, 2}, {FX_SEND, 100}, {FX_DECAY, 100}, {FX_ROOM, 3},
                                        {FX_DAMP, 127}}),
            note(60, 100) + run(64) + off(60) + run(192), 256);
        add("rv_fbcol", with(init, {{FX_MODE, 3}, {FX_SEND, 100}, {FX_DECAY, 100}, {FX_ROOM, 1},
                                    {FX_FB, 100}, {FX_COLOUR, 0}}),
            note(60, 100) + run(64) + off(60) + run(192), 256);
        add("dist9", with(init, {{228, 9}, {229, 100}}),
            note(60, 100) + run(64) + off(60) + run(192), 256);
        add("dist9_silence", with(init, {{228, 9}, {229, 100}}),
            run(256), 256);
        {
            Case c;
            c.name = "shimmer_rest";
            c.bytes = with(init, {{FX_MODE, 2}, {FX_SEND, 100}, {FX_DECAY, 100}, {FX_ROOM, 2}});
            c.shim = {100, 2, 100, 64, 0, 0, 0, 57};
            c.body = run(256);
            c.blocks = 256;
            cases.push_back(c);
        }
        {
            Case c;
            c.name = "shimmer_tail";
            c.bytes = with(init, {{FX_MODE, 2}, {FX_SEND, 100}, {FX_DECAY, 100}, {FX_ROOM, 2}});
            c.shim = {100, 2, 100, 64, 0, 0, 0, 57};
            c.body = note(60, 100) + run(64) + off(60) + run(192);
            c.blocks = 256;
            cases.push_back(c);
        }
        {
            Case c;
            c.name = "delay_ramp";
            c.bytes = with(init, {{FX_MODE, 1}, {FX_SEND, 100}, {FX_TIME, 64}, {FX_FB, 64}, {B_CLK_DL, 4}});
            c.body = "host_bpm 120\n" + note(60, 100);
            for (int bpm = 120; bpm <= 132; bpm += 2)
                c.body += "host_bpm " + std::to_string(bpm) + "\n" + run(16);
            c.body += off(60) + run(128);
            c.blocks = 256;
            cases.push_back(c);
        }

        /* Envelopes 114-127. */
        for (int len : {114, 120, 127}) {
            add(("env_long_" + std::to_string(len)).c_str(),
                with(init, {{AE_D, len}, {AE_R, len}, {AE_S, 127}}),
                note(60, 100) + run(64) + off(60) + run(192), 256);
        }

        /* Unison and voice counts. */
        add("unison_4", with(init, {{UNISON, 3}, {UNI_DET, 64}, {UNI_SPREAD, 127}}),
            note(60, 100) + run(64) + off(60) + run(8));
        add("chord_unison", with(init, {{UNISON, 3}, {UNI_DET, 64}, {UNI_SPREAD, 96}}),
            note(48, 100) + note(52, 100) + note(55, 100) + note(60, 100) + run(64)
                + off(48) + off(52) + off(55) + off(60) + run(8));
    }

    /* Write every patch and scenario, and the manifest. */
    std::ofstream manifest(out / "manifest.tsv");
    if (!manifest) {
        std::fprintf(stderr, "cannot write manifest\n");
        return 1;
    }
    manifest << "case\tpatch\tscenario\tblocks\n";
    for (const Case& c : cases) {
        writePatch(patchDir, c.name, c.bytes);
        writeScenario(scenarioDir, patchDir, c);
        manifest << c.name << '\t' << (patchDir / (c.name + ".bin")).string() << '\t'
                 << (scenarioDir / (c.name + ".scn")).string() << '\t' << c.blocks << '\n';
    }
    std::printf("%zu cases in %s\n", cases.size(), out.c_str());
    return 0;
}
