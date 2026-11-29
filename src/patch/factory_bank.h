/* SPDX-License-Identifier: AGPL-3.0-only */
/* The two read-only factory banks (A and B), 128 slots each.  The bytes come
 * from the original installer's .syx files; the plugin embeds them. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "patch/patch.h"

namespace infekt {

struct PatchBank {
    std::string name;
    std::array<Patch, 128> slots{};
    std::array<bool, 128> present{};

    int count() const;
};

struct FactoryBank {
    PatchBank banks[2];

    /* Parse and verify the original factory bank files.  Returns false and a
     * message when either file does not contain exactly 128 patches. */
    bool load(const uint8_t* bankA, std::size_t bankASize,
              const uint8_t* bankB, std::size_t bankBSize,
              std::string* error = nullptr);

    /* The bytes embedded in the plugin (src/patch/factory_data.cpp). */
    bool loadEmbedded(std::string* error = nullptr);

    const PatchBank& bank(int index) const { return banks[index]; }
};

} // namespace infekt
