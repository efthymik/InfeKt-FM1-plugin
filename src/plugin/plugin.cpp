/* SPDX-License-Identifier: AGPL-3.0-only */
#include "plugin.h"
#include "cids.h"
#include "version.h"
#include "init_patch.h"
#include "patch/patch_state.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstunits.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Steinberg {
namespace Vst {

namespace {
constexpr ParamID kBypassId = 1000;
constexpr ParamID kShimmerBase = 300;
constexpr ParamID kReverbFullId = 400;
constexpr ParamID kOscCleanId = 401;
constexpr ParamID kFilterSmoothId = 402;
constexpr ParamID kMaxVoicesId = 403;
constexpr ParamID kResamplingId = 404;
constexpr ParamID kHostBpmId = 405;
constexpr ParamID kMidiParamBase = 2000;

constexpr const char* kResamplingNames[4] = {"Off", "Low", "Medium", "High"};

constexpr uint8_t kShimDefaults[8] = {0, 0, 100, 64, 0, 0, 0, 57};

inline int clampInt(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

inline int normToMax(ParamValue v, int max)
{
    if (max <= 0 || !(v > 0.0))   /* (also NaN) */
        return 0;
    if (v >= 1.0)
        return max;
    return clampInt(static_cast<int>(std::lround(v * max)), 0, max);
}

inline int normTo127(ParamValue v) { return normToMax(v, 127); }

/* MAX VOICES 1..128: 127 steps, normalized (n - 1) / 127. */
inline int maxVoicesFromNorm(ParamValue v) { return normTo127(v) + 1; }
inline ParamValue normFromMaxVoices(int n) { return static_cast<ParamValue>(clampInt(n, 1, 128) - 1) / 127.0; }

void setAscii(TChar* dst, const char* text)
{
    UString(dst, 128).fromAscii(text);
}

std::string lowerAscii(std::string s)
{
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

void formatNote(int v, char* buf, size_t n)
{
    static const char* const names[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    const int note = clampInt(v, 0, 127);
    std::snprintf(buf, n, "%s%d", names[note % 12], note / 12 - 1);
}

void formatPatchValue(int byte, int v, String128 string)
{
    char buf[80];
    const infekt::PatchParamMeta& m = infekt::kPatchMeta[byte];

    if (m.enumNames && m.enumCount > 0 && v < m.enumCount) {
        setAscii(string, m.enumNames[v]);
        return;
    }

    switch (m.kind) {
    case infekt::PK_BI:
    case infekt::PK_SEMI:
        std::snprintf(buf, sizeof buf, "%+d", v - 64);
        break;
    case infekt::PK_BPM:
        std::snprintf(buf, sizeof buf, "%d", v + 63);
        break;
    case infekt::PK_OFFON:
    case infekt::PK_O3ON:
        std::snprintf(buf, sizeof buf, "%s", v ? "ON" : "OFF");
        break;
    case infekt::PK_ROOM:
        if (v > m.uiMax)
            std::snprintf(buf, sizeof buf, "RAW %d", v);
        else
            std::snprintf(buf, sizeof buf, "%d", v + 1);
        break;
    case infekt::PK_PLUS1:
        if (v > m.uiMax)
            std::snprintf(buf, sizeof buf, "RAW %d", v);
        else
            std::snprintf(buf, sizeof buf, "%d", v + 1);
        break;
    case infekt::PK_NOTE:
        formatNote(v, buf, sizeof buf);
        break;
    case infekt::PK_UNI:
        if (v > m.uiMax)
            std::snprintf(buf, sizeof buf, "RAW %d", v);
        else if (v == 0)
            std::snprintf(buf, sizeof buf, "OFF");
        else
            std::snprintf(buf, sizeof buf, "%d", v + 1);
        break;
    case infekt::PK_SHAPE:
        if (v == 0)
            std::snprintf(buf, sizeof buf, "SINE");
        else if (v == 64)
            std::snprintf(buf, sizeof buf, "SAW");
        else if (v == 127)
            std::snprintf(buf, sizeof buf, "SQUARE");
        else
            std::snprintf(buf, sizeof buf, "%d", v);
        break;
    case infekt::PK_WPW:
        if (v == 0)
            std::snprintf(buf, sizeof buf, "SINE");
        else if (v == 1)
            std::snprintf(buf, sizeof buf, "TRI");
        else if (v <= 64)
            std::snprintf(buf, sizeof buf, "WAVE %d", v);
        else
            std::snprintf(buf, sizeof buf, "%d", v);
        break;
    case infekt::PK_SXAMT:
        if (v == 0)
            std::snprintf(buf, sizeof buf, "OFF");
        else
            std::snprintf(buf, sizeof buf, "%d", v);
        break;
    default:
        std::snprintf(buf, sizeof buf, "%d", v);
        break;
    }
    setAscii(string, buf);
}

void formatMidiValue(int number, ParamValue value, String128 string)
{
    char buf[32];
    if (number == kPitchBend) {
        const int v = normToMax(value, 16383) - 8192;
        std::snprintf(buf, sizeof buf, "%+d", v);
    } else {
        std::snprintf(buf, sizeof buf, "%d", normTo127(value));
    }
    setAscii(string, buf);
}

int midiNumberForId(ParamID id) { return static_cast<int>(id - kMidiParamBase); }

bool isMidiMappedNumber(int number)
{
    return (number >= 0 && number < 120) || number == 120 || number == 123 ||
           number == kAfterTouch || number == kPitchBend;
}

} // namespace

InfektProcessor::InfektProcessor()
{
    for (int i = 0; i < 8; ++i)
        shimmer_[i].store(kShimDefaults[i], std::memory_order_relaxed);
    factoryLoaded_ = factory_.loadEmbedded();
}

InfektProcessor::~InfektProcessor() = default;

void InfektProcessor::addRawParameter(const char* name, ParamID id, int32 steps,
                                      double defaultNormalized, int32 flags, UnitID unitId)
{
    String128 title;
    setAscii(title, name);
    parameters.addParameter(title, nullptr, steps, defaultNormalized, flags, id, unitId);
}

bool InfektProcessor::isMidiParam(ParamID id) const
{
    return id >= kMidiParamBase && id <= kMidiParamBase + kPitchBend;
}

tresult PLUGIN_API InfektProcessor::queryInterface(const TUID iid, void** obj)
{
    QUERY_INTERFACE(iid, obj, IMidiMapping::iid, IMidiMapping)
    return SingleComponentEffect::queryInterface(iid, obj);
}

tresult PLUGIN_API InfektProcessor::initialize(FUnknown* context)
{
    tresult result = SingleComponentEffect::initialize(context);
    if (result != kResultOk)
        return result;

    addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
    addEventInput(STR16("Event In"), 16);

    std::map<std::string, UnitID> units;
    UnitID nextUnit = 1;
    auto unitFor = [&](const std::string& name) -> UnitID {
        auto it = units.find(name);
        if (it != units.end())
            return it->second;
        UnitInfo info{};
        info.id = nextUnit;
        info.parentUnitId = kRootUnitId;
        info.programListId = kNoProgramListId;
        UString(info.name, 128).fromAscii(name.c_str());
        addUnit(new Unit(info));
        const UnitID id = nextUnit++;
        units.emplace(name, id);
        return id;
    };

    for (int b = 0; b < 256; ++b) {
        const infekt::PatchParamMeta& m = infekt::kPatchMeta[b];
        const int steps = m.rawMax;
        const int def = clampInt(m.defaultValue, 0, steps);
        /* Raw 0..127 for every patch byte.  The enum/list metadata is for
         * display only; a fixed choice list would clamp real factory values. */
        addRawParameter(m.name, static_cast<ParamID>(b), steps,
                        steps > 0 ? static_cast<double>(def) / steps : 0.0,
                        ParameterInfo::kCanAutomate, unitFor(m.unit));
    }

    static const char* const shimNames[8] = {
        "SHIM AMOUNT", "SHIM LAYERS", "SHIM GRAIN", "SHIM TONE",
        "SHIM MOD", "SHIM WIDTH", "SHIM TAIL", "SHIM SWELL"
    };
    const UnitID shimUnit = unitFor("Shimmer");
    for (int i = 0; i < 8; ++i)
        addRawParameter(shimNames[i], static_cast<ParamID>(kShimmerBase + i), 127,
                        static_cast<double>(kShimDefaults[i]) / 127.0,
                        ParameterInfo::kCanAutomate, shimUnit);

    const UnitID engineUnit = unitFor("Engine");
    addRawParameter("Reverb Full", kReverbFullId, 1, 0.0, ParameterInfo::kCanAutomate, engineUnit);
    addRawParameter("Osc Clean", kOscCleanId, 1, 0.0, ParameterInfo::kCanAutomate, engineUnit);
    addRawParameter("Filter Smooth", kFilterSmoothId, 1, 0.0, ParameterInfo::kCanAutomate, engineUnit);
    addRawParameter("Max Voices", kMaxVoicesId, 127, normFromMaxVoices(32),
                    ParameterInfo::kCanAutomate, engineUnit);   /* 1..128: the engine's voice limit */
    /* Off: the engine at the host rate; Low / Medium / High: the engine at the
     * hardware's 44.1 kHz, resampled (not automatable: it restarts the engine
     * and changes the latency) */
    addRawParameter("Resampling", kResamplingId, 3, static_cast<double>(infekt::kResamplerHigh) / 3.0,
                    ParameterInfo::kIsList, engineUnit);
    addRawParameter("Host BPM Sync", kHostBpmId, 1, 0.0, 0, engineUnit);
    addRawParameter("Bypass", kBypassId, 1, 0.0,
                    ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, engineUnit);

    const UnitID midiUnit = unitFor("MIDI");
    auto addMidi = [&](int number) {
        char name[40];
        if (number == kPitchBend)
            std::snprintf(name, sizeof name, "MIDI Pitch Bend");
        else if (number == kAfterTouch)
            std::snprintf(name, sizeof name, "MIDI Aftertouch");
        else
            std::snprintf(name, sizeof name, "MIDI CC %03d", number);
        const int steps = number == kPitchBend ? 16383 : 127;
        const double def = number == kPitchBend ? 0.5 : 0.0;
        addRawParameter(name, static_cast<ParamID>(kMidiParamBase + number), steps, def, 0, midiUnit);
    };
    for (int cc = 0; cc < 120; ++cc)
        addMidi(cc);
    addMidi(120);
    addMidi(123);
    addMidi(kAfterTouch);
    addMidi(kPitchBend);

    return kResultOk;
}

tresult PLUGIN_API InfektProcessor::terminate()
{
    host_.reset();
    prepared_ = false;
    return SingleComponentEffect::terminate();
}

tresult PLUGIN_API InfektProcessor::setActive(TBool state)
{
    if (state) {
        host_.prepare(sampleRate_);
        prepared_ = host_.valid();
    } else {
        host_.reset();
        prepared_ = false;
    }
    return kResultOk;
}

tresult PLUGIN_API InfektProcessor::setupProcessing(ProcessSetup& setup)
{
    sampleRate_ = setup.sampleRate > 0.0 ? setup.sampleRate : 44100.0;
    maxBlockSize_ = setup.maxSamplesPerBlock > 0 ? setup.maxSamplesPerBlock : 128;
    return SingleComponentEffect::setupProcessing(setup);
}

tresult PLUGIN_API InfektProcessor::setProcessing(TBool state)
{
    if (state) {
        if (!prepared_) {
            host_.prepare(sampleRate_);
            prepared_ = host_.valid();
        }
    } else {
        host_.reset();
        prepared_ = false;
    }
    return kResultOk;
}

tresult PLUGIN_API InfektProcessor::canProcessSampleSize(int32 symbolicSampleSize)
{
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API InfektProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns,
                                                        SpeakerArrangement* outputs, int32 numOuts)
{
    if (numOuts != 1 || !outputs)
        return kResultFalse;
    if (outputs[0] != SpeakerArr::kStereo)
        return kResultFalse;
    if (numIns > 1)
        return kResultFalse;
    if (numIns == 1 && (!inputs || inputs[0] != SpeakerArr::kStereo))
        return kResultFalse;
    return kResultOk;
}

uint32 PLUGIN_API InfektProcessor::getLatencySamples()
{
    return static_cast<uint32>(infekt::EngineHost::latencyFor(
        sampleRate_, normToMax(getParamNormalized(kResamplingId), 3)));
}

uint32 PLUGIN_API InfektProcessor::getTailSamples()
{
    uint8_t patch[256];
    host_.getPatch(patch);
    if (patch[116] >= 127 || shimmer_[6].load(std::memory_order_relaxed) == 1)
        return kInfiniteTail;
    const double tail = sampleRate_ > 0.0 ? sampleRate_ * 10.0 : 441000.0;
    return static_cast<uint32>(tail);
}

IPlugView* PLUGIN_API InfektProcessor::createView(const char* /*name*/)
{
    return nullptr;
}

bool InfektProcessor::loadPatch(const infekt::Patch& patch, int8_t sourceBank,
                                int8_t sourceSlot)
{
    host_.setPatch(patch.bytes.data());
    host_.setShimmer(patch.shim.data(), patch.wGlide);
    host_.setShimRoutes(patch.routes.data());

    for (int i = 0; i < 8; ++i)
        shimmer_[i].store(patch.shim[static_cast<std::size_t>(i)],
                          std::memory_order_relaxed);

    /* Update the host's parameter view without feeding the values back into
     * the engine one byte at a time.  The raw patch remains canonical. */
    for (int b = 0; b < 256; ++b) {
        SingleComponentEffect::setParamNormalized(
            static_cast<ParamID>(b),
            static_cast<ParamValue>(patch.bytes[static_cast<std::size_t>(b)]) / 127.0);
    }
    for (int i = 0; i < 8; ++i) {
        SingleComponentEffect::setParamNormalized(
            static_cast<ParamID>(kShimmerBase + i),
            static_cast<ParamValue>(patch.shim[static_cast<std::size_t>(i)]) / 127.0);
    }

    sourceBank_ = sourceBank;
    sourceSlot_ = sourceSlot;
    return true;
}

bool InfektProcessor::loadFactoryPatch(int bank, int slot)
{
    if (!factoryLoaded_ || bank < 0 || bank > 1 || slot < 0 || slot > 127)
        return false;

    const auto& source = factory_.bank(bank);
    if (!source.present[static_cast<std::size_t>(slot)])
        return false;

    return loadPatch(source.slots[static_cast<std::size_t>(slot)],
                     static_cast<int8_t>(bank), static_cast<int8_t>(slot));
}

bool InfektProcessor::loadInitPatch()
{
    infekt::Patch patch;
    std::copy(INIT_PATCH, INIT_PATCH + 256, patch.bytes.begin());
    for (int i = 0; i < 8; ++i)
        patch.shim[static_cast<std::size_t>(i)] = kShimDefaults[i];
    patch.routes = {};
    patch.wGlide = infekt::kShimDefaultWGlide;
    patch.hasExtension = false;
    return loadPatch(patch, kSourceInit, -1);
}

void InfektProcessor::getCurrentPatch(infekt::Patch& patch) const
{
    host_.getPatch(patch.bytes.data());
    for (int i = 0; i < 8; ++i)
        patch.shim[static_cast<std::size_t>(i)] =
            shimmer_[i].load(std::memory_order_relaxed);
    host_.getShimRoutes(patch.routes.data());
    patch.wGlide = host_.getWGlide();
    patch.hasExtension = !patch.isDefaultExtension();
}

tresult PLUGIN_API InfektProcessor::getMidiControllerAssignment(int32 busIndex, int16 /*midiChannel*/,
                                                                 CtrlNumber midiControllerNumber,
                                                                 ParamID& tag)
{
    if (busIndex != 0)
        return kResultFalse;
    const int number = static_cast<int>(midiControllerNumber);
    if (!isMidiMappedNumber(number))
        return kResultFalse;
    tag = static_cast<ParamID>(kMidiParamBase + number);
    return kResultTrue;
}

void InfektProcessor::applyMidiParam(ParamID id, ParamValue value)
{
    const int number = midiNumberForId(id);
    if (number == kPitchBend) {
        const int v = normToMax(value, 16383);
        host_.midi(0xE0, static_cast<uint8_t>(v & 0x7F),
                   static_cast<uint8_t>((v >> 7) & 0x7F));
    } else if (number == kAfterTouch) {
        host_.midi(0xD0, static_cast<uint8_t>(normTo127(value)), 0);
    } else if (number >= 0 && number < 128) {
        const int v = normTo127(value);
        host_.midi(0xB0, static_cast<uint8_t>(number), static_cast<uint8_t>(v));
        if (number < 120 && number != 1 && number != 64) {
            host_.setPatchByteFromMidi(number, v);
            SingleComponentEffect::setParamNormalized(
                static_cast<ParamID>(number),
                static_cast<ParamValue>(v) / 127.0);
        }
    }
}

void InfektProcessor::applyParameterChange(ParamID id, ParamValue value)
{
    if (isMidiParam(id)) {
        applyMidiParam(id, value);
    } else if (id >= 0 && id < 256) {
        host_.setParam(static_cast<int>(id), normTo127(value));
    } else if (id >= kShimmerBase && id < kShimmerBase + 8) {
        shimmer_[id - kShimmerBase].store(static_cast<uint8_t>(normTo127(value)),
                                           std::memory_order_relaxed);
        uint8_t shim[8];
        for (int i = 0; i < 8; ++i)
            shim[i] = shimmer_[i].load(std::memory_order_relaxed);
        host_.setShimmer(shim);
    } else if (id == kReverbFullId) {
        host_.setReverbFull(value > 0.5);
    } else if (id == kOscCleanId) {
        host_.setOscClean(value > 0.5);
    } else if (id == kFilterSmoothId) {
        host_.setFilterSmooth(value > 0.5);
    } else if (id == kMaxVoicesId) {
        host_.setMaxVoices(maxVoicesFromNorm(value));
    } else if (id == kResamplingId) {
        host_.setResampling(normToMax(value, 3));
    } else if (id == kBypassId) {
        bypass_.store(value > 0.5, std::memory_order_relaxed);
    }
}

tresult PLUGIN_API InfektProcessor::setParamNormalized(ParamID tag, ParamValue value)
{
    /* (the controller side: the host, setState; process() applies its queue
     * itself and never calls this) */
    const int resamplingBefore = normToMax(getParamNormalized(kResamplingId), 3);
    const tresult result = SingleComponentEffect::setParamNormalized(tag, value);
    if (result == kResultOk) {
        applyParameterChange(tag, value);
        if (tag == kResamplingId && normToMax(value, 3) != resamplingBefore) {
            if (IComponentHandler* handler = getComponentHandler())
                handler->restartComponent(kLatencyChanged);
        }
    }
    return result;
}

tresult PLUGIN_API InfektProcessor::getParamStringByValue(ParamID tag, ParamValue valueNormalized,
                                                           String128 string)
{
    if (!string)
        return kResultFalse;
    if (tag >= 0 && tag < 256) {
        const int v = normTo127(valueNormalized);
        formatPatchValue(static_cast<int>(tag), v, string);
        return kResultOk;
    }
    if (tag >= kShimmerBase && tag < kShimmerBase + 8) {
        char text[32];
        std::snprintf(text, sizeof text, "%d", normTo127(valueNormalized));
        setAscii(string, text);
        return kResultOk;
    }
    if (isMidiParam(tag)) {
        formatMidiValue(midiNumberForId(tag), valueNormalized, string);
        return kResultOk;
    }
    if (tag == kReverbFullId || tag == kOscCleanId || tag == kFilterSmoothId
        || tag == kHostBpmId || tag == kBypassId) {
        setAscii(string, valueNormalized > 0.5 ? "On" : "Off");
        return kResultOk;
    }
    if (tag == kMaxVoicesId) {
        char text[16];
        std::snprintf(text, sizeof text, "%d", maxVoicesFromNorm(valueNormalized));
        setAscii(string, text);
        return kResultOk;
    }
    if (tag == kResamplingId) {
        setAscii(string, kResamplingNames[normToMax(valueNormalized, 3)]);
        return kResultOk;
    }
    return SingleComponentEffect::getParamStringByValue(tag, valueNormalized, string);
}

tresult PLUGIN_API InfektProcessor::getParamValueByString(ParamID tag, TChar* string,
                                                           ParamValue& valueNormalized)
{
    if (!string)
        return kResultFalse;

    char text[128] = {0};
    UString(string, -1).toAscii(text, sizeof text);
    std::string s = lowerAscii(text);

    if (tag == kReverbFullId || tag == kOscCleanId || tag == kFilterSmoothId
        || tag == kHostBpmId || tag == kBypassId) {
        if (s == "on" || s == "1") {
            valueNormalized = 1.0;
            return kResultOk;
        }
        if (s == "off" || s == "0") {
            valueNormalized = 0.0;
            return kResultOk;
        }
        return kResultFalse;
    }

    if (tag == kResamplingId) {
        for (int i = 0; i < 4; ++i) {
            if (s == lowerAscii(kResamplingNames[i]) || s == std::to_string(i)) {
                valueNormalized = static_cast<ParamValue>(i) / 3.0;
                return kResultOk;
            }
        }
        return kResultFalse;
    }

    if (tag == kMaxVoicesId) {
        char* end = nullptr;
        const long v = std::strtol(text, &end, 10);
        if (end == text)
            return kResultFalse;
        valueNormalized = normFromMaxVoices(static_cast<int>(std::max(-1L, std::min(v, 1000L))));
        return kResultOk;
    }

    if (isMidiParam(tag)) {
        char* end = nullptr;
        const long v = std::strtol(text, &end, 10);
        if (end == text)
            return kResultFalse;
        if (midiNumberForId(tag) == kPitchBend) {
            valueNormalized = static_cast<ParamValue>(clampInt(static_cast<int>(v), -8192, 8191) + 8192) / 16383.0;
        } else {
            valueNormalized = static_cast<ParamValue>(clampInt(static_cast<int>(v), 0, 127)) / 127.0;
        }
        return kResultOk;
    }

    if (tag >= 0 && tag < 256) {
        const infekt::PatchParamMeta& m = infekt::kPatchMeta[tag];
        const int steps = m.rawMax;

        if (m.enumNames && m.enumCount > 0) {
            for (int i = 0; i < m.enumCount; ++i) {
                if (s == lowerAscii(m.enumNames[i])) {
                    valueNormalized = steps > 0 ? static_cast<ParamValue>(i) / steps : 0.0;
                    return kResultOk;
                }
            }
        }
        if (m.kind == infekt::PK_OFFON || m.kind == infekt::PK_O3ON) {
            if (s == "on") {
                valueNormalized = 1.0;
                return kResultOk;
            }
            if (s == "off") {
                valueNormalized = 0.0;
                return kResultOk;
            }
        }
        if (m.kind == infekt::PK_SHAPE) {
            int plain = -1;
            if (s == "sine") plain = 0;
            else if (s == "saw") plain = 64;
            else if (s == "square" || s == "sqr") plain = 127;
            if (plain >= 0) {
                valueNormalized = steps > 0 ? static_cast<ParamValue>(plain) / steps : 0.0;
                return kResultOk;
            }
        }
        if (m.kind == infekt::PK_UNI && s == "off") {
            valueNormalized = 0.0;
            return kResultOk;
        }

        if (s.rfind("raw ", 0) == 0) {
            char* end = nullptr;
            const long raw = std::strtol(text + 4, &end, 10);
            if (end == text + 4)
                return kResultFalse;
            valueNormalized = static_cast<ParamValue>(
                clampInt(static_cast<int>(raw), 0, 127)) / 127.0;
            return kResultOk;
        }

        char* end = nullptr;
        const long v = std::strtol(text, &end, 10);
        if (end != text) {
            int plain = static_cast<int>(v);
            switch (m.kind) {
            case infekt::PK_BI:
            case infekt::PK_SEMI: plain += 64; break;
            case infekt::PK_BPM: plain -= 63; break;
            case infekt::PK_ROOM: plain -= 1; break;
            case infekt::PK_PLUS1: plain -= 1; break;
            case infekt::PK_UNI: plain -= 1; break;
            default: break;
            }
            plain = clampInt(plain, 0, steps);
            valueNormalized = steps > 0 ? static_cast<ParamValue>(plain) / steps : 0.0;
            return kResultOk;
        }
    }

    return kResultFalse;
}

tresult PLUGIN_API InfektProcessor::setState(IBStream* state)
{
    if (!state)
        return kResultFalse;

    /* Read what the stream holds, up to the current size: the codec accepts the
     * shorter pre-stable layouts (fewer engine globals) as well. */
    uint8_t data[infekt::PatchStateCodec::size()];
    int32 total = 0;
    while (total < static_cast<int32>(sizeof data)) {
        int32 read = 0;
        if (state->read(data + total, static_cast<int32>(sizeof data) - total, &read) != kResultOk
            || read <= 0)
            break;
        total += read;
    }

    infekt::PatchState patchState;
    if (!infekt::PatchStateCodec::decode(data, static_cast<std::size_t>(total), patchState))
        return kResultFalse;

    loadPatch(patchState.patch, patchState.sourceBank, patchState.sourceSlot);
    setParamNormalized(kReverbFullId, patchState.globals[0] ? 1.0 : 0.0);
    setParamNormalized(kOscCleanId, patchState.globals[1] ? 1.0 : 0.0);
    setParamNormalized(kFilterSmoothId, patchState.globals[2] ? 1.0 : 0.0);
    setParamNormalized(kMaxVoicesId, normFromMaxVoices(patchState.globals[3]));
    setParamNormalized(kResamplingId,
                       static_cast<ParamValue>(clampInt(patchState.globals[4], 0, 3)) / 3.0);
    setParamNormalized(kHostBpmId, patchState.globals[5] ? 1.0 : 0.0);
    setParamNormalized(kBypassId, patchState.bypass ? 1.0 : 0.0);
    return kResultOk;
}

tresult PLUGIN_API InfektProcessor::getState(IBStream* state)
{
    if (!state)
        return kResultFalse;

    infekt::PatchState patchState;
    getCurrentPatch(patchState.patch);
    patchState.globals = {
        static_cast<uint8_t>(getParamNormalized(kReverbFullId) > 0.5 ? 1 : 0),
        static_cast<uint8_t>(getParamNormalized(kOscCleanId) > 0.5 ? 1 : 0),
        static_cast<uint8_t>(getParamNormalized(kFilterSmoothId) > 0.5 ? 1 : 0),
        static_cast<uint8_t>(maxVoicesFromNorm(getParamNormalized(kMaxVoicesId))),
        static_cast<uint8_t>(normToMax(getParamNormalized(kResamplingId), 3)),
        static_cast<uint8_t>(getParamNormalized(kHostBpmId) > 0.5 ? 1 : 0)
    };
    patchState.bypass = static_cast<uint8_t>(getParamNormalized(kBypassId) > 0.5 ? 1 : 0);
    patchState.sourceBank = sourceBank_;
    patchState.sourceSlot = sourceSlot_;

    const auto data = infekt::PatchStateCodec::encode(patchState);
    int32 written = 0;
    state->write(const_cast<uint8_t*>(data.data()),
                 static_cast<int32>(data.size()), &written);
    return written == static_cast<int32>(data.size()) ? kResultOk : kResultFalse;
}

void InfektProcessor::gatherEvents(IEventList* list, infekt::MidiEvent* out, int maxEvents, int& count)
{
    count = 0;
    if (!list)
        return;
    const int32 n = list->getEventCount();
    for (int32 i = 0; i < n && count < maxEvents; ++i) {
        Event e{};
        if (list->getEvent(i, e) != kResultOk)
            continue;
        infekt::MidiEvent& m = out[count];
        m.sampleOffset = e.sampleOffset;
        switch (e.type) {
        case Event::kNoteOnEvent:
            m.status = static_cast<uint8_t>(0x90 | (e.noteOn.channel & 0x0F));
            m.d1 = e.noteOn.pitch & 0x7F;
            m.d2 = static_cast<uint8_t>(std::clamp<int>(
                static_cast<int>(std::lround(e.noteOn.velocity * 127.0f)), 1, 127));
            ++count;
            break;
        case Event::kNoteOffEvent:
            m.status = static_cast<uint8_t>(0x80 | (e.noteOff.channel & 0x0F));
            m.d1 = e.noteOff.pitch & 0x7F;
            m.d2 = static_cast<uint8_t>(std::clamp<int>(
                static_cast<int>(std::lround(e.noteOff.velocity * 127.0f)), 0, 127));
            ++count;
            break;
        case Event::kPolyPressureEvent:
            m.status = static_cast<uint8_t>(0xA0 | (e.polyPressure.channel & 0x0F));
            m.d1 = e.polyPressure.pitch & 0x7F;
            m.d2 = static_cast<uint8_t>(std::clamp<int>(
                static_cast<int>(std::lround(e.polyPressure.pressure * 127.0f)), 0, 127));
            ++count;
            break;
        default:
            break;
        }
    }
}

void InfektProcessor::clearBuffers(ProcessData& data) const
{
    if (!data.outputs)
        return;
    for (int32 b = 0; b < data.numOutputs; ++b) {
        auto& bus = data.outputs[b];
        if (bus.channelBuffers32)
            for (int32 c = 0; c < bus.numChannels; ++c) {
                float* out = bus.channelBuffers32[c];
                if (out)
                    std::fill(out, out + data.numSamples, 0.0f);
            }
        const int32 channels = bus.numChannels;
        bus.silenceFlags = channels >= 32
            ? 0xFFFFFFFFu
            : ((1u << channels) - 1u);
    }
}

tresult PLUGIN_API InfektProcessor::process(ProcessData& data)
{
    if (data.numSamples <= 0)
        return kResultOk;
    if (data.symbolicSampleSize != kSample32)
        return kResultFalse;

    if (!prepared_) {
        clearBuffers(data);
        return kResultOk;
    }

    if (data.inputParameterChanges) {
        const int32 n = data.inputParameterChanges->getParameterCount();
        for (int32 i = 0; i < n; ++i) {
            IParamValueQueue* q = data.inputParameterChanges->getParameterData(i);
            if (!q)
                continue;
            const int32 points = q->getPointCount();
            if (points <= 0)
                continue;
            ParamValue value = 0.0;
            int32 offset = 0;
            if (q->getPoint(points - 1, offset, value) == kResultTrue) {
                const ParamID id = q->getParameterId();
                if (SingleComponentEffect::setParamNormalized(id, value) == kResultOk)
                    applyParameterChange(id, value);
            }
        }
    }

    if (data.numOutputs < 1 || !data.outputs
        || data.outputs[0].numChannels < 2) {
        clearBuffers(data);
        return kResultOk;
    }

    if (bypass_.load(std::memory_order_relaxed)) {
        if (!lastBypass_) {
            host_.reset();
            lastBypass_ = true;
        }
        clearBuffers(data);
        return kResultOk;
    }
    if (lastBypass_) {
        host_.reset();
        lastBypass_ = false;
    }

    double hostBpm = 0.0;
    if (data.processContext
        && (data.processContext->state & ProcessContext::kTempoValid) != 0)
        hostBpm = data.processContext->tempo;
    host_.setHostTempo(hostBpm, getParamNormalized(kHostBpmId) > 0.5
                                   && hostBpm > 0.0);

    infekt::MidiEvent events[512];
    int eventCount = 0;
    gatherEvents(data.inputEvents, events, 512, eventCount);

    float* outL = data.outputs[0].channelBuffers32
        ? data.outputs[0].channelBuffers32[0] : nullptr;
    float* outR = data.outputs[0].channelBuffers32
        ? data.outputs[0].channelBuffers32[1] : nullptr;

    /* The engine's input: IN SELECT picks the left, the mono sum or the right
     * of the stereo input bus (IN MODE / IN RING act on it). */
    const float* inL = nullptr;
    const float* inR = nullptr;
    if (data.numInputs > 0 && data.inputs && data.inputs[0].numChannels > 0
        && data.inputs[0].channelBuffers32) {
        const auto& bus = data.inputs[0];
        inL = bus.channelBuffers32[0];
        inR = bus.numChannels > 1 ? bus.channelBuffers32[1] : inL;
        if (bus.silenceFlags & 1u)
            inL = nullptr;
        if (bus.silenceFlags & 2u)
            inR = (bus.numChannels > 1) ? nullptr : inL;
    }

    host_.process(inL, inR, outL, outR, data.numSamples, events, eventCount);
    data.outputs[0].silenceFlags = 0;
    return kResultOk;
}

} // namespace Vst
} // namespace Steinberg
