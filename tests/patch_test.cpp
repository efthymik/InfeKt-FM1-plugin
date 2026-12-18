/* SPDX-License-Identifier: AGPL-3.0-only */
/* Factory bank + patch-file round-trip test. */
#include "patch/factory_bank.h"
#include "patch/patch.h"

#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

std::vector<uint8_t> readFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "cannot open %s\n", path.c_str());
        return {};
    }
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>());
}

int failures = 0;

void check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

infekt::ParsedPatch asParsed(const infekt::Patch& patch, uint8_t bank,
                             uint8_t program)
{
    infekt::ParsedPatch parsed;
    parsed.patch = patch;
    parsed.bank = bank;
    parsed.program = program;
    parsed.checksumOk = true;
    parsed.source = "test";
    return parsed;
}

} // namespace

int main()
{
    const std::string dir = INFEKT_FACTORY_DIR;
    const auto bytesA = readFile(dir + "/factory_InfeKt_A_001-128.syx");
    const auto bytesB = readFile(dir + "/factory_InfeKt_B_001-128.syx");
    if (bytesA.empty() || bytesB.empty())
        return 1;

    /* The LIMITER is a plugin global, never a patch byte or .syx field. */
    check(infekt::kPatchBytes == 256, "patch byte map stays 256 bytes");

    infekt::FactoryBank factory;
    std::string error;
    check(factory.load(bytesA.data(), bytesA.size(),
                       bytesB.data(), bytesB.size(), &error),
          "factory banks load");
    if (!error.empty())
        std::fprintf(stderr, "factory error: %s\n", error.c_str());

    check(factory.bank(0).count() == 128, "factory A has 128 patches");
    check(factory.bank(1).count() == 128, "factory B has 128 patches");

    const auto& a001 = factory.bank(0).slots[0];
    check(a001.name() == "j0kr waves", "A001 name");
    check(a001.hasExtension, "A001 has an extension");
    check(!a001.isDefaultExtension(), "A001 extension is not the default");
    check(a001.wGlide == 5, "A001 W GLIDE");
    check(a001.routes[11] == 2, "A001 LFO 3 -> SHIM MOD");
    const std::array<uint8_t, 8> expectedShim = {119, 1, 94, 43, 37, 0, 1, 57};
    check(a001.shim == expectedShim, "A001 shimmer values");

    const auto& a006 = factory.bank(0).slots[5];
    check(a006.bytes[7] == 80, "A006 keeps its opaque byte 7 (80)");

    const auto& b001 = factory.bank(1).slots[0];
    check(b001.name() == "AM Andrmda", "B001 name");
    check(!b001.hasExtension, "B001 has no extension");
    check(b001.isDefaultExtension(), "B001 uses the default extension");
    check(b001.bytes[7] == 0, "B001 keeps its opaque byte 7 (0)");

    for (int bank = 0; bank < 2; ++bank) {
        for (int i = 0; i < 128; ++i) {
            check(factory.bank(bank).present[static_cast<std::size_t>(i)],
                  "factory slot present");
            check(!factory.bank(bank).slots[static_cast<std::size_t>(i)].name().empty(),
                  "factory patch has a name");
        }
    }

    /* Every factory patch survives write -> parse -> compare. */
    for (int bank = 0; bank < 2; ++bank) {
        std::vector<infekt::ParsedPatch> items;
        for (int i = 0; i < 128; ++i)
            items.push_back(asParsed(factory.bank(bank).slots[static_cast<std::size_t>(i)],
                                     static_cast<uint8_t>(bank == 0 ? 3 : 4),
                                     static_cast<uint8_t>(i)));

        const auto written = infekt::PatchFile::writeBank(items);
        const auto parsed = infekt::PatchFile::parse(written.data(), written.size(),
                                                     "roundtrip");
        check(parsed.patches.size() == 128, "round-trip patch count");
        check(parsed.extensionFrames == (bank == 0 ? 1 : 0),
              "round-trip extension count");
        if (parsed.patches.size() != items.size())
            continue;

        bool allBytes = true;
        bool allNames = true;
        bool allByte7 = true;
        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto& in = items[i];
            const auto& out = parsed.patches[i];
            check(out.checksumOk, "round-trip checksum");
            check(out.bank == in.bank && out.program == in.program,
                  "round-trip bank/program");
            check(out.patch == in.patch, "round-trip sound fields");
            if (out.patch.bytes != in.patch.bytes)
                allBytes = false;
            if (out.patch.bytes[7] != in.patch.bytes[7])
                allByte7 = false;
            for (int b = 240; b < 250; ++b)
                if (out.patch.bytes[static_cast<std::size_t>(b)]
                    != in.patch.bytes[static_cast<std::size_t>(b)])
                    allNames = false;
            if (!in.patch.isDefaultExtension())
                check(out.patch.hasExtension, "round-trip keeps a non-default extension");
        }
        check(allBytes, "round-trip keeps all 256 patch bytes");
        check(allByte7, "round-trip keeps byte 7 exactly");
        check(allNames, "round-trip keeps all name bytes");
    }

    /* A changed payload byte with a stale checksum is not accepted. */
    {
        const auto item = asParsed(a001, 1, 0);
        auto frame = infekt::PatchFile::writeSingle(item, false);
        frame[100] ^= 1;
        const auto parsed = infekt::PatchFile::parse(frame.data(), frame.size(), "corrupt");
        check(parsed.patches.size() == 1, "corrupt single frame still parses");
        if (parsed.patches.size() == 1) {
            check(!parsed.patches[0].checksumOk, "corrupt frame checksum is rejected");
            check(parsed.patches[0].checksumBad, "corrupt frame checksum is flagged");
        }
    }

    /* The factory loader must reject a bank with one stale checksum. */
    {
        std::vector<infekt::ParsedPatch> items;
        for (int i = 0; i < 128; ++i)
            items.push_back(asParsed(factory.bank(0).slots[static_cast<std::size_t>(i)],
                                     3, static_cast<uint8_t>(i)));
        auto bank = infekt::PatchFile::writeBank(items);
        bank[100] ^= 1;
        infekt::FactoryBank bad;
        std::string badError;
        check(!bad.load(bank.data(), bank.size(), bytesB.data(), bytesB.size(), &badError),
              "factory loader rejects a bad checksum");
        check(!badError.empty(), "bad factory bank reports an error");
    }

    /* Raw 256-byte files are accepted too. */
    std::vector<uint8_t> raw;
    raw.insert(raw.end(), a001.bytes.begin(), a001.bytes.end());
    raw.insert(raw.end(), b001.bytes.begin(), b001.bytes.end());
    const auto rawParsed = infekt::PatchFile::parse(raw.data(), raw.size(), "raw");
    check(rawParsed.patches.size() == 2, "raw 256-byte file: two patches");
    if (rawParsed.patches.size() == 2) {
        check(rawParsed.patches[0].patch.name() == "j0kr waves", "raw first name");
        check(rawParsed.patches[1].patch.name() == "AM Andrmda", "raw second name");
        check(rawParsed.patches[0].patch.isDefaultExtension(),
              "raw patches have the default extension");
    }

    /* A default extension is not written. */
    infekt::ParsedPatch def = asParsed(b001, 4, 0);
    def.patch.hasExtension = true; // present but default
    const auto defSingle = infekt::PatchFile::writeSingle(def, true);
    check(defSingle.size() == 267, "default extension frame is not written");

    if (failures == 0)
        std::printf("ok\n");
    return failures == 0 ? 0 : 1;
}
