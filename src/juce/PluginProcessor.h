/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "engine_host.h"
#include "patch/factory_bank.h"
#include "patch/patch_state.h"

namespace infekt {

class InfektJuceProcessor final : public juce::AudioProcessor,
                                  private juce::AudioProcessorValueTreeState::Listener,
                                  private juce::Timer,
                                  private juce::AsyncUpdater {
public:
    static constexpr int8_t kSourceNone = -1;
    static constexpr int8_t kSourceFactoryA = 0;
    static constexpr int8_t kSourceFactoryB = 1;
    static constexpr int8_t kSourceInit = 2;
    static constexpr int8_t kSourceUser = 3;

    InfektJuceProcessor();
    ~InfektJuceProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>& buffer,
                      juce::MidiBuffer& midiMessages) override;
    void processBlockBypassed(juce::AudioBuffer<float>& buffer,
                              juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "InfeKt-FM1"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override
    {
        Patch patch;
        getCurrentPatch(patch);
        /* Decay 127 holds; FREE shimmer can outlast any fixed tail. */
        if (patch.bytes[116] >= 127 || patch.shim[6] == 1)
            return std::numeric_limits<double>::max();
        return 10.0;
    }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Init Saw"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    juce::AudioProcessorParameter* getBypassParameter() const override;

    bool loadPatch(const Patch& patch, int8_t sourceBank, int8_t sourceSlot);
    void setPatchSource(int8_t sourceBank, int8_t sourceSlot);
    juce::File getUserPatchFile() const { return userPatchFile_; }
    void setUserPatchFile(const juce::File& file) { userPatchFile_ = file; }
    bool loadFactoryPatch(int bank, int slot);
    bool loadInitPatch();
    void getCurrentPatch(Patch& patch) const;
    const FactoryBank& factoryBank() const { return factory_; }
    int8_t getSourceBank() const { return sourceBank_; }
    int8_t getSourceSlot() const { return sourceSlot_; }

    /* for the GUI's status line and passive output meters */
    double hostSampleRate() const { return host_.hostRate(); }
    double engineSampleRate() const { return host_.engineRate(); }
    EngineHost::MeterReading outputMeter() const { return host_.meter(); }

    /* UI zoom session memory: 0 unset, 1 AUTO, 2..255 percent. */
    int editorScaleCode() const { return editorScaleCode_.load(); }
    void setEditorScaleCode(int code) { editorScaleCode_.store(code); }

    juce::AudioProcessorValueTreeState& parameters() { return apvts_; }

private:
    static juce::String patchId(int byte);
    static int patchByteFromId(const juce::String& id);
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void timerCallback() override;
    void handleAsyncUpdate() override;
    void updateReportedLatency();
    bool reportedLatencyForLimiter() const;
    void applyShimmer();
    void applyRoutes();
    void setIntParameter(const juce::String& id, int value);
    void setBoolParameter(const juce::String& id, bool value);
    int getIntParameter(const juce::String& id) const;
    bool getBoolParameter(const juce::String& id) const;
    int maxVoicesValue() const;
    int resamplingValue() const;
    void setMaxVoicesParameter(int voices);

    EngineHost host_;
    FactoryBank factory_;
    bool factoryLoaded_ = false;

    juce::AudioProcessorValueTreeState apvts_;

    std::array<std::atomic<uint8_t>, 8> shimmer_{};
    std::array<std::atomic<uint8_t>, 12> routes_{};
    std::atomic<uint8_t> wGlide_{5};
    std::atomic<bool> bypass_{false};
    int8_t sourceBank_ = kSourceInit;
    int8_t sourceSlot_ = -1;
    juce::File userPatchFile_;
    std::atomic<bool> loadingPatch_{false};
    std::atomic<bool> mirroring_{false};
    bool lastBypass_ = false;
    bool lastHostBypassed_ = false;
    std::atomic<bool> hostBpmSync_{false};
    std::atomic<int> editorScaleCode_{0};

    static constexpr std::size_t kMaxMidiEvents = 2048;
    std::vector<MidiEvent> midiEvents_;   /* reserved once; the audio thread only fills it */
    uint32_t seenControllerEdits_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(InfektJuceProcessor)
};

} // namespace infekt
