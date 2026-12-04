/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"

#include "engine_host.h"
#include "param_meta.h"
#include "patch/factory_bank.h"

namespace Steinberg {
namespace Vst {

class InfektProcessor : public SingleComponentEffect, public IMidiMapping {
public:
    static constexpr int8_t kSourceNone = -1;
    static constexpr int8_t kSourceFactoryA = 0;
    static constexpr int8_t kSourceFactoryB = 1;
    static constexpr int8_t kSourceInit = 2;

    InfektProcessor();
    ~InfektProcessor() override;

    static FUnknown* createInstance(void*) { return static_cast<IAudioProcessor*>(new InfektProcessor()); }

    tresult PLUGIN_API initialize(FUnknown* context) SMTG_OVERRIDE;
    tresult PLUGIN_API terminate() SMTG_OVERRIDE;
    tresult PLUGIN_API setActive(TBool state) SMTG_OVERRIDE;
    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) SMTG_OVERRIDE;
    tresult PLUGIN_API setProcessing(TBool state) SMTG_OVERRIDE;
    tresult PLUGIN_API process(ProcessData& data) SMTG_OVERRIDE;

    tresult PLUGIN_API canProcessSampleSize(int32 symbolicSampleSize) SMTG_OVERRIDE;
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* inputs, int32 numIns,
                                          SpeakerArrangement* outputs, int32 numOuts) SMTG_OVERRIDE;
    uint32 PLUGIN_API getLatencySamples() SMTG_OVERRIDE;
    uint32 PLUGIN_API getTailSamples() SMTG_OVERRIDE;

    IPlugView* PLUGIN_API createView(const char* name) SMTG_OVERRIDE;

    /* Patch loading for the GUI and the tests.  These are not VST3 calls. */
    bool loadPatch(const infekt::Patch& patch, int8_t sourceBank, int8_t sourceSlot);
    bool loadFactoryPatch(int bank, int slot);
    bool loadInitPatch();
    void getCurrentPatch(infekt::Patch& patch) const;
    const infekt::FactoryBank& factoryBank() const { return factory_; }

    tresult PLUGIN_API setState(IBStream* state) SMTG_OVERRIDE;
    tresult PLUGIN_API getState(IBStream* state) SMTG_OVERRIDE;

    tresult PLUGIN_API getMidiControllerAssignment(int32 busIndex, int16 midiChannel,
                                                   CtrlNumber midiControllerNumber,
                                                   ParamID& tag) SMTG_OVERRIDE;

    tresult PLUGIN_API setParamNormalized(ParamID tag, ParamValue value) SMTG_OVERRIDE;
    tresult PLUGIN_API getParamStringByValue(ParamID tag, ParamValue valueNormalized,
                                              String128 string) SMTG_OVERRIDE;
    tresult PLUGIN_API getParamValueByString(ParamID tag, TChar* string,
                                              ParamValue& valueNormalized) SMTG_OVERRIDE;

    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) SMTG_OVERRIDE;

    OBJ_METHODS(InfektProcessor, SingleComponentEffect)
    REFCOUNT_METHODS(SingleComponentEffect)

private:
    void addRawParameter(const char* name, ParamID id, int32 steps, double defaultNormalized,
                         int32 flags, UnitID unitId);
    void applyParameterChange(ParamID id, ParamValue value);
    void applyMidiParam(ParamID id, ParamValue value);
    bool isMidiParam(ParamID id) const;
    void gatherEvents(IEventList* list, infekt::MidiEvent* out, int maxEvents, int& count);
    void clearBuffers(ProcessData& data) const;

    infekt::EngineHost host_;
    infekt::FactoryBank factory_;
    bool factoryLoaded_ = false;
    std::array<std::atomic<uint8_t>, 8> shimmer_{};
    std::atomic<bool> bypass_{false};
    int8_t sourceBank_ = kSourceInit;
    int8_t sourceSlot_ = -1;

    double sampleRate_ = 44100.0;
    int32 maxBlockSize_ = 128;
    bool prepared_ = false;
    bool lastBypass_ = false;
};

} // namespace Vst
} // namespace Steinberg
