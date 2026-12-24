/* SPDX-License-Identifier: AGPL-3.0-only */
#include "ParamFormat.h"

#include "param_meta.h"
#include "patch/patch.h"

namespace infekt::gui {

namespace {

/* bytes whose list continues with the waves past its names (the LFO shapes
 * and OSC 3's mode: ..., S&G, WAVE 3 .. WAVE 64) */
bool continuesWithWaves(int byte)
{
    return byte == 68 || byte == 80 || byte == 136 || byte == 169;
}

bool isWaveDropdownByte(int byte)
{
    return byte == 19 || byte == 24;   /* OSC 1 / OSC 2 WAVE */
}

const char* const kNotes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
const char* const kLayers[5] = {"OCT", "OCT+5TH", "2 OCT", "OCT+SUB", "5TH"};
const char* const kTails[2] = {"LIMITED", "FREE"};
const char* const kResampling[4] = {"OFF (HOST RATE)", "LOW", "MEDIUM", "HIGH"};

ParamKind kindOf(int byte, bool reverb)
{
    if (byte == 117)
        return reverb ? PK_ROOM : PK_NUM;   /* (DEPTH in a delay mode, ROOM in a reverb) */
    if (byte == 118)
        return reverb ? PK_NUM : kPatchMeta[byte].kind;   /* (SHAPE in a delay, DAMPING in a reverb) */
    return kPatchMeta[byte].kind;
}

bool hasNames(int byte, bool reverb)
{
    if (byte == 117 || (byte == 118 && reverb))
        return false;
    return kPatchMeta[byte].enumNames != nullptr && kPatchMeta[byte].enumCount > 0;
}

int uiMaximum(int byte, bool reverb)
{
    if (byte == 117)
        return reverb ? 3 : 127;
    if (byte == 118)
        return reverb ? 127 : kPatchMeta[byte].uiMax;
    return kPatchMeta[byte].uiMax;
}

bool isToggleId(const juce::String& id)
{
    return id == "reverbFull" || id == "oscClean" || id == "filterSmooth"
        || id == "limiter" || id == "hostBpm" || id == "bypass";
}

} // namespace

int patchByteOf(const juce::String& id)
{
    if (id.length() != 4 || id[0] != 'p')
        return -1;
    for (int i = 1; i < 4; ++i)
        if (!juce::CharacterFunctions::isDigit(id[i]))
            return -1;
    const int byte = id.substring(1).getIntValue();
    return byte >= 0 && byte < 256 ? byte : -1;
}

bool isReverbMode(int delayMode)
{
    return delayMode >= 2 && delayMode <= 4;
}

juce::String formatValue(const juce::String& id, int v, bool reverb)
{
    const int byte = patchByteOf(id);
    if (byte >= 0) {
        if (hasNames(byte, reverb)) {
            const auto& m = kPatchMeta[byte];
            if (v >= 0 && v < m.enumCount)
                return m.enumNames[v];
            if (continuesWithWaves(byte))
                return "WAVE " + juce::String(v - m.enumCount + 3);
            return "RAW " + juce::String(v);
        }
        const int top = uiMaximum(byte, reverb);
        switch (kindOf(byte, reverb)) {
        case PK_BI:
        case PK_SEMI:
            return (v >= 64 ? "+" : "") + juce::String(v - 64);
        case PK_BPM:
            return juce::String(v + 63);
        case PK_OFFON:
        case PK_O3ON:
            return v ? "ON" : "OFF";
        case PK_ROOM:
        case PK_PLUS1:
            return v > top ? "RAW " + juce::String(v) : juce::String(v + 1);
        case PK_UNI:
            if (v > top)
                return "RAW " + juce::String(v);
            /* (the engine's cap is 12 voices, mono or poly) */
            return v == 0 ? juce::String("OFF") : juce::String(juce::jmin(v + 1, 12));
        case PK_NOTE:
            return juce::String(kNotes[((v % 12) + 12) % 12]) + juce::String(v / 12 - 1);
        case PK_SHAPE:
            if (v == 0) return "SINE";
            if (v == 64) return "SAW";
            if (v == 127) return "SQUARE";
            break;
        case PK_WPW:
            if (v == 0) return "SINE";
            if (v == 1) return "TRI";
            if (v <= 64) return "WAVE " + juce::String(v);
            break;
        default:
            break;
        }
        return juce::String(v);
    }

    if (id == "s1")
        return v >= 0 && v < 5 ? juce::String(kLayers[v]) : "RAW " + juce::String(v);
    if (id == "s6")
        return v >= 0 && v < 2 ? juce::String(kTails[v]) : "RAW " + juce::String(v);
    if (id == "s0" || id == "s4" || id == "s5")
        return v == 0 ? juce::String("OFF") : juce::String(v);
    if (id == "resampler")
        return kResampling[juce::jlimit(0, 3, v)];
    if (isToggleId(id))
        return v ? "ON" : "OFF";
    return juce::String(v);
}

int knobMinimum(const juce::String& id)
{
    return id == "maxVoices" ? 1 : 0;
}

int knobMaximum(const juce::String& id, bool reverb)
{
    const int byte = patchByteOf(id);
    if (byte >= 0) {
        switch (kindOf(byte, reverb)) {
        case PK_ROOM:
        case PK_PLUS1:
        case PK_UNI:
            return uiMaximum(byte, reverb);
        default:
            return 127;
        }
    }
    if (id == "wglide")
        return 15;
    if (id == "maxVoices")
        return 128;
    if (id == "resampler")
        return 3;
    if (isToggleId(id))
        return 1;
    return 127;
}

bool isBipolar(const juce::String& id, bool reverb)
{
    const int byte = patchByteOf(id);
    if (byte < 0)
        return false;
    const ParamKind k = kindOf(byte, reverb);
    return k == PK_BI || k == PK_SEMI;
}

int shimmerRouteOf(int byte)
{
    for (int i = 0; i < kShimRoutes; ++i)
        if (kShimRouteBytes[i] == byte)
            return i;
    return -1;
}

int shimmerRouteOffValue(int route)
{
    return route == 11 ? kShimL3Off : 0;
}

std::vector<ComboEntry> comboEntries(const juce::String& id, int value, bool reverb)
{
    int count = 2;
    const int byte = patchByteOf(id);
    if (byte >= 0) {
        /* the firmware's edit range: its names, or fewer (FILTER 2: no analog
         * modes), or more (the waves after the LFO shapes). The oscillator
         * WAVE controls are a dropdown of the 0..64 meaningful waves. */
        if (id == "p097")
            count = 12;   /* OFF, 2 .. 12 voices */
        else if (id == "p131")
            count = 4;    /* 1 .. 4 octaves */
        else if (isWaveDropdownByte(byte))
            count = 65;
        else
            count = hasNames(byte, reverb) ? uiMaximum(byte, reverb) + 1 : 2;
    } else if (id == "s1") {
        count = 5;
    } else if (id == "s6") {
        count = 2;
    } else if (id == "resampler") {
        count = 4;
    }

    auto entryText = [&](int v) {
        auto text = formatValue(id, v, reverb);
        if (id == "p097" && v > 0)
            text += "v";
        return text;
    };
    std::vector<ComboEntry> entries;
    entries.reserve(static_cast<std::size_t>(count + 3));
    for (int v = 0; v < count; ++v)
        entries.push_back({v, 0, entryText(v)});
    if (value >= count)
        entries.push_back({value, 0, entryText(value)});
    if (byte >= 0 && shimmerRouteOf(byte) >= 0) {
        entries.push_back({0, 1, "SHIM AMT"});
        entries.push_back({0, 2, "SHIM MOD"});
    }
    return entries;
}

} // namespace infekt::gui
