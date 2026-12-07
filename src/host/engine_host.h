/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

#include "resampler.h"
#include "synth.h"

namespace infekt {

struct MidiEvent {
    int32_t sampleOffset = 0;
    uint8_t status = 0;
    uint8_t d1 = 0;
    uint8_t d2 = 0;
};

/* One complete engine per plugin instance: a heap-allocated sy_synth (the
 * voices, the effects and the reverb's whole state included -- the engine's
 * sources keep no mutable statics). Nothing is shared between instances.
 *
 * The engine renders 128-frame blocks.  It runs at the hardware rate (44.1
 * kHz, the FM-1's: its reverb and shimmer count time in frames) and a sinc
 * resampler converts to and from the host rate; with resampling off it runs at
 * the host rate.  At 44.1 kHz nothing is converted either way. */
class EngineHost {
public:
    static constexpr double kHardwareRate = 44100.0;
    static constexpr int kBlockFrames = 128;

    EngineHost();
    ~EngineHost();

    EngineHost(const EngineHost&) = delete;
    EngineHost& operator=(const EngineHost&) = delete;

    bool valid() const { return synth_ != nullptr; }

    /* The latency the host is told, in host frames: one engine block (the
     * input reaches the engine a block late) plus the resamplers' look-ahead. */
    static int latencyFor(double hostRate, int resampling);
    int latencyFrames() const { return latencyFor(hostRate_, resampling()); }

    /* Allocates: call from the message / prepare thread, never while process()
     * runs. */
    void prepare(double hostRate);
    void reset();

    /* ResamplerMode (resampler.h).  Any thread; process() applies it at its next
     * call (a change of the engine rate starts the engine again). */
    void setResampling(int mode);
    int resampling() const { return resampling_.load(std::memory_order_relaxed); }
    double hostRate() const { return hostRate_; }
    double engineRate() const { return engineRate_.load(std::memory_order_relaxed); }

    void setPatch(const uint8_t* patch);
    void getPatch(uint8_t* patch) const;

    void setParam(int byte, int value);
    void setPatchByteFromMidi(int byte, int value);
    void setShimmer(const uint8_t* values);
    void setShimmer(const uint8_t* values, uint8_t wGlide);
    void setShimRoutes(const uint8_t* routes);
    void getShimRoutes(uint8_t* routes) const;
    uint8_t getWGlide() const;
    void setReverbFull(bool full);
    void setOscClean(bool clean);
    void setFilterSmooth(bool smooth);
    void setMaxVoices(int voices);
    int maxVoices() const { return maxVoices_.load(std::memory_order_relaxed); }

    /* Host BPM following: the engine's existing external-clock tempo path,
     * without the MIDI clock transport.  Any thread; process() applies it. */
    void setHostTempo(double bpm, bool active);

    /* Any thread: queued for the audio thread (the engine's MIDI queue itself
     * is not thread-safe). */
    void midi(uint8_t status, uint8_t d1, uint8_t d2);

    /* Counts the controller messages process() wrote into the patch bytes (a
     * controller 0..119 is a patch byte): a GUI or a parameter mirror reads the
     * bytes again when it changes. */
    uint32_t controllerEdits() const { return ccEdits_.load(std::memory_order_acquire); }

    void process(const float* inL, const float* inR,
                 float* outL, float* outR, int frames,
                 const MidiEvent* events, int eventCount);

private:
    void initEngine();
    void applyPendingResampling();
    void processDirect(const float* inL, const float* inR, float* outL, float* outR,
                       int frames, const MidiEvent* events, int eventCount, bool input);
    void processConverted(const float* inL, const float* inR, float* outL, float* outR,
                          int frames, const MidiEvent* events, int eventCount, bool input);
    void collectInput(float l, float r);
    void handleEvent(const MidiEvent& e);
    void queueMidiEvent(const MidiEvent& e);
    void pushMidiOverflow(const MidiEvent& e);
    bool dropOldestNonCriticalMidi();
    void drainMidiOverflow();
    void drainExternalMidi();
    void applyPendingPatch();
    void applyPendingParams();
    void applyPendingSwitches();
    void applyHostTempo();
    void clearOutput(float* outL, float* outR, int frames) const;

    std::unique_ptr<sy_synth> synth_;

    std::array<std::atomic<uint8_t>, 256> patch_{};
    std::atomic<uint32_t> patchVersion_{0};
    uint32_t appliedPatchVersion_ = 0;

    std::array<std::atomic<uint64_t>, 4> paramDirty_{};
    std::atomic<uint32_t> ccEdits_{0};

    std::array<std::atomic<uint8_t>, 8> shimmer_{};
    std::array<std::atomic<uint8_t>, 12> shimRoutes_{};
    std::atomic<uint8_t> wGlide_{5};
    std::atomic<bool> shimmerDirty_{false};
    std::atomic<bool> shimRoutesDirty_{false};
    std::atomic<bool> reverbFull_{false};
    std::atomic<bool> oscClean_{false};
    std::atomic<bool> filterSmooth_{false};
    std::atomic<int> maxVoices_{32};
    bool lastReverbFull_ = false;
    bool lastOscClean_ = false;
    bool lastFilterSmooth_ = false;
    int lastMaxVoices_ = 32;
    std::atomic<double> hostTempo_{0.0};
    std::atomic<bool> hostTempoActive_{false};
    bool lastHostTempoActive_ = false;

    static constexpr uint32_t kExternalMidiCapacity = 1024;
    std::array<MidiEvent, kExternalMidiCapacity> externalMidi_{};
    std::atomic<uint32_t> externalMidiWrite_{0};
    std::atomic<uint32_t> externalMidiRead_{0};

    /* Host events that did not fit in the engine's queue: drained after each
     * engine block.  Audio thread only. */
    static constexpr uint32_t kMidiOverflowCapacity = 2048;
    std::array<MidiEvent, kMidiOverflowCapacity> midiOverflow_{};
    uint32_t midiOverflowRead_ = 0;
    uint32_t midiOverflowWrite_ = 0;

    /* rates and resampling */
    double hostRate_ = kHardwareRate;
    std::atomic<double> engineRate_{kHardwareRate};
    std::atomic<int> resampling_{kResamplerHigh};
    int activeResampling_ = kResamplerHigh;   /* (the audio thread's) */
    bool convert_ = false;                     /* the engine rate is not the host's */
    SincKernel outKernels_[3];                 /* 44.1 kHz -> host, low / medium / high */
    SincKernel inKernels_[3];                  /* host -> 44.1 kHz */
    StreamResampler outRs_, inRs_;
    float blockL_[kBlockFrames]{};
    float blockR_[kBlockFrames]{};

    /* the direct path's output block */
    float fifoL_[kBlockFrames]{};
    float fifoR_[kBlockFrames]{};
    int fifoRead_ = 0;
    int fifoCount_ = 0;

    /* The input bus: the engine takes one mono-selected stereo input block; a
     * block is rendered from the 128 frames gathered before it (one block's
     * latency, matching the reported latency), so the host call's input is
     * collected in inAcc_ and swapped in when full. */
    float inBlockL_[kBlockFrames]{};
    float inBlockR_[kBlockFrames]{};
    float inAccL_[kBlockFrames]{};
    float inAccR_[kBlockFrames]{};
    int inFill_ = 0;
    bool lastInput_ = false;
};

} // namespace infekt
