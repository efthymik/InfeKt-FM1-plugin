/* SPDX-License-Identifier: AGPL-3.0-only */
#include "PluginProcessor.h"

#include "AppSettings.h"
#include "InfektEditor.h"
#include "init_patch.h"
#include "param_meta.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace infekt {

namespace {

constexpr const char* kShimmerNames[8] = {
    "SHIM AMOUNT", "SHIM LAYERS", "SHIM GRAIN", "SHIM TONE",
    "SHIM MOD", "SHIM WIDTH", "SHIM TAIL", "SHIM SWELL"
};

void appendMidiEvents(const juce::MidiBuffer& midi,
                      std::vector<MidiEvent>& out)
{
    /* (out is reserved off the audio thread: events past its capacity are
     * dropped rather than allocated for) */
    out.clear();

    for (const auto metadata : midi) {
        if (out.size() == out.capacity())
            break;
        /* Only the short channel messages below are used.  Check the raw
         * status before constructing a MidiMessage: a SysEx message's
         * MidiMessage owns heap storage, and the audio thread must not
         * allocate. */
        if (metadata.numBytes < 2 || metadata.numBytes > 3 || metadata.data == nullptr)
            continue;
        const uint8_t status = static_cast<uint8_t>(metadata.data[0] & 0xF0);
        if (status != 0x90 && status != 0x80 && status != 0xB0
            && status != 0xE0 && status != 0xD0 && status != 0xA0)
            continue;
        const auto message = metadata.getMessage();
        const int channel = juce::jlimit(0, 15, message.getChannel() - 1);
        MidiEvent event;
        event.sampleOffset = metadata.samplePosition;

        if (message.isNoteOn()) {
            event.status = static_cast<uint8_t>(0x90 | channel);
            event.d1 = static_cast<uint8_t>(message.getNoteNumber() & 0x7F);
            event.d2 = static_cast<uint8_t>(juce::jlimit(
                1, 127, static_cast<int>(std::lround(message.getVelocity() * 127.0f))));
        } else if (message.isNoteOff()) {
            event.status = static_cast<uint8_t>(0x80 | channel);
            event.d1 = static_cast<uint8_t>(message.getNoteNumber() & 0x7F);
            event.d2 = static_cast<uint8_t>(juce::jlimit(
                0, 127, static_cast<int>(std::lround(message.getVelocity() * 127.0f))));
        } else if (message.isController()) {
            event.status = static_cast<uint8_t>(0xB0 | channel);
            event.d1 = static_cast<uint8_t>(message.getControllerNumber() & 0x7F);
            event.d2 = static_cast<uint8_t>(message.getControllerValue() & 0x7F);
        } else if (message.isPitchWheel()) {
            const int value = message.getPitchWheelValue();
            event.status = static_cast<uint8_t>(0xE0 | channel);
            event.d1 = static_cast<uint8_t>(value & 0x7F);
            event.d2 = static_cast<uint8_t>((value >> 7) & 0x7F);
        } else if (message.isChannelPressure()) {
            event.status = static_cast<uint8_t>(0xD0 | channel);
            event.d1 = static_cast<uint8_t>(message.getChannelPressureValue() & 0x7F);
        } else if (message.isAftertouch()) {
            event.status = static_cast<uint8_t>(0xA0 | channel);
            event.d1 = static_cast<uint8_t>(message.getNoteNumber() & 0x7F);
            event.d2 = static_cast<uint8_t>(message.getAfterTouchValue() & 0x7F);
        } else {
            continue;
        }

        out.push_back(event);
    }
}

/* Sets an atomic flag for a scope (the parameter listener may run on the audio
 * thread while the message thread loads a patch). */
struct FlagGuard {
    explicit FlagGuard(std::atomic<bool>& flag) : flag_(flag) { flag_.store(true); }
    ~FlagGuard() { flag_.store(false); }
    FlagGuard(const FlagGuard&) = delete;
    FlagGuard& operator=(const FlagGuard&) = delete;
    std::atomic<bool>& flag_;
};

} // namespace

juce::String InfektJuceProcessor::patchId(int byte)
{
    return "p" + juce::String(byte).paddedLeft('0', 3);
}

int InfektJuceProcessor::patchByteFromId(const juce::String& id)
{
    /* No substring: host automation calls this on the audio thread. */
    if (id.length() != 4 || id[0] != 'p')
        return -1;
    int byte = 0;
    for (int i = 1; i < 4; ++i) {
        const auto c = id[i];
        if (c < '0' || c > '9')
            return -1;
        byte = byte * 10 + static_cast<int>(c - '0');
    }
    return byte >= 0 && byte < 256 ? byte : -1;
}

juce::AudioProcessorValueTreeState::ParameterLayout
InfektJuceProcessor::createLayout()
{
    using namespace juce;
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    Layout layout;
    const auto settings = gui::paths::loadAppSettings();

    for (int b = 0; b < 256; ++b) {
        const PatchParamMeta& meta = kPatchMeta[b];
        layout.add(std::make_unique<AudioParameterInt>(
            ParameterID{patchId(b), 1}, meta.name, 0, 127, meta.defaultValue));
    }

    for (int i = 0; i < 8; ++i) {
        layout.add(std::make_unique<AudioParameterInt>(
            ParameterID{"s" + String(i), 1}, kShimmerNames[i], 0, 127,
            kShimDefaults[i]));
    }

    layout.add(std::make_unique<AudioParameterInt>(
        ParameterID{"wglide", 1}, "SHIM W GLIDE", 0, 15, kShimDefaultWGlide));

    for (int i = 0; i < 12; ++i) {
        layout.add(std::make_unique<AudioParameterInt>(
            ParameterID{"r" + String(i), 1}, "SHIM ROUTE " + String(i + 1),
            0, 2, 0));
    }

    layout.add(std::make_unique<AudioParameterBool>(
        ParameterID{"reverbFull", 1}, "Reverb Full", settings.reverbFullDefault));
    layout.add(std::make_unique<AudioParameterBool>(
        ParameterID{"oscClean", 1}, "Osc Clean", settings.oscCleanDefault));
    layout.add(std::make_unique<AudioParameterBool>(
        ParameterID{"filterSmooth", 1}, "Filter Smooth", settings.filterSmoothDefault));
    layout.add(std::make_unique<AudioParameterBool>(
        ParameterID{"limiter", 1}, "Limiter", settings.limiterDefault,
        AudioParameterBoolAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterInt>(
        ParameterID{"maxVoices", 1}, "Max Voices", 1, 128, 32));
    layout.add(std::make_unique<AudioParameterChoice>(
        ParameterID{"resampler", 1}, "Resampling",
        StringArray{"Off", "Low", "Medium", "High"},
        juce::jlimit(0, 3, settings.resamplerDefault),
        AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterBool>(
        ParameterID{"hostBpm", 1}, "Host BPM Sync", false,
        AudioParameterBoolAttributes().withAutomatable(false)));
    layout.add(std::make_unique<AudioParameterBool>(
        ParameterID{"bypass", 1}, "Bypass", false));

    return layout;
}

InfektJuceProcessor::InfektJuceProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "PARAMETERS", createLayout())
{
    factoryLoaded_ = factory_.loadEmbedded();
    host_.setReverbFull(getBoolParameter("reverbFull"));
    host_.setOscClean(getBoolParameter("oscClean"));
    host_.setFilterSmooth(getBoolParameter("filterSmooth"));
    host_.setLimiter(getBoolParameter("limiter"));
    updateReportedLatency();

    for (int i = 0; i < 8; ++i)
        shimmer_[static_cast<std::size_t>(i)].store(kShimDefaults[i]);
    for (auto& route : routes_)
        route.store(0);
    wGlide_.store(kShimDefaultWGlide);

    for (int b = 0; b < 256; ++b)
        apvts_.addParameterListener(patchId(b), this);
    for (int i = 0; i < 8; ++i)
        apvts_.addParameterListener("s" + juce::String(i), this);
    apvts_.addParameterListener("wglide", this);
    for (int i = 0; i < 12; ++i)
        apvts_.addParameterListener("r" + juce::String(i), this);
    apvts_.addParameterListener("reverbFull", this);
    apvts_.addParameterListener("oscClean", this);
    apvts_.addParameterListener("filterSmooth", this);
    apvts_.addParameterListener("limiter", this);
    apvts_.addParameterListener("maxVoices", this);
    apvts_.addParameterListener("resampler", this);
    apvts_.addParameterListener("hostBpm", this);
    apvts_.addParameterListener("bypass", this);

    midiEvents_.reserve(kMaxMidiEvents);
    startTimerHz(15);
}

InfektJuceProcessor::~InfektJuceProcessor()
{
    stopTimer();
}

void InfektJuceProcessor::timerCallback()
{
    /* A MIDI controller 0..119 the engine took is a patch byte: show it in the
     * parameters (the GUI, the host) without sending it to the engine again. */
    const uint32_t edits = host_.controllerEdits();
    if (edits == seenControllerEdits_)
        return;
    seenControllerEdits_ = edits;

    uint8_t bytes[256];
    host_.getPatch(bytes);
    const FlagGuard guard(mirroring_);
    for (int b = 0; b < 120; ++b) {
        if (getIntParameter(patchId(b)) != bytes[b])
            setIntParameter(patchId(b), bytes[b]);
    }
}

void InfektJuceProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    host_.setResampling(resamplingValue());
    host_.setMaxVoices(maxVoicesValue());
    host_.setReverbFull(getBoolParameter("reverbFull"));
    host_.setOscClean(getBoolParameter("oscClean"));
    host_.setFilterSmooth(getBoolParameter("filterSmooth"));
    host_.setLimiter(getBoolParameter("limiter"));
    host_.prepare(sampleRate);
    updateReportedLatency();
}

void InfektJuceProcessor::releaseResources()
{
    host_.reset();
}

void InfektJuceProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                       juce::MidiBuffer& midiMessages)
{
    /* MIDI is not processed while bypassed; reset the engine when the bypass
     * changes so a note held across it cannot keep sounding. */
    if (lastHostBypassed_) {
        host_.reset();
        lastHostBypassed_ = false;
    }
    const bool bypassed = bypass_.load(std::memory_order_relaxed);
    if (bypassed || buffer.getNumChannels() < 2) {
        if (bypassed && !lastBypass_) {
            host_.reset();
            lastBypass_ = true;
        }
        buffer.clear();
        host_.resetMeter();
        return;
    }
    if (lastBypass_) {
        host_.reset();
        lastBypass_ = false;
    }

    /* The main input and output share the buffer's channels: the engine reads
     * the input before it writes the output (EngineHost::process). */
    const int inputChannels = getTotalNumInputChannels();
    const float* inL = inputChannels > 0 ? buffer.getReadPointer(0) : nullptr;
    const float* inR = inputChannels > 1 ? buffer.getReadPointer(1) : inL;

    std::vector<MidiEvent>& events = midiEvents_;
    appendMidiEvents(midiMessages, events);

    double hostBpm = 0.0;
    const bool bpmSync = hostBpmSync_.load(std::memory_order_relaxed);
    if (bpmSync) {
        if (auto* playHead = getPlayHead()) {
            if (const auto position = playHead->getPosition()) {
                if (const auto bpm = position->getBpm())
                    hostBpm = *bpm;
            }
        }
    }
    host_.setHostTempo(hostBpm, bpmSync && hostBpm > 0.0);

    host_.process(inL, inR,
                  buffer.getWritePointer(0), buffer.getWritePointer(1),
                  buffer.getNumSamples(),
                  events.data(), static_cast<int>(events.size()));
}

void InfektJuceProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer,
                                               juce::MidiBuffer& /*midi*/)
{
    if (!lastHostBypassed_) {
        host_.reset();
        lastHostBypassed_ = true;
    }
    buffer.clear();
    host_.resetMeter();
}

juce::AudioProcessorEditor* InfektJuceProcessor::createEditor()
{
    return new gui::InfektEditor(*this);
}

void InfektJuceProcessor::parameterChanged(const juce::String& parameterID,
                                           float newValue)
{
    if (loadingPatch_ || mirroring_)
        return;

    const int byte = patchByteFromId(parameterID);
    if (byte >= 0) {
        host_.setParam(byte, static_cast<int>(std::lround(newValue)));
        return;
    }

    if (parameterID.length() == 2 && parameterID[0] == 's') {
        const int index = parameterID[1] - '0';
        if (index >= 0 && index < 8) {
            shimmer_[static_cast<std::size_t>(index)].store(
                static_cast<uint8_t>(juce::jlimit(
                    0, 127, static_cast<int>(std::lround(newValue)))));
            applyShimmer();
        }
        return;
    }

    if (parameterID == "wglide") {
        wGlide_.store(static_cast<uint8_t>(juce::jlimit(
            0, 15, static_cast<int>(std::lround(newValue)))));
        applyShimmer();
        return;
    }

    if (parameterID.length() >= 2 && parameterID[0] == 'r') {
        bool numeric = true;
        int index = 0;
        for (int i = 1; i < parameterID.length(); ++i) {
            const auto c = parameterID[i];
            if (c < '0' || c > '9') {
                numeric = false;
                break;
            }
            index = index * 10 + static_cast<int>(c - '0');
        }
        if (numeric) {
            if (index >= 0 && index < 12) {
                routes_[static_cast<std::size_t>(index)].store(
                    static_cast<uint8_t>(juce::jlimit(
                        0, 2, static_cast<int>(std::lround(newValue)))));
                applyRoutes();
            }
            return;
        }
    }

    if (parameterID == "reverbFull") {
        host_.setReverbFull(newValue > 0.5f);
    } else if (parameterID == "oscClean") {
        host_.setOscClean(newValue > 0.5f);
    } else if (parameterID == "filterSmooth") {
        host_.setFilterSmooth(newValue > 0.5f);
    } else if (parameterID == "limiter") {
        host_.setLimiter(newValue > 0.5f);
        /* Not automatable, so normally the message thread; guard anyway. */
        updateReportedLatency();
    } else if (parameterID == "maxVoices") {
        host_.setMaxVoices(maxVoicesValue());
    } else if (parameterID == "resampler") {
        /* (not automatable: the message thread; the engine applies it at its
         * next block) */
        host_.setResampling(resamplingValue());
        updateReportedLatency();
    } else if (parameterID == "hostBpm") {
        hostBpmSync_.store(newValue > 0.5f, std::memory_order_relaxed);
    } else if (parameterID == "bypass") {
        bypass_.store(newValue > 0.5f, std::memory_order_relaxed);
    }
}

void InfektJuceProcessor::applyShimmer()
{
    uint8_t values[8];
    for (int i = 0; i < 8; ++i)
        values[i] = shimmer_[static_cast<std::size_t>(i)].load();
    host_.setShimmer(values, wGlide_.load());
}

void InfektJuceProcessor::applyRoutes()
{
    uint8_t values[12];
    for (int i = 0; i < 12; ++i)
        values[i] = routes_[static_cast<std::size_t>(i)].load();
    host_.setShimRoutes(values);
}

void InfektJuceProcessor::setIntParameter(const juce::String& id, int value)
{
    if (auto* parameter = apvts_.getParameter(id)) {
        const int current = static_cast<int>(std::lround(
            parameter->convertFrom0to1(parameter->getValue())));
        if (current == value)
            return;
        parameter->setValueNotifyingHost(parameter->convertTo0to1(
            static_cast<float>(value)));
    }
}

void InfektJuceProcessor::setBoolParameter(const juce::String& id, bool value)
{
    if (auto* parameter = apvts_.getParameter(id)) {
        const bool current = parameter->getValue() > 0.5f;
        if (current == value)
            return;
        parameter->setValueNotifyingHost(value ? 1.0f : 0.0f);
    }
}

int InfektJuceProcessor::getIntParameter(const juce::String& id) const
{
    if (auto* value = apvts_.getRawParameterValue(id))
        return static_cast<int>(std::lround(value->load()));
    return 0;
}

int InfektJuceProcessor::maxVoicesValue() const
{
    if (auto* p = dynamic_cast<const juce::AudioParameterInt*>(
            apvts_.getParameter("maxVoices")))
        return p->get();
    return 32;
}

int InfektJuceProcessor::resamplingValue() const
{
    if (auto* p = dynamic_cast<const juce::AudioParameterChoice*>(
            apvts_.getParameter("resampler")))
        return p->getIndex();
    return kResamplerHigh;
}

void InfektJuceProcessor::setMaxVoicesParameter(int voices)
{
    if (auto* p = apvts_.getParameter("maxVoices"))
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(voices)));
}

bool InfektJuceProcessor::getBoolParameter(const juce::String& id) const
{
    if (auto* value = apvts_.getRawParameterValue(id))
        return value->load() > 0.5f;
    return false;
}

bool InfektJuceProcessor::loadPatch(const Patch& patch, int8_t sourceBank,
                                    int8_t sourceSlot)
{
    /* A new patch has no user file until its caller says which one it came
     * from (the browser, the stepping arrows, an import). */
    userPatchFile_ = juce::File();
    const FlagGuard guard(loadingPatch_);

    host_.setPatch(patch.bytes.data());
    host_.setShimmer(patch.shim.data(), patch.wGlide);
    host_.setShimRoutes(patch.routes.data());

    for (int i = 0; i < 8; ++i)
        shimmer_[static_cast<std::size_t>(i)].store(
            patch.shim[static_cast<std::size_t>(i)]);
    for (int i = 0; i < 12; ++i)
        routes_[static_cast<std::size_t>(i)].store(
            patch.routes[static_cast<std::size_t>(i)]);
    wGlide_.store(patch.wGlide);

    for (int b = 0; b < 256; ++b)
        setIntParameter(patchId(b), patch.bytes[static_cast<std::size_t>(b)]);
    for (int i = 0; i < 8; ++i)
        setIntParameter("s" + juce::String(i),
                        patch.shim[static_cast<std::size_t>(i)]);
    setIntParameter("wglide", patch.wGlide);
    for (int i = 0; i < 12; ++i)
        setIntParameter("r" + juce::String(i),
                        patch.routes[static_cast<std::size_t>(i)]);

    sourceBank_ = sourceBank;
    sourceSlot_ = sourceSlot;
    return true;
}

void InfektJuceProcessor::setPatchSource(int8_t sourceBank, int8_t sourceSlot)
{
    sourceBank_ = sourceBank;
    sourceSlot_ = sourceSlot;
}

bool InfektJuceProcessor::loadFactoryPatch(int bank, int slot)
{
    if (!factoryLoaded_ || bank < 0 || bank > 1 || slot < 0 || slot > 127)
        return false;

    const auto& source = factory_.bank(bank);
    if (!source.present[static_cast<std::size_t>(slot)])
        return false;

    return loadPatch(source.slots[static_cast<std::size_t>(slot)],
                     static_cast<int8_t>(bank), static_cast<int8_t>(slot));
}

bool InfektJuceProcessor::loadInitPatch()
{
    Patch patch;
    std::copy(INIT_PATCH, INIT_PATCH + 256, patch.bytes.begin());
    for (int i = 0; i < 8; ++i)
        patch.shim[static_cast<std::size_t>(i)] = kShimDefaults[i];
    patch.routes = {};
    patch.wGlide = kShimDefaultWGlide;
    patch.hasExtension = false;
    return loadPatch(patch, kSourceInit, -1);
}

void InfektJuceProcessor::getCurrentPatch(Patch& patch) const
{
    /* The engine host's bytes are canonical: they hold a MIDI controller's
     * edit before the parameters mirror it. */
    host_.getPatch(patch.bytes.data());
    for (int i = 0; i < 8; ++i)
        patch.shim[static_cast<std::size_t>(i)] = shimmer_[static_cast<std::size_t>(i)].load();
    for (int i = 0; i < 12; ++i)
        patch.routes[static_cast<std::size_t>(i)] = routes_[static_cast<std::size_t>(i)].load();
    patch.wGlide = wGlide_.load();
    patch.hasExtension = !patch.isDefaultExtension();
}

void InfektJuceProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    PatchState state;
    getCurrentPatch(state.patch);
    state.globals = {
        static_cast<uint8_t>(getBoolParameter("reverbFull") ? 1 : 0),
        static_cast<uint8_t>(getBoolParameter("oscClean") ? 1 : 0),
        static_cast<uint8_t>(getBoolParameter("filterSmooth") ? 1 : 0),
        static_cast<uint8_t>(maxVoicesValue()),
        static_cast<uint8_t>(resamplingValue()),
        static_cast<uint8_t>(getBoolParameter("hostBpm") ? 1 : 0),
        static_cast<uint8_t>(getBoolParameter("limiter") ? 1 : 0)
    };
    state.bypass = static_cast<uint8_t>(getBoolParameter("bypass") ? 1 : 0);
    state.sourceBank = sourceBank_;
    state.sourceSlot = sourceSlot_;

    const auto data = PatchStateCodec::encode(state);
    destData.replaceAll(data.data(), data.size());
}

void InfektJuceProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    PatchState state;
    if (!PatchStateCodec::decode(static_cast<const uint8_t*>(data),
                                 static_cast<std::size_t>(sizeInBytes), state)) {
        return;
    }

    loadPatch(state.patch, state.sourceBank, state.sourceSlot);
    setBoolParameter("reverbFull", state.globals[0] != 0);
    setBoolParameter("oscClean", state.globals[1] != 0);
    setBoolParameter("filterSmooth", state.globals[2] != 0);
    const int voices = juce::jlimit(1, 128, state.globals[3] == 0
                                               ? 1 : static_cast<int>(state.globals[3]));
    setMaxVoicesParameter(voices);
    host_.setMaxVoices(maxVoicesValue());
    const int rs = juce::jlimit(0, 3, static_cast<int>(state.globals[4]));
    setIntParameter("resampler", rs);
    host_.setResampling(rs);
    setBoolParameter("hostBpm", state.globals[5] != 0);
    setBoolParameter("limiter", state.globals[6] != 0);
    setBoolParameter("bypass", state.bypass != 0);
    updateReportedLatency();
}

bool InfektJuceProcessor::reportedLatencyForLimiter() const
{
    return getBoolParameter("limiter");
}

void InfektJuceProcessor::updateReportedLatency()
{
    const int latency = EngineHost::latencyFor(
        host_.hostRate(), resamplingValue(), reportedLatencyForLimiter());
    if (latency == getLatencySamples())
        return;
    /* (a host can set a parameter off the message thread) */
    if (juce::MessageManager::existsAndIsCurrentThread())
        setLatencySamples(latency);
    else
        triggerAsyncUpdate();
}

void InfektJuceProcessor::handleAsyncUpdate()
{
    setLatencySamples(EngineHost::latencyFor(
        host_.hostRate(), resamplingValue(), reportedLatencyForLimiter()));
}

bool InfektJuceProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    const auto input = layouts.getMainInputChannelSet();
    return input.isDisabled() || input == juce::AudioChannelSet::mono()
        || input == juce::AudioChannelSet::stereo();
}

juce::AudioProcessorParameter* InfektJuceProcessor::getBypassParameter() const
{
    return apvts_.getParameter("bypass");
}

} // namespace infekt

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new infekt::InfektJuceProcessor();
}
