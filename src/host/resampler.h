/* SPDX-License-Identifier: AGPL-3.0-only */
/* Sample-rate conversion between the engine's hardware rate and the host's.
 *
 * SincKernel: a Kaiser-windowed sinc low-pass, tabulated per input sample at
 * kOversample points and read with linear interpolation.
 *
 * StreamResampler: a stereo stream converter.  Input frames are pushed, output
 * frames pulled while ready().  Time runs in input samples as a 32.32
 * fixed-point position, so the ratio never drifts.  Output frame n is the
 * input signal at time n * inRate / outRate: the conversion adds no time
 * offset of its own, but needs halfWidth() input samples beyond that time
 * before it can produce the frame (its latency).
 *
 * The design (pass band, stop band and attenuation by quality) keeps the
 * images and the aliases out of the pass band of the lower of the two rates:
 * HIGH passes 0..20 kHz at 44.1 kHz with 100 dB of rejection.  Everything that
 * allocates happens in build() / allocate(); push / pull / ready do not. */
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <vector>

namespace infekt {

enum ResamplerMode : int {
    kResamplerOff = 0,      /* the engine runs at the host rate */
    kResamplerLow = 1,
    kResamplerMedium = 2,
    kResamplerHigh = 3,
};
inline constexpr int kResamplerModes = 4;

struct SincDesign {
    double cutoff = 0.5;    /* the -6 dB point, cycles per input sample */
    double beta = 0.0;      /* the Kaiser window's */
    int half = 2;           /* the kernel's half width, input samples */
};

/* The kernel for one conversion direction and quality (1..3). */
inline SincDesign designSinc(double inRate, double outRate, int quality)
{
    /* attenuation (dB) and pass-band edge (a fraction of the lower rate) */
    constexpr double kAtten[4] = {60.0, 60.0, 80.0, 100.0};
    constexpr double kPass[4] = {0.38, 0.38, 0.42, 0.4535};
    const int q = quality < 1 ? 1 : quality > 3 ? 3 : quality;
    const double low = inRate < outRate ? inRate : outRate;
    const double pass = kPass[q] * low;
    const double transition = low - 2.0 * pass;   /* pass .. low - pass: the folds land above pass */
    const double atten = kAtten[q];

    SincDesign d;
    d.cutoff = 0.5 * low / inRate;
    d.beta = 0.1102 * (atten - 8.7);
    const double taps = (atten - 7.95) / (14.36 * transition / inRate) + 1.0;
    d.half = static_cast<int>(std::ceil(taps * 0.5));
    if (d.half < 2)
        d.half = 2;
    return d;
}

class SincKernel {
public:
    static constexpr int kOversample = 512;

    void build(double inRate, double outRate, int quality)
    {
        const SincDesign d = designSinc(inRate, outRate, quality);
        half_ = d.half;
        const int n = half_ * kOversample;
        std::vector<double> h(static_cast<std::size_t>(n) + 1);
        const double i0beta = besselI0(d.beta);
        for (int j = 0; j <= n; ++j) {
            const double t = static_cast<double>(j) / kOversample;
            const double x = t / half_;
            const double w = x >= 1.0 ? 0.0 : besselI0(d.beta * std::sqrt(1.0 - x * x)) / i0beta;
            const double a = 2.0 * d.cutoff * t;
            const double sinc = j == 0 ? 1.0 : std::sin(kPi * a) / (kPi * a);
            h[static_cast<std::size_t>(j)] = 2.0 * d.cutoff * sinc * w;
        }
        /* unity gain at DC (the taps at whole-sample distances) */
        double sum = h[0];
        for (int k = 1; k < half_; ++k)
            sum += 2.0 * h[static_cast<std::size_t>(k * kOversample)];
        table_.assign(static_cast<std::size_t>(n) + 2, 0.0f);   /* (+1 guard for the interpolation) */
        for (int j = 0; j <= n; ++j)
            table_[static_cast<std::size_t>(j)] = static_cast<float>(h[static_cast<std::size_t>(j)] / sum);
    }

    int halfWidth() const { return half_; }

    /* The 2 * halfWidth() weights for an output at fraction frac (0..1) past
     * input sample `base`: weight j goes to input sample base + j - half + 1. */
    void taps(double frac, float* out) const
    {
        const int taps = 2 * half_;
        for (int j = 0; j < taps; ++j) {
            const double k = static_cast<double>(j - half_ + 1);
            const double pos = std::fabs(k - frac) * kOversample;
            const int i = static_cast<int>(pos);
            const float f = static_cast<float>(pos - i);
            const float a = table_[static_cast<std::size_t>(i)];
            const float b = table_[static_cast<std::size_t>(i) + 1];
            out[j] = a + f * (b - a);
        }
    }

private:
    static constexpr double kPi = 3.14159265358979323846;

    static double besselI0(double x)
    {
        double sum = 1.0, term = 1.0;
        const double q = 0.25 * x * x;
        for (int k = 1; k < 200; ++k) {
            term *= q / (static_cast<double>(k) * k);
            sum += term;
            if (term < sum * 1e-17)
                break;
        }
        return sum;
    }

    std::vector<float> table_;
    int half_ = 2;
};

class StreamResampler {
public:
    /* maxHalf: the widest kernel this stream will use; maxPush: the most
     * frames pushed in one go while not ready(). */
    void allocate(int maxHalf, int maxPush)
    {
        std::size_t size = 16;
        const std::size_t need = static_cast<std::size_t>(2 * maxHalf + maxPush + 4);
        while (size < need)
            size <<= 1;
        mask_ = size - 1;
        histL_.assign(size, 0.0f);
        histR_.assign(size, 0.0f);
        taps_.assign(static_cast<std::size_t>(2 * maxHalf), 0.0f);
        kernel_ = nullptr;
        written_ = 0;
        pos_ = 0;
    }

    /* (kernel must not be wider than allocate()'s maxHalf) */
    void configure(const SincKernel* kernel, double inRate, double outRate)
    {
        kernel_ = kernel;
        step_ = static_cast<uint64_t>(std::llround(inRate / outRate * 4294967296.0));
        reset();
    }

    void reset()
    {
        std::fill(histL_.begin(), histL_.end(), 0.0f);
        std::fill(histR_.begin(), histR_.end(), 0.0f);
        written_ = 0;
        pos_ = 0;
    }

    void push(float l, float r)
    {
        const std::size_t i = static_cast<std::size_t>(written_) & mask_;
        histL_[i] = l;
        histR_[i] = r;
        ++written_;
    }

    void push(const float* l, const float* r, int frames)
    {
        for (int i = 0; i < frames; ++i)
            push(l[i], r[i]);
    }

    /* the next output frame's input is all there */
    bool ready() const
    {
        return kernel_ != nullptr
            && (pos_ >> 32) + static_cast<uint64_t>(kernel_->halfWidth()) < written_;
    }

    void pull(float& l, float& r)
    {
        const int half = kernel_->halfWidth();
        const uint64_t base = pos_ >> 32;
        const double frac = static_cast<double>(pos_ & 0xFFFFFFFFull) * (1.0 / 4294967296.0);
        kernel_->taps(frac, taps_.data());

        float sl = 0.0f, sr = 0.0f;
        uint64_t idx = base + 1 - static_cast<uint64_t>(half);   /* (wraps below 0: the ring's zeros) */
        const int taps = 2 * half;
        for (int j = 0; j < taps; ++j, ++idx) {
            const std::size_t i = static_cast<std::size_t>(idx) & mask_;
            sl += taps_[static_cast<std::size_t>(j)] * histL_[i];
            sr += taps_[static_cast<std::size_t>(j)] * histR_[i];
        }
        l = sl;
        r = sr;

        pos_ += step_;
        /* Keep the counters small: shifting both by a multiple of the ring's
         * size keeps every frame in its slot. */
        if ((pos_ >> 32) >= (1ull << 30)) {
            const uint64_t shift = (pos_ >> 32) & ~static_cast<uint64_t>(mask_);
            pos_ -= shift << 32;
            written_ -= shift;
        }
    }

private:
    const SincKernel* kernel_ = nullptr;
    std::vector<float> histL_, histR_, taps_;
    std::size_t mask_ = 0;
    uint64_t written_ = 0;      /* input frames pushed */
    uint64_t pos_ = 0;          /* the next output's time, input frames, 32.32 */
    uint64_t step_ = 1ull << 32;
};

} // namespace infekt
