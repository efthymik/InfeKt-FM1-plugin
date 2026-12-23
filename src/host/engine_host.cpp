/* SPDX-License-Identifier: AGPL-3.0-only */
#include "engine_host.h"
#include "init_patch.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace infekt {

namespace {
constexpr int kBlock = 128;
constexpr uint8_t kShimDefaults[8] = {0, 0, 100, 64, 0, 0, 0, 57};
/* A host must not be able to drive the sinc design into huge/NaN values. */
constexpr double kMinHostRate = 8000.0;
constexpr double kMaxHostRate = 768000.0;
bool usableHostRate(double rate)
{
    return std::isfinite(rate) && rate >= kMinHostRate && rate <= kMaxHostRate;
}
constexpr double kMinHostBpm = 1.0;
constexpr double kMaxHostBpm = 1000.0;

/* Fixed output-limiter constants: -0.3 dBFS ceiling, 3 dB soft knee, 1.3 ms
 * look-ahead (capped at 1.5 ms), 100 ms release and a 5 ms on/off crossfade. */
constexpr double kLimiterLookaheadSeconds = 0.0013;
constexpr double kLimiterMaxLookaheadSeconds = 0.0015;
constexpr double kLimiterReleaseSeconds = 0.100;
constexpr double kLimiterFadeSeconds = 0.005;
constexpr float kLimiterCeiling = 0.9660508632659912f;
constexpr float kLimiterThreshold = 0.6839116215705872f;
constexpr float kLimiterDelta = kLimiterCeiling - kLimiterThreshold;

bool midiIsCritical(const MidiEvent& e)
{
    const uint8_t type = e.status & 0xF0;
    if (type == 0x80) return true;                       /* note-off */
    if (type == 0x90 && e.d2 == 0) return true;          /* note-on velocity 0 */
    if (type == 0xB0) {
        if (e.d1 == 120 || e.d1 == 121 || e.d1 == 123) return true;   /* all sound off / reset controllers / all notes off */
        if (e.d1 == 64 && e.d2 < 64) return true;        /* sustain pedal released */
    }
    return e.status == 0xFF;                             /* reset */
}

/* PART VOL is not a plugin control: byte 7 is opaque preserved patch data
 * and CC 7 must not reach the engine's hidden part volume. */
bool isPartVolumeController(const MidiEvent& e)
{
    return (e.status & 0xF0) == 0xB0 && e.d1 == 7;
}
}

EngineHost::EngineHost()
{
    for (int i = 0; i < 256; ++i)
        patch_[i].store(INIT_PATCH[i], std::memory_order_relaxed);
    patchVersion_.store(1, std::memory_order_relaxed);

    for (auto& d : paramDirty_)
        d.store(0, std::memory_order_relaxed);

    for (int i = 0; i < 8; ++i)
        shimmer_[i].store(kShimDefaults[i], std::memory_order_relaxed);
    for (auto& route : shimRoutes_)
        route.store(0, std::memory_order_relaxed);
    wGlide_.store(5, std::memory_order_relaxed);
    shimmerDirty_.store(false, std::memory_order_relaxed);
    shimRoutesDirty_.store(false, std::memory_order_relaxed);
}

EngineHost::~EngineHost()
{
    if (synth_)
        sy_all_off(synth_.get());
    synth_.reset();
}

int EngineHost::lookaheadFrames(double hostRate)
{
    if (!usableHostRate(hostRate))
        hostRate = kHardwareRate;
    const int wanted = static_cast<int>(std::lround(hostRate * kLimiterLookaheadSeconds));
    const int cap = static_cast<int>(std::floor(hostRate * kLimiterMaxLookaheadSeconds));
    const int frames = std::min(wanted, cap);
    return std::max(1, std::min(frames, kMaxLookaheadFrames));
}

int EngineHost::latencyFor(double hostRate, int resampling, bool limiterEnabled)
{
    if (!usableHostRate(hostRate))
        hostRate = kHardwareRate;
    const int base = [&]() {
        if (resampling <= kResamplerOff || hostRate == kHardwareRate)
            return kBlock;
        /* the input waits for the input resampler's look-ahead (host frames)
         * and one engine block; the output resampler renders its look-ahead
         * (engine frames) ahead of the output */
        const SincDesign out = designSinc(kHardwareRate, hostRate, resampling);
        const SincDesign in = designSinc(hostRate, kHardwareRate, resampling);
        const double frames = (kBlock + out.half) * (hostRate / kHardwareRate) + in.half;
        return static_cast<int>(std::lround(frames));
    }();
    return base + (limiterEnabled ? lookaheadFrames(hostRate) : 0);
}

void EngineHost::setResampling(int mode)
{
    if (mode < kResamplerOff)
        mode = kResamplerOff;
    if (mode > kResamplerHigh)
        mode = kResamplerHigh;
    resampling_.store(mode, std::memory_order_relaxed);
}

void EngineHost::prepare(double sampleRate)
{
    if (!usableHostRate(sampleRate))
        sampleRate = kHardwareRate;
    hostRate_ = sampleRate;
    resetLimiterState();

    /* One whole engine per instance and the resamplers' tables for every
     * quality; allocation happens here (the message / prepare thread), never
     * on the audio thread. */
    synth_.reset(new sy_synth{});
    int outHalf = 2, inHalf = 2;
    if (hostRate_ != kHardwareRate) {   /* (at 44.1 kHz nothing is ever converted) */
        for (int q = 0; q < 3; ++q) {
            outKernels_[q].build(kHardwareRate, hostRate_, q + 1);
            inKernels_[q].build(hostRate_, kHardwareRate, q + 1);
            outHalf = std::max(outHalf, outKernels_[q].halfWidth());
            inHalf = std::max(inHalf, inKernels_[q].halfWidth());
        }
    }
    outRs_.allocate(outHalf, kBlock);
    inRs_.allocate(inHalf, 1);

    activeResampling_ = resampling_.load(std::memory_order_relaxed);
    initEngine();
}

void EngineHost::initEngine()
{
    /* (no allocation: process() calls this when the engine rate changes) */
    const int mode = activeResampling_;
    const double rate = mode == kResamplerOff ? hostRate_ : kHardwareRate;
    convert_ = rate != hostRate_;
    engineRate_.store(rate, std::memory_order_relaxed);

    sy_init(synth_.get(), static_cast<float>(rate));

    /* The plugin is a desktop instrument: no reference's two-block note latency. */
    synth_->opt = 0;
    /* The plugin's signal path stays floating point and unclipped: the DAW /
     * master / DAC is the only place that clips.  (sy_init turns the engine's
     * hard clip on for the firmware/oracle CLI; never turn it back on here.) */
    synth_->clip_in_render = 0;
    synth_->channel = -1;
    synth_->max_voices = 32;      /* default; the pool bound is SY_MAX_VOICES (128), the MAX VOICES parameter may lower it */
    synth_->uni_max = 12;
    synth_->uni_mono = 12;
    synth_->uni_auto = 0;
    synth_->uni_steal = 1;
    synth_->osc_clean = oscClean_.load(std::memory_order_relaxed) ? 1.f : 0.f;
    synth_->flt_sm = filterSmooth_.load(std::memory_order_relaxed) ? 1 : 0;
    synth_->xclk_ul = 1;          /* host clock only: the arpeggiator never locks to MIDI clock ticks */
    const int voices = maxVoices_.load(std::memory_order_relaxed);
    sy_set_max_voices(synth_.get(), voices);
    lastMaxVoices_ = voices;

    hyb_rv_set_full(synth_.get(), reverbFull_.load(std::memory_order_relaxed) ? 1 : 0);
    uint8_t shim[8];
    for (int i = 0; i < 8; ++i)
        shim[i] = shimmer_[i].load(std::memory_order_relaxed);
    const uint8_t wGlide = wGlide_.load(std::memory_order_relaxed) & 0x0F;
    shim[6] = static_cast<uint8_t>((shim[6] & 1) | (((wGlide ^ 5) & 0x0F) << 1));
    hyb_rv_shim(synth_.get(), shim);
    for (int i = 0; i < 12; ++i) {
        const uint8_t route = shimRoutes_[i].load(std::memory_order_relaxed);
        synth_->shx_rt[i] = route <= 2 ? route : 0;
    }
    lastReverbFull_ = reverbFull_.load(std::memory_order_relaxed);
    lastOscClean_ = oscClean_.load(std::memory_order_relaxed);
    lastFilterSmooth_ = filterSmooth_.load(std::memory_order_relaxed);

    fifoRead_ = 0;
    fifoCount_ = 0;
    inFill_ = 0;
    lastInput_ = false;
    lastHostTempoActive_ = false;
    externalMidiRead_.store(0, std::memory_order_relaxed);
    externalMidiWrite_.store(0, std::memory_order_relaxed);
    midiOverflowRead_ = midiOverflowWrite_ = 0;
    std::memset(inBlockL_, 0, sizeof inBlockL_);
    std::memset(inBlockR_, 0, sizeof inBlockR_);
    std::memset(inAccL_, 0, sizeof inAccL_);
    std::memset(inAccR_, 0, sizeof inAccR_);
    if (convert_) {
        outRs_.configure(&outKernels_[mode - 1], kHardwareRate, hostRate_);
        inRs_.configure(&inKernels_[mode - 1], hostRate_, kHardwareRate);
    }
    appliedPatchVersion_ = 0;
    applyPendingPatch();
    applyPendingSwitches();
    resetLimiterState();
    resetMeter();
}

void EngineHost::resetLimiterState()
{
    const double rate = hostRate_ > 0.0 ? hostRate_ : kHardwareRate;
    limiterDelayFrames_ = lookaheadFrames(rate);
    limiterAttackStep_ = 1.0f / static_cast<float>(limiterDelayFrames_);
    limiterHoldFrames_ = static_cast<uint32_t>(limiterDelayFrames_);
    limiterHold_ = 0;
    limiterReleaseCoef_ = static_cast<float>(
        1.0 - std::exp(-1.0 / (rate * kLimiterReleaseSeconds)));
    limiterFadeStep_ = static_cast<float>(1.0 / (rate * kLimiterFadeSeconds));
    limiterTarget_ = limiter_.load(std::memory_order_relaxed);
    limiterMix_ = limiterTarget_ ? 1.0f : 0.0f;
    limiterGain_ = 1.0f;
    limiterDelayWrite_ = 0;
    std::memset(limiterDelayL_, 0, sizeof limiterDelayL_);
    std::memset(limiterDelayR_, 0, sizeof limiterDelayR_);
    for (float& r : limiterReq_)
        r = 1.0f;
}

void EngineHost::applyPendingResampling()
{
    const int mode = resampling_.load(std::memory_order_relaxed);
    if (mode == activeResampling_)
        return;
    activeResampling_ = mode;

    const double rate = mode == kResamplerOff ? hostRate_ : kHardwareRate;
    if (rate != engineRate_.load(std::memory_order_relaxed)) {
        /* the engine rate changes: the engine starts again at the new rate
         * (the notes stop; the patch and the settings are applied again) */
        initEngine();
        return;
    }
    if (convert_) {
        /* the same rates, another quality: the converters start again */
        outRs_.configure(&outKernels_[mode - 1], kHardwareRate, hostRate_);
        inRs_.configure(&inKernels_[mode - 1], hostRate_, kHardwareRate);
    }
}

void EngineHost::reset()
{
    if (!synth_)
        return;
    sy_all_off(synth_.get());
    hyb_rv_reset(synth_.get());
    fifoRead_ = 0;
    fifoCount_ = 0;
    inFill_ = 0;
    lastInput_ = false;
    externalMidiRead_.store(0, std::memory_order_relaxed);
    externalMidiWrite_.store(0, std::memory_order_relaxed);
    midiOverflowRead_ = midiOverflowWrite_ = 0;
    std::memset(inBlockL_, 0, sizeof inBlockL_);
    std::memset(inBlockR_, 0, sizeof inBlockR_);
    std::memset(inAccL_, 0, sizeof inAccL_);
    std::memset(inAccR_, 0, sizeof inAccR_);
    outRs_.reset();
    inRs_.reset();
    resetLimiterState();
    resetMeter();
}

EngineHost::MeterReading EngineHost::meter() const
{
    MeterReading r;
    r.peakL = meterPeakL_.load(std::memory_order_relaxed);
    r.peakR = meterPeakR_.load(std::memory_order_relaxed);
    r.levelL = meterLevelL_.load(std::memory_order_relaxed);
    r.levelR = meterLevelR_.load(std::memory_order_relaxed);
    r.holdL = meterHoldL_.load(std::memory_order_relaxed);
    r.holdR = meterHoldR_.load(std::memory_order_relaxed);
    r.clipL = meterClipL_.load(std::memory_order_relaxed);
    r.clipR = meterClipR_.load(std::memory_order_relaxed);
    return r;
}

void EngineHost::resetMeter()
{
    meterLevelStateL_ = 0.0f;
    meterLevelStateR_ = 0.0f;
    meterHoldStateL_ = 0.0f;
    meterHoldStateR_ = 0.0f;
    meterHoldAgeL_ = 0;
    meterHoldAgeR_ = 0;
    meterPeakL_.store(0.0f, std::memory_order_relaxed);
    meterPeakR_.store(0.0f, std::memory_order_relaxed);
    meterLevelL_.store(0.0f, std::memory_order_relaxed);
    meterLevelR_.store(0.0f, std::memory_order_relaxed);
    meterHoldL_.store(0.0f, std::memory_order_relaxed);
    meterHoldR_.store(0.0f, std::memory_order_relaxed);
    meterClipL_.store(false, std::memory_order_relaxed);
    meterClipR_.store(false, std::memory_order_relaxed);
}

void EngineHost::setPatch(const uint8_t* patch)
{
    if (!patch)
        return;
    for (int i = 0; i < 256; ++i)
        patch_[i].store(patch[i], std::memory_order_relaxed);
    patchVersion_.fetch_add(1, std::memory_order_release);
}

void EngineHost::getPatch(uint8_t* patch) const
{
    if (!patch)
        return;
    for (int i = 0; i < 256; ++i)
        patch[i] = patch_[i].load(std::memory_order_relaxed);
}

void EngineHost::setParam(int byte, int value)
{
    if (byte < 0 || byte > 255)
        return;
    if (value < 0)
        value = 0;
    if (value > 127)
        value = 127;
    patch_[byte].store(static_cast<uint8_t>(value), std::memory_order_relaxed);
    paramDirty_[byte >> 6].fetch_or(1ull << (byte & 63), std::memory_order_release);
}

void EngineHost::setPatchByteFromMidi(int byte, int value)
{
    if (byte < 0 || byte > 255)
        return;
    if (value < 0)
        value = 0;
    if (value > 127)
        value = 127;
    patch_[byte].store(static_cast<uint8_t>(value), std::memory_order_relaxed);
}

void EngineHost::setShimmer(const uint8_t* values)
{
    setShimmer(values, wGlide_.load(std::memory_order_relaxed));
}

void EngineHost::setShimmer(const uint8_t* values, uint8_t wGlide)
{
    if (!values)
        return;
    for (int i = 0; i < 8; ++i)
        shimmer_[i].store(values[i], std::memory_order_relaxed);
    wGlide_.store(static_cast<uint8_t>(wGlide & 0x0F), std::memory_order_relaxed);
    shimmerDirty_.store(true, std::memory_order_release);
}

void EngineHost::setShimRoutes(const uint8_t* routes)
{
    if (!routes)
        return;
    for (int i = 0; i < 12; ++i)
        shimRoutes_[i].store(static_cast<uint8_t>(routes[i] <= 2 ? routes[i] : 0),
                             std::memory_order_relaxed);
    shimRoutesDirty_.store(true, std::memory_order_release);
}

void EngineHost::getShimRoutes(uint8_t* routes) const
{
    if (!routes)
        return;
    for (int i = 0; i < 12; ++i)
        routes[i] = shimRoutes_[i].load(std::memory_order_relaxed);
}

uint8_t EngineHost::getWGlide() const
{
    return wGlide_.load(std::memory_order_relaxed);
}

void EngineHost::setReverbFull(bool full)
{
    reverbFull_.store(full, std::memory_order_relaxed);
}

void EngineHost::setOscClean(bool clean)
{
    oscClean_.store(clean, std::memory_order_relaxed);
}

void EngineHost::setFilterSmooth(bool smooth)
{
    filterSmooth_.store(smooth, std::memory_order_relaxed);
}

void EngineHost::setLimiter(bool enabled)
{
    limiter_.store(enabled, std::memory_order_relaxed);
}

void EngineHost::setMaxVoices(int voices)
{
    if (voices < 1)
        voices = 1;
    if (voices > 128)
        voices = 128;
    maxVoices_.store(voices, std::memory_order_relaxed);
}

void EngineHost::setHostTempo(double bpm, bool active)
{
    hostTempo_.store(bpm, std::memory_order_relaxed);
    hostTempoActive_.store(active, std::memory_order_relaxed);
}

void EngineHost::applyHostTempo()
{
    if (!synth_)
        return;

    const bool active = hostTempoActive_.load(std::memory_order_relaxed);
    const double bpm = hostTempo_.load(std::memory_order_relaxed);
    if (!active || !std::isfinite(bpm) || bpm < kMinHostBpm || bpm > kMaxHostBpm) {
        if (lastHostTempoActive_) {
            synth_->xclk_on = 0;
            synth_->xclk_per = 0.f;
            synth_->xclk_pw = 0.f;
            lastHostTempoActive_ = false;
        }
        return;
    }

    const double rate = engineRate_.load(std::memory_order_relaxed);
    const float framesPerTick = static_cast<float>(rate * 60.0 / (24.0 * bpm));
    synth_->xclk_on = 1;
    synth_->xclk_per = framesPerTick;
    synth_->xclk_arp = framesPerTick;
    synth_->xclk_pw = framesPerTick;
    /* The engine's own clock watchdog counts frames since the last tick and
     * drops xclk_on after a second; the host clock has no ticks, so keep its
     * frame counter clear. Without this, after a second of runtime every
     * engine block after the first in a multi-block host call fell back to
     * the patch tempo, making a clocked delay's time jump between tempos. */
    synth_->xclk_frames = 0.f;
    synth_->xclk_ul = 1;
    lastHostTempoActive_ = true;
}

void EngineHost::midi(uint8_t status, uint8_t d1, uint8_t d2)
{
    /* One producer (the host/UI thread), one consumer (process). */
    const uint32_t w = externalMidiWrite_.load(std::memory_order_relaxed);
    const uint32_t r = externalMidiRead_.load(std::memory_order_acquire);
    if (w - r >= kExternalMidiCapacity)
        return;
    auto& e = externalMidi_[w % kExternalMidiCapacity];
    e.sampleOffset = 0;
    e.status = status;
    e.d1 = d1;
    e.d2 = d2;
    externalMidiWrite_.store(w + 1, std::memory_order_release);
}

void EngineHost::pushMidiOverflow(const MidiEvent& e)
{
    if (midiOverflowWrite_ - midiOverflowRead_ >= kMidiOverflowCapacity) {
        /* Keep note-offs and panic messages: drop an older non-critical event
         * if there is one, otherwise drop this event. */
        if (!midiIsCritical(e) || !dropOldestNonCriticalMidi())
            return;
    }
    midiOverflow_[midiOverflowWrite_ % kMidiOverflowCapacity] = e;
    ++midiOverflowWrite_;
}

bool EngineHost::dropOldestNonCriticalMidi()
{
    const uint32_t count = midiOverflowWrite_ - midiOverflowRead_;
    for (uint32_t i = 0; i < count; ++i) {
        if (midiIsCritical(midiOverflow_[(midiOverflowRead_ + i) % kMidiOverflowCapacity]))
            continue;
        for (uint32_t j = i; j + 1 < count; ++j)
            midiOverflow_[(midiOverflowRead_ + j) % kMidiOverflowCapacity] =
                midiOverflow_[(midiOverflowRead_ + j + 1) % kMidiOverflowCapacity];
        --midiOverflowWrite_;
        return true;
    }
    return false;
}

void EngineHost::queueMidiEvent(const MidiEvent& e)
{
    if (midiOverflowRead_ != midiOverflowWrite_) {
        drainMidiOverflow();
        if (midiOverflowRead_ != midiOverflowWrite_) {
            pushMidiOverflow(e);
            return;
        }
    }
    if (!synth_ || !sy_midi_try(synth_.get(), e.status, e.d1, e.d2))
        pushMidiOverflow(e);
}

void EngineHost::drainMidiOverflow()
{
    if (!synth_)
        return;
    while (midiOverflowRead_ != midiOverflowWrite_) {
        const MidiEvent& e = midiOverflow_[midiOverflowRead_ % kMidiOverflowCapacity];
        if (!sy_midi_try(synth_.get(), e.status, e.d1, e.d2))
            break;
        ++midiOverflowRead_;
    }
}

void EngineHost::drainExternalMidi()
{
    if (!synth_)
        return;
    uint32_t r = externalMidiRead_.load(std::memory_order_relaxed);
    const uint32_t w = externalMidiWrite_.load(std::memory_order_acquire);
    /* Do not let external events overtake host events waiting in the overflow. */
    if (midiOverflowRead_ == midiOverflowWrite_) {
        while (r != w) {
            const auto& e = externalMidi_[r % kExternalMidiCapacity];
            if (isPartVolumeController(e)) {
                ++r;
                continue;
            }
            if (!sy_midi_try(synth_.get(), e.status, e.d1, e.d2))
                break;
            ++r;
        }
    }
    externalMidiRead_.store(r, std::memory_order_release);
}

void EngineHost::clearOutput(float* outL, float* outR, int frames) const
{
    if (outL)
        std::fill(outL, outL + frames, 0.0f);
    if (outR)
        std::fill(outR, outR + frames, 0.0f);
}

void EngineHost::applyPendingPatch()
{
    const uint32_t v = patchVersion_.load(std::memory_order_acquire);
    if (v == appliedPatchVersion_)
        return;

    uint8_t tmp[256];
    for (int i = 0; i < 256; ++i)
        tmp[i] = patch_[i].load(std::memory_order_relaxed);

    if (patchVersion_.load(std::memory_order_acquire) != v)
        return; /* changed while copying; retry next block */

    sy_all_off(synth_.get());
    sy_load_patch(synth_.get(), tmp);
    /* byte 7 is opaque preserved patch data; the engine's part volume stays at unity */
    synth_->patch[7] = 127;
    synth_->pv[7] = 127.0f;
    appliedPatchVersion_ = v;

    for (auto& d : paramDirty_)
        d.store(0, std::memory_order_release);
}

void EngineHost::applyPendingParams()
{
    for (int block = 0; block < 4; ++block) {
        uint64_t bits = paramDirty_[block].fetch_and(0, std::memory_order_acq_rel);
        while (bits) {
            const int bit = __builtin_ctzll(bits);
            bits &= bits - 1;
            const int byte = block * 64 + bit;
            if (byte == 7)
                continue;   /* PART VOL stays removed: byte 7 is data only */
            const int value = patch_[byte].load(std::memory_order_relaxed);
            sy_set_param(synth_.get(), byte, value);
        }
    }
}

void EngineHost::applyPendingSwitches()
{
    if (shimmerDirty_.exchange(false, std::memory_order_acq_rel)) {
        uint8_t shim[8];
        for (int i = 0; i < 8; ++i)
            shim[i] = shimmer_[i].load(std::memory_order_relaxed);
        const uint8_t wGlide = wGlide_.load(std::memory_order_relaxed) & 0x0F;
        shim[6] = static_cast<uint8_t>((shim[6] & 1) | (((wGlide ^ 5) & 0x0F) << 1));
        hyb_rv_shim(synth_.get(), shim);
    }

    if (shimRoutesDirty_.exchange(false, std::memory_order_acq_rel)) {
        for (int i = 0; i < 12; ++i) {
            const uint8_t route = shimRoutes_[i].load(std::memory_order_relaxed);
            synth_->shx_rt[i] = route <= 2 ? route : 0;
        }
    }

    const bool full = reverbFull_.load(std::memory_order_relaxed);
    if (full != lastReverbFull_) {
        hyb_rv_set_full(synth_.get(), full ? 1 : 0);
        lastReverbFull_ = full;
    }

    const bool clean = oscClean_.load(std::memory_order_relaxed);
    if (clean != lastOscClean_) {
        synth_->osc_clean = clean ? 1.f : 0.f;
        lastOscClean_ = clean;
    }

    const bool smooth = filterSmooth_.load(std::memory_order_relaxed);
    if (smooth != lastFilterSmooth_) {
        synth_->flt_sm = smooth ? 1 : 0;
        lastFilterSmooth_ = smooth;
    }

    const int voices = maxVoices_.load(std::memory_order_relaxed);
    if (voices != lastMaxVoices_) {
        sy_set_max_voices(synth_.get(), voices);
        lastMaxVoices_ = voices;
    }
}

void EngineHost::process(const float* inL, const float* inR,
                         float* outL, float* outR, int frames,
                         const MidiEvent* events, int eventCount)
{
    if (!valid() || frames <= 0) {
        if (frames > 0)
            clearOutput(outL, outR, frames);
        return;
    }

    applyPendingResampling();
    drainMidiOverflow();
    drainExternalMidi();

    const bool input = inL != nullptr || inR != nullptr;
    if (!input && lastInput_) {
        /* (the input bus went away: a stale half block is not mixed in) */
        inFill_ = 0;
        std::memset(inBlockL_, 0, sizeof inBlockL_);
        std::memset(inBlockR_, 0, sizeof inBlockR_);
        inRs_.reset();
    }
    lastInput_ = input;

    applyPendingPatch();
    applyPendingParams();
    applyPendingSwitches();

    limiterTarget_ = limiter_.load(std::memory_order_relaxed);
    if (convert_)
        processConverted(inL, inR, outL, outR, frames, events, eventCount, input);
    else
        processDirect(inL, inR, outL, outR, frames, events, eventCount, input);
}

void EngineHost::processLimiterSample(float& l, float& r)
{
    /* The delay ring is always fed so enabling starts with real history. */
    const int ring = kMaxLookaheadFrames;
    limiterDelayL_[limiterDelayWrite_] = l;
    limiterDelayR_[limiterDelayWrite_] = r;
    int read = limiterDelayWrite_ - limiterDelayFrames_;
    if (read < 0)
        read += ring;
    const float delayedL = limiterDelayL_[read];
    const float delayedR = limiterDelayR_[read];
    if (++limiterDelayWrite_ == ring)
        limiterDelayWrite_ = 0;
    if (!limiterTarget_ && limiterMix_ <= 0.0f) {
        /* settled off: exact bypass, no delay, no processing (keep the
         * look-ahead requirement history neutral for the next enable) */
        const int idx = limiterDelayWrite_ == 0
                            ? kMaxLookaheadFrames - 1 : limiterDelayWrite_ - 1;
        limiterReq_[idx] = 1.0f;
        return;
    }

    /* Gain requirement for the input sample entering the look-ahead delay. */
    const float p = std::fmax(std::fabs(l), std::fabs(r));
    float y = p;
    if (p > kLimiterThreshold) {
        y = kLimiterThreshold + kLimiterDelta
            * std::tanh((p - kLimiterThreshold) / kLimiterDelta);
        if (y > kLimiterCeiling)
            y = kLimiterCeiling;
    }
    const float targetGain = p > 0.0f ? y / p : 1.0f;
    const int writeIdx = limiterDelayWrite_ == 0
                             ? kMaxLookaheadFrames - 1 : limiterDelayWrite_ - 1;
    limiterReq_[writeIdx] = targetGain;
    /* The gain applied to the delayed sample must satisfy every requirement
     * still inside the look-ahead window (the sample exiting now needs the
     * oldest one; newer peaks start their ramp early). */
    float windowMin = targetGain;
    for (int j = 1; j <= limiterDelayFrames_; ++j) {
        int idx = writeIdx - j;
        if (idx < 0)
            idx += kMaxLookaheadFrames;
        windowMin = std::min(windowMin, limiterReq_[idx]);
    }
    if (windowMin < limiterGain_) {
        /* Linear look-ahead attack: reaches any target within the delay. */
        limiterGain_ = std::max(windowMin, limiterGain_ - limiterAttackStep_);
        limiterHold_ = limiterHoldFrames_;
    } else if (limiterHold_ > 0) {
        --limiterHold_;
    } else {
        limiterGain_ += (windowMin - limiterGain_) * limiterReleaseCoef_;
    }

    float limitedL = delayedL * limiterGain_;
    float limitedR = delayedR * limiterGain_;
    /* (guard the last float rounding step so the ceiling is never exceeded) */
    if (limitedL > kLimiterCeiling)
        limitedL = kLimiterCeiling;
    else if (limitedL < -kLimiterCeiling)
        limitedL = -kLimiterCeiling;
    if (limitedR > kLimiterCeiling)
        limitedR = kLimiterCeiling;
    else if (limitedR < -kLimiterCeiling)
        limitedR = -kLimiterCeiling;

    if (limiterTarget_) {
        limiterMix_ += limiterFadeStep_;
        if (limiterMix_ > 1.0f)
            limiterMix_ = 1.0f;
    } else {
        limiterMix_ -= limiterFadeStep_;
        if (limiterMix_ < 0.0f)
            limiterMix_ = 0.0f;
    }
    if (limiterMix_ >= 1.0f) {
        l = limitedL;
        r = limitedR;
    } else if (limiterMix_ <= 0.0f) {
        /* Settled off: exact bypass from the next sample on. */
        l = l;
        r = r;
        limiterGain_ = 1.0f;
    } else {
        l = l + (limitedL - l) * limiterMix_;
        r = r + (limitedR - r) * limiterMix_;
    }
}

void EngineHost::collectInput(float l, float r)
{
    inAccL_[inFill_] = l;
    inAccR_[inFill_] = r;
    if (++inFill_ == kBlock) {
        std::memcpy(inBlockL_, inAccL_, sizeof inBlockL_);
        std::memcpy(inBlockR_, inAccR_, sizeof inBlockR_);
        inFill_ = 0;
    }
}

void EngineHost::processDirect(const float* inL, const float* inR,
                               float* outL, float* outR, int frames,
                               const MidiEvent* events, int eventCount, bool input)
{
    int pos = 0;
    int ev = 0;
    float peakL = 0.0f;
    float peakR = 0.0f;

    while (pos < frames) {
        while (ev < eventCount && events[ev].sampleOffset <= pos) {
            handleEvent(events[ev]);
            ++ev;
        }

        if (fifoCount_ == 0) {
            /* The last completed 128 input frames go with this block: one
             * block's latency, as the host is told. Without the input bus the
             * part's input is silence (a null pointer, the engine's own skip). */
            applyHostTempo();
            sy_render(synth_.get(), fifoL_, fifoR_,
                      input ? inBlockL_ : nullptr, input ? inBlockR_ : nullptr);
            fifoRead_ = 0;
            fifoCount_ = kBlock;
            drainMidiOverflow();
        }

        const int n = std::min(fifoCount_, frames - pos);
        if (input) {
            /* Collect this call's input for the next block before the output
             * overwrites it: a host may hand input and output in one buffer. */
            for (int i = 0; i < n; ++i)
                collectInput(inL ? inL[pos + i] : 0.0f, inR ? inR[pos + i] : 0.0f);
        }
        const int read = fifoRead_;
        for (int i = 0; i < n; ++i) {
            float l = fifoL_[read + i];
            float r = fifoR_[read + i];
            processLimiterSample(l, r);
            if (outL)
                outL[pos + i] = l;
            if (outR)
                outR[pos + i] = r;
            const float al = std::fabs(l);
            const float ar = std::fabs(r);
            if (al > peakL)
                peakL = al;
            if (ar > peakR)
                peakR = ar;
        }
        pos += n;
        fifoRead_ += n;
        fifoCount_ -= n;
    }

    /* The events after the last render's position belong to the next block:
     * queued now, the engine takes them at its next render, as it would have
     * if they had been handed over then. */
    while (ev < eventCount) {
        handleEvent(events[ev]);
        ++ev;
    }
    updateMeter(peakL, peakR, frames);
}

void EngineHost::processConverted(const float* inL, const float* inR,
                                  float* outL, float* outR, int frames,
                                  const MidiEvent* events, int eventCount, bool input)
{
    /* Frame by frame, so the result does not depend on how the host splits
     * its calls: the input frame goes in first (a host may hand input and
     * output in one buffer), then the output frame comes out, rendering an
     * engine block whenever the output resampler needs more. */
    int ev = 0;
    float peakL = 0.0f;
    float peakR = 0.0f;
    for (int i = 0; i < frames; ++i) {
        if (input) {
            inRs_.push(inL ? inL[i] : 0.0f, inR ? inR[i] : 0.0f);
            while (inRs_.ready()) {
                float l, r;
                inRs_.pull(l, r);
                collectInput(l, r);
            }
        }

        while (!outRs_.ready()) {
            while (ev < eventCount && events[ev].sampleOffset <= i) {
                handleEvent(events[ev]);
                ++ev;
            }
            applyHostTempo();
            sy_render(synth_.get(), blockL_, blockR_,
                      input ? inBlockL_ : nullptr, input ? inBlockR_ : nullptr);
            outRs_.push(blockL_, blockR_, kBlock);
            drainMidiOverflow();
        }

        float l, r;
        outRs_.pull(l, r);
        processLimiterSample(l, r);
        const float al = std::fabs(l);
        const float ar = std::fabs(r);
        if (al > peakL)
            peakL = al;
        if (ar > peakR)
            peakR = ar;
        if (outL)
            outL[i] = l;
        if (outR)
            outR[i] = r;
    }

    while (ev < eventCount) {
        handleEvent(events[ev]);
        ++ev;
    }
    updateMeter(peakL, peakR, frames);
}

void EngineHost::handleEvent(const MidiEvent& e)
{
    if (isPartVolumeController(e))
        return;
    /* The engine writes a controller 0..119 (not the mod wheel or the pedal)
     * into its patch byte (synth.c apply_event): mirror it, so the patch a
     * host saves holds it too.  Do this before queueing: a deferred event must
     * still update the patch immediately. */
    if ((e.status & 0xF0) == 0xB0 && e.d1 < 120 && e.d1 != 1 && e.d1 != 64) {
        patch_[e.d1].store(static_cast<uint8_t>(e.d2 & 0x7F), std::memory_order_relaxed);
        ccEdits_.fetch_add(1, std::memory_order_release);
    }
    queueMidiEvent(e);
}

void EngineHost::updateMeter(float peakL, float peakR, int frames)
{
    if (!(peakL >= 0.0f) || !std::isfinite(peakL))
        peakL = 0.0f;
    if (!(peakR >= 0.0f) || !std::isfinite(peakR))
        peakR = 0.0f;
    if (frames < 1)
        frames = 1;
    const double rate = hostRate_ > 0.0 ? hostRate_ : kHardwareRate;
    const float dt = static_cast<float>(static_cast<double>(frames) / rate);
    const float decay = std::exp(-2.302585093f * dt);   /* 20 dB/s */
    const uint32_t holdFrames = static_cast<uint32_t>(
        std::lround(rate * 1.2));

    auto channel = [&](float peak, float& level, float& hold, uint32_t& age,
                       std::atomic<float>& peakOut, std::atomic<float>& levelOut,
                       std::atomic<float>& holdOut, std::atomic<bool>& clipOut) {
        if (peak >= level) {
            level = peak;
        } else {
            level *= decay;
            if (level < peak)
                level = peak;
            if (level < 1.0e-6f)
                level = 0.0f;
        }
        if (peak >= hold) {
            hold = peak;
            age = 0;
        } else {
            if (age <= holdFrames)
                age += static_cast<uint32_t>(frames);
            if (age > holdFrames) {
                hold *= decay;
                if (hold < level)
                    hold = level;
                if (hold < 1.0e-6f)
                    hold = 0.0f;
            }
        }
        if (peak > 1.0f)
            clipOut.store(true, std::memory_order_relaxed);
        peakOut.store(peak, std::memory_order_relaxed);
        levelOut.store(level, std::memory_order_relaxed);
        holdOut.store(hold, std::memory_order_relaxed);
    };

    channel(peakL, meterLevelStateL_, meterHoldStateL_, meterHoldAgeL_,
            meterPeakL_, meterLevelL_, meterHoldL_, meterClipL_);
    channel(peakR, meterLevelStateR_, meterHoldStateR_, meterHoldAgeR_,
            meterPeakR_, meterLevelR_, meterHoldR_, meterClipR_);
}

} // namespace infekt