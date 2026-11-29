/* SPDX-License-Identifier: AGPL-3.0-only */
#include "patch/patch.h"

#include <algorithm>
#include <array>
#include <map>
#include <utility>

namespace infekt {

namespace {

constexpr int kSingleLength = 267;
constexpr uint8_t kSingleKind = 0x10;
constexpr uint8_t kMultiKind = 0x11;
constexpr uint8_t kExtMarker[] = {0x7D, 0x49, 0x58}; // 7D 49 58
constexpr int kExtBytes = 21;                        // 8 values + 12 routes + W GLIDE

/* app.c's SHX_DEF0: defaults with no target and W GLIDE 5. */
constexpr std::array<uint8_t, kExtBytes> kExtDefaults = {
    0, 0, 100, 64, 0, 0, 0, 57,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    5
};

struct Frame {
    std::vector<uint8_t> bytes;
};

struct Extension {
    bool ok = false;
    uint8_t bank = 0;
    uint8_t program = 0;
    std::array<uint8_t, kExtBytes> values = kExtDefaults;
};

bool isSingle(const Frame& frame)
{
    const auto& f = frame.bytes;
    return f.size() == kSingleLength
        && f[0] == 0xF0
        && f[1] == 0x00
        && f[2] == 0x20
        && f[3] == 0x33
        && f[4] == 0x01
        && f[6] == kSingleKind
        && f[266] == 0xF7;
}

bool isMulti(const Frame& frame)
{
    const auto& f = frame.bytes;
    return f.size() > 9
        && f[0] == 0xF0
        && f[1] == 0x00
        && f[2] == 0x20
        && f[3] == 0x33
        && f[4] == 0x01
        && f[6] == kMultiKind;
}

uint8_t singleChecksum(const Frame& frame)
{
    uint32_t sum = 0;
    for (int i = 5; i < 265; ++i)
        sum += frame.bytes[static_cast<std::size_t>(i)];
    return static_cast<uint8_t>(sum & 0x7F);
}

std::vector<Frame> splitSyxFrames(const uint8_t* data, std::size_t size)
{
    std::vector<Frame> frames;
    Frame current;
    bool active = false;

    for (std::size_t i = 0; i < size; ++i) {
        const uint8_t c = data[i];

        if (c == 0xF0) {
            current.bytes.clear();
            current.bytes.push_back(c);
            active = true;
        } else if (active && c == 0xF7) {
            current.bytes.push_back(c);
            frames.push_back(std::move(current));
            current = Frame{};
            active = false;
        } else if (active && c >= 0xF8) {
            /* Realtime bytes inside a dump are dropped. */
            continue;
        } else if (active && (c & 0x80)) {
            /* Another status byte ends a malformed frame. */
            active = false;
        } else if (active) {
            current.bytes.push_back(c);
        }
    }

    return frames;
}

bool parseExtension(const Frame& frame, Extension& out)
{
    const auto& f = frame.bytes;
    if (f.size() < 10
        || f[0] != 0xF0
        || f[1] != kExtMarker[0]
        || f[2] != kExtMarker[1]
        || f[3] != kExtMarker[2]
        || f[4] < 1
        || f.back() != 0xF7) {
        return false;
    }

    const int n = f[7];
    if (n < 0 || n > kExtBytes
        || f.size() != static_cast<std::size_t>(10 + n)) {
        return false;
    }

    uint32_t sum = 0;
    for (int i = 4; i < 8 + n; ++i)
        sum += f[static_cast<std::size_t>(i)];

    out.ok = (sum & 0x7F) == f[static_cast<std::size_t>(8 + n)];
    out.bank = f[5];
    out.program = f[6];
    out.values = kExtDefaults;
    for (int i = 0; i < n; ++i)
        out.values[static_cast<std::size_t>(i)] =
            f[static_cast<std::size_t>(8 + i)] & 0x7F;
    return true;
}

void applyDefaults(Patch& patch)
{
    patch.shim = {};
    patch.routes = {};
    patch.wGlide = kShimDefaultWGlide;
    patch.hasExtension = false;
    for (int i = 0; i < kShimValues; ++i)
        patch.shim[static_cast<std::size_t>(i)] = kShimDefaults[i];
}

void applyExtension(Patch& patch, const Extension& ext)
{
    for (int i = 0; i < kShimValues; ++i)
        patch.shim[static_cast<std::size_t>(i)] = ext.values[static_cast<std::size_t>(i)];

    for (int i = 0; i < kShimRoutes; ++i) {
        const uint8_t target = ext.values[static_cast<std::size_t>(kShimValues + i)];
        patch.routes[static_cast<std::size_t>(i)] = target <= 2 ? target : 0;
    }

    patch.wGlide = ext.values[static_cast<std::size_t>(kShimValues + kShimRoutes)]
                 & 0x0F;
    patch.hasExtension = true;
}

/* A panel/shadow destination (SHX_VD + t - 1) is not a stored patch byte.  It
 * means "the destination is off, the target is in the extension".  Convert it
 * to the stored form so a file produced by the editor is understood. */
void normalisePanelDestinations(Patch& patch)
{
    for (int i = 0; i < kShimRoutes; ++i) {
        const auto byteIndex = kShimRouteBytes[i];
        const uint8_t value = patch.bytes[byteIndex];
        if (value < kShimPanelBase || value > kShimPanelBase + 1)
            continue;

        if (patch.routes[static_cast<std::size_t>(i)] == 0)
            patch.routes[static_cast<std::size_t>(i)] = static_cast<uint8_t>(value - kShimPanelBase + 1);

        patch.bytes[byteIndex] = byteIndex == kShimRouteBytes[11] ? kShimL3Off : 0;
    }
}

bool allSevenBit(const Frame& frame)
{
    for (int i = 9; i < 265; ++i)
        if (frame.bytes[static_cast<std::size_t>(i)] & 0x80)
            return false;
    return true;
}

ParsedPatch makeParsed(const Frame& frame, std::string source)
{
    ParsedPatch parsed;
    parsed.bank = frame.bytes[7];
    parsed.program = frame.bytes[8];
    parsed.source = std::move(source);

    std::copy(frame.bytes.begin() + 9, frame.bytes.begin() + 265,
              parsed.patch.bytes.begin());
    applyDefaults(parsed.patch);

    const uint8_t sum = singleChecksum(frame);
    const bool sumok = sum == frame.bytes[265]
                    || static_cast<uint8_t>((sum + 0x54) & 0x7F) == frame.bytes[265];
    parsed.checksumBad = !sumok;
    parsed.checksumOk = sumok || allSevenBit(frame);
    return parsed;
}

ParsedPatch makeRaw(const uint8_t* data, uint8_t program, std::string source)
{
    ParsedPatch parsed;
    parsed.bank = 1;
    parsed.program = program;
    parsed.source = std::move(source);
    parsed.checksumOk = true;
    std::copy(data, data + kPatchBytes, parsed.patch.bytes.begin());
    applyDefaults(parsed.patch);
    return parsed;
}

std::vector<uint8_t> buildSingleFrame(const ParsedPatch& parsed)
{
    std::vector<uint8_t> frame(kSingleLength, 0);
    frame[0] = 0xF0;
    frame[1] = 0x00;
    frame[2] = 0x20;
    frame[3] = 0x33;
    frame[4] = 0x01;
    frame[5] = 0x00;
    frame[6] = kSingleKind;
    frame[7] = parsed.bank & 0x7F;
    frame[8] = parsed.program & 0x7F;
    std::copy(parsed.patch.bytes.begin(), parsed.patch.bytes.end(), frame.begin() + 9);

    uint32_t sum = 0;
    for (int i = 5; i < 265; ++i)
        sum += frame[static_cast<std::size_t>(i)];
    frame[265] = static_cast<uint8_t>(sum & 0x7F);
    frame[266] = 0xF7;
    return frame;
}

std::vector<uint8_t> buildExtensionFrame(const ParsedPatch& parsed)
{
    const int n = kExtBytes;
    std::vector<uint8_t> frame(static_cast<std::size_t>(10 + n), 0);
    frame[0] = 0xF0;
    frame[1] = kExtMarker[0];
    frame[2] = kExtMarker[1];
    frame[3] = kExtMarker[2];
    frame[4] = 0x01;
    frame[5] = parsed.bank & 0x7F;
    frame[6] = parsed.program & 0x7F;
    frame[7] = static_cast<uint8_t>(n);

    for (int i = 0; i < kShimValues; ++i)
        frame[static_cast<std::size_t>(8 + i)] = parsed.patch.shim[static_cast<std::size_t>(i)] & 0x7F;
    for (int i = 0; i < kShimRoutes; ++i)
        frame[static_cast<std::size_t>(8 + kShimValues + i)] =
            parsed.patch.routes[static_cast<std::size_t>(i)] & 0x0F;
    frame[static_cast<std::size_t>(8 + kShimValues + kShimRoutes)] =
        parsed.patch.wGlide & 0x0F;

    uint32_t sum = 0;
    for (int i = 4; i < 8 + n; ++i)
        sum += frame[static_cast<std::size_t>(i)];
    frame[static_cast<std::size_t>(8 + n)] = static_cast<uint8_t>(sum & 0x7F);
    frame[static_cast<std::size_t>(9 + n)] = 0xF7;
    return frame;
}

} // namespace

std::string Patch::name() const
{
    std::string out;
    out.reserve(10);
    for (int i = 240; i < 250; ++i) {
        const uint8_t c = bytes[static_cast<std::size_t>(i)] & 0x7F;
        out.push_back(c >= 32 && c < 127 ? static_cast<char>(c) : ' ');
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

bool Patch::isDefaultExtension() const
{
    for (int i = 0; i < kShimValues; ++i)
        if (shim[static_cast<std::size_t>(i)] != kShimDefaults[i])
            return false;
    for (int i = 0; i < kShimRoutes; ++i)
        if (routes[static_cast<std::size_t>(i)] != 0)
            return false;
    return wGlide == kShimDefaultWGlide;
}

bool Patch::operator==(const Patch& other) const
{
    return bytes == other.bytes
        && shim == other.shim
        && routes == other.routes
        && wGlide == other.wGlide;
}

ParseResult PatchFile::parse(const uint8_t* data, std::size_t size,
                             std::string source)
{
    ParseResult result;
    if (!data || size == 0)
        return result;

    const bool raw = data[0] != 0xF0
                  && size % kPatchBytes == 0
                  && std::all_of(data, data + size,
                                 [](uint8_t c) { return c < 0x80; });

    if (raw) {
        for (std::size_t offset = 0, program = 0; offset < size;
             offset += kPatchBytes, ++program) {
            if (program > 127) {
                result.warnings.push_back("more than 128 raw patches; extra data ignored");
                break;
            }
            result.patches.push_back(
                makeRaw(data + offset, static_cast<uint8_t>(program), source));
        }
        return result;
    }

    const auto frames = splitSyxFrames(data, size);
    std::vector<Frame> singles;
    std::map<std::pair<uint8_t, uint8_t>, Extension> extensions;

    for (const auto& frame : frames) {
        if (isSingle(frame)) {
            singles.push_back(frame);
        } else if (isMulti(frame)) {
            result.multi = true;
        } else {
            Extension ext;
            if (parseExtension(frame, ext)) {
                ++result.extensionFrames;
                if (!ext.ok) {
                    result.warnings.push_back("extension frame with a bad checksum ignored");
                    continue;
                }
                const auto key = std::make_pair(ext.bank, ext.program);
                if (!extensions.emplace(key, ext).second)
                    result.warnings.push_back("duplicate extension frame ignored");
            } else if (!frame.bytes.empty()) {
                ++result.otherFrames;
            }
        }
    }

    for (const auto& frame : singles) {
        ParsedPatch parsed = makeParsed(frame, source);
        const auto it = extensions.find(std::make_pair(parsed.bank, parsed.program));
        if (it != extensions.end())
            applyExtension(parsed.patch, it->second);
        normalisePanelDestinations(parsed.patch);
        result.patches.push_back(std::move(parsed));
    }

    return result;
}

std::vector<uint8_t> PatchFile::writeSingle(const ParsedPatch& patch,
                                            bool includeExtension)
{
    std::vector<uint8_t> out = buildSingleFrame(patch);
    if (includeExtension && patch.patch.hasExtension
        && !patch.patch.isDefaultExtension()) {
        const auto ext = buildExtensionFrame(patch);
        out.insert(out.end(), ext.begin(), ext.end());
    }
    return out;
}

std::vector<uint8_t> PatchFile::writeBank(
    const std::vector<ParsedPatch>& patches, bool includeExtension)
{
    std::vector<uint8_t> out;
    for (const auto& patch : patches) {
        const auto single = writeSingle(patch, includeExtension);
        out.insert(out.end(), single.begin(), single.end());
    }
    return out;
}

} // namespace infekt
