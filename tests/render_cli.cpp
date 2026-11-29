/* SPDX-License-Identifier: AGPL-3.0-only */
/* Simple offline renderer for engine/plugin A/B tests. */
#include "engine_host.h"
#include "init_patch.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace infekt;

namespace {

void put24(std::vector<uint8_t>& out, float x)
{
    long v = static_cast<long>(x * 8388608.0f + (x >= 0.0f ? 0.5f : -0.5f));
    if (v > 8388607) v = 8388607;
    if (v < -8388608) v = -8388608;
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
}

void put32(std::vector<uint8_t>& out, uint32_t v)
{
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}

void put16(std::vector<uint8_t>& out, uint16_t v)
{
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s OUT.wav NOTE [BLOCKS] [PATCH.raw]\n", argv[0]);
        return 2;
    }

    const char* path = argv[1];
    const int note = std::atoi(argv[2]);
    const int blocks = argc > 3 ? std::atoi(argv[3]) : 128;
    const char* patchPath = argc > 4 ? argv[4] : nullptr;

    EngineHost host;
    if (!host.valid()) {
        std::fprintf(stderr, "no engine slot\n");
        return 1;
    }

    uint8_t patch[256];
    std::memcpy(patch, INIT_PATCH, sizeof patch);
    if (patchPath) {
        FILE* f = std::fopen(patchPath, "rb");
        if (!f || std::fread(patch, 1, sizeof patch, f) != sizeof patch) {
            std::fprintf(stderr, "cannot read patch\n");
            if (f) std::fclose(f);
            return 1;
        }
        std::fclose(f);
    }

    host.prepare(44100.0);
    host.setPatch(patch);
    host.midi(0x90, static_cast<uint8_t>(note), 100);

    std::vector<uint8_t> pcm;
    pcm.reserve(static_cast<size_t>(blocks) * 128 * 6);

    float l[128], r[128];
    for (int b = 0; b < blocks; ++b) {
        host.process(nullptr, nullptr, l, r, 128, nullptr, 0);
        for (int i = 0; i < 128; ++i) {
            put24(pcm, l[i]);
            put24(pcm, r[i]);
        }
    }

    std::vector<uint8_t> wav;
    wav.insert(wav.end(), {'R', 'I', 'F', 'F'});
    put32(wav, 36u + static_cast<uint32_t>(pcm.size()));
    wav.insert(wav.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    put32(wav, 16);
    put16(wav, 1);
    put16(wav, 2);
    put32(wav, 44100);
    put32(wav, 44100 * 6);
    put16(wav, 6);
    put16(wav, 24);
    wav.insert(wav.end(), {'d', 'a', 't', 'a'});
    put32(wav, static_cast<uint32_t>(pcm.size()));
    wav.insert(wav.end(), pcm.begin(), pcm.end());

    FILE* f = std::fopen(path, "wb");
    if (!f) {
        std::perror(path);
        return 1;
    }
    std::fwrite(wav.data(), 1, wav.size(), f);
    std::fclose(f);
    return 0;
}
