/* SPDX-License-Identifier: AGPL-3.0-only */
#include "patch/factory_bank.h"
#include "patch/factory_data.h"

#include <set>

namespace infekt {

namespace {

bool fillBank(PatchBank& out, const uint8_t* data, std::size_t size,
              const char* name, std::string* error)
{
    const ParseResult parsed = PatchFile::parse(data, size, name);
    if (parsed.patches.size() != 128) {
        if (error)
            *error = std::string(name) + ": expected 128 patches, got "
                   + std::to_string(parsed.patches.size());
        return false;
    }

    out = PatchBank{};
    out.name = name;

    std::set<int> programs;
    for (const auto& item : parsed.patches) {
        if (item.program > 127 || !item.checksumOk) {
            if (error)
                *error = std::string(name) + ": a patch has a bad program or checksum";
            return false;
        }
        if (!programs.insert(item.program).second) {
            if (error)
                *error = std::string(name) + ": duplicate program "
                       + std::to_string(item.program);
            return false;
        }
        out.slots[item.program] = item.patch;
        out.present[item.program] = true;
    }

    if (out.count() != 128) {
        if (error)
            *error = std::string(name) + ": only " + std::to_string(out.count())
                   + " programs are present";
        return false;
    }
    return true;
}

} // namespace

int PatchBank::count() const
{
    int n = 0;
    for (bool used : present)
        n += used ? 1 : 0;
    return n;
}

bool FactoryBank::load(const uint8_t* bankA, std::size_t bankASize,
                       const uint8_t* bankB, std::size_t bankBSize,
                       std::string* error)
{
    if (!fillBank(banks[0], bankA, bankASize, "Factory A", error))
        return false;
    if (!fillBank(banks[1], bankB, bankBSize, "Factory B", error))
        return false;
    return true;
}

bool FactoryBank::loadEmbedded(std::string* error)
{
    return load(kFactoryABytes, kFactoryASize, kFactoryBBytes, kFactoryBSize,
                error);
}

} // namespace infekt
