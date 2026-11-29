/* SPDX-License-Identifier: AGPL-3.0-only */
/* The InfeKt-FM1 patch model: the canonical 256 bytes plus the shimmer
 * extension.  This is framework-independent; the plugin, the raw VST3 and
 * the tests all use it. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace infekt {

inline constexpr int kPatchBytes = 256;
inline constexpr int kShimValues = 8;
inline constexpr int kShimRoutes = 12;
inline constexpr uint8_t kShimDefaultWGlide = 5;

/* Extension defaults (app.c SHX_DEFS, no target, W GLIDE 5). */
inline constexpr uint8_t kShimDefaults[kShimValues] = {
    0, 0, 100, 64, 0, 0, 0, 57
};

/* The patch bytes that can hold a shimmer destination (app.c SHX_RB). */
inline constexpr uint8_t kShimRouteBytes[kShimRoutes] = {
    193, 196, 198, 201, 203, 205, 232, 235, 238, 207, 209, 139
};

/* A shimmer destination above every normal patch value (app.c SHX_VD). */
inline constexpr uint8_t kShimPanelBase = 200;

/* LFO 3's "nothing" destination, used when its byte is a shimmer target. */
inline constexpr uint8_t kShimL3Off = 3;

struct Patch {
    std::array<uint8_t, kPatchBytes> bytes{};
    std::array<uint8_t, kShimValues> shim{};
    std::array<uint8_t, kShimRoutes> routes{};
    uint8_t wGlide = kShimDefaultWGlide;
    bool hasExtension = false;

    /* Bytes 240..249, printable ASCII, trailing spaces removed. */
    std::string name() const;

    /* True when the extension equals the firmware defaults. */
    bool isDefaultExtension() const;

    /* Sound identity: bytes, shimmer, routes and W GLIDE.  hasExtension is
     * deliberately ignored; a default extension frame and no frame sound the
     * same. */
    bool operator==(const Patch& other) const;
    bool operator!=(const Patch& other) const { return !(*this == other); }
};

struct ParsedPatch {
    Patch patch;
    uint8_t bank = 0;
    uint8_t program = 0;
    bool checksumOk = false;
    bool checksumBad = false;
    std::string source;
};

struct ParseResult {
    std::vector<ParsedPatch> patches;
    int otherFrames = 0;
    int extensionFrames = 0;
    bool multi = false;
    int duplicates = 0;
    std::vector<std::string> warnings;
};

class PatchFile {
public:
    /* Accepts a .syx byte stream or raw concatenated 256-byte patches. */
    static ParseResult parse(const uint8_t* data, std::size_t size,
                             std::string source = {});

    /* The classic single dump, optionally followed by its extension frame.
     * A default extension is not written, as the firmware's exporter does. */
    static std::vector<uint8_t> writeSingle(const ParsedPatch& patch,
                                            bool includeExtension = true);
    static std::vector<uint8_t> writeBank(
        const std::vector<ParsedPatch>& patches, bool includeExtension = true);
};

} // namespace infekt
