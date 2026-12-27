// Master Session - linear-phase polyphase halfband oversampling (2x and 4x).
//
// Stage 1 (base -> 2x): Kaiser-windowed halfband, passband flat to 20 kHz, stopband from 24.1 kHz.
//   Precise: 139 taps, 100 dB stopband, passband ripple ~1e-5 (0.0001 dB). Light: 111 taps, 80 dB.
// Stage 2 (2x -> 4x): 27 taps, 100 dB (the transition band is wide there).
// Linear phase throughout, so oversampled sections add a pure, integer delay that the plugin reports
// as latency and that the dry/compare paths match exactly. Halfband zeros are skipped (polyphase).
#pragma once

#include "ms_core.h"
#include <vector>

namespace ms {

// One halfband filter stage, one channel. Works on blocks.
class HalfbandStage
{
public:
    void design(int taps, double stopbandDb)
    {
        N_ = taps;                       // must be 4m + 3
        c_ = (N_ - 1) / 2;               // centre index (odd)
        const double beta = stopbandDb > 50 ? 0.1102 * (stopbandDb - 8.7) : 0.5842 * std::pow(stopbandDb - 21, 0.4) + 0.07886 * (stopbandDb - 21);
        double sum = 0;
        std::vector<double> h((size_t)N_);
        for (int j = 0; j < N_; ++j)
        {
            const int off = j - c_;
            double v = (off == 0) ? 0.5 : std::sin(0.5 * kPi * off) / (kPi * off);
            v *= kaiser(j, N_, beta);
            h[(size_t)j] = v; sum += v;
        }
        for (int j = 0; j < N_; ++j) h[(size_t)j] /= sum;              // exact unity DC gain
        centre_ = (float)h[(size_t)c_];
        E_ = (N_ + 1) / 2;                                             // non-zero even taps
        Ep_ = (E_ + 7) & ~7;                                           // padded to a multiple of 8
        even_.assign((size_t)Ep_, 0.0f);
        for (int k = 0; k < E_; ++k) even_[(size_t)k] = (float)h[(size_t)(2 * k)];
        upHist_.assign((size_t)(2 * Ep_), 0.0f); upPos_ = 0;
        evHist_.assign((size_t)(2 * Ep_), 0.0f); evPos_ = 0;
        odDelay_ = (c_ + 1) / 2;
        odHist_.assign((size_t)(odDelay_ + 1), 0.0f); odPos_ = 0;
    }
    void reset()
    {
        std::fill(upHist_.begin(), upHist_.end(), 0.0f); upPos_ = 0;
        std::fill(evHist_.begin(), evHist_.end(), 0.0f); evPos_ = 0;
        std::fill(odHist_.begin(), odHist_.end(), 0.0f); odPos_ = 0;
    }
    int delayAtHighRate() const { return c_; }   // group delay of one filter, in high-rate samples

    // x: n samples at the low rate -> y: 2n samples at the high rate
    void up(const float* x, float* y, int n)
    {
        const int d = (c_ - 1) / 2;
        for (int i = 0; i < n; ++i)
        {
            upPos_ = (upPos_ == 0) ? Ep_ - 1 : upPos_ - 1;
            upHist_[(size_t)upPos_] = x[i]; upHist_[(size_t)(upPos_ + Ep_)] = x[i];
            const float* hs = &upHist_[(size_t)upPos_];        // hs[k] = x[i - k]
            y[2 * i]     = 2.0f * dot8(even_.data(), hs, Ep_); // 2 * sum_k h[2k] x[i - k]
            y[2 * i + 1] = 2.0f * centre_ * hs[d];             // 2 * h[c] x[i - (c - 1)/2]
        }
    }

    // x: 2n samples at the high rate -> y: n samples at the low rate.
    // y[i] = sum_j h[j] v[2i - j]: even taps read the even-phase history, the centre tap the odd one.
    void down(const float* x, float* y, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            evPos_ = (evPos_ == 0) ? Ep_ - 1 : evPos_ - 1;
            evHist_[(size_t)evPos_] = x[2 * i]; evHist_[(size_t)(evPos_ + Ep_)] = x[2 * i];
            float acc = dot8(even_.data(), &evHist_[(size_t)evPos_], Ep_);      // v[2i - 2k]
            // centre: v[2i - c] = odd sample from (c + 1) / 2 outputs ago
            int r = odPos_ - odDelay_; if (r < 0) r += odDelay_ + 1;
            acc += centre_ * odHist_[(size_t)r];
            odHist_[(size_t)odPos_] = x[2 * i + 1];
            if (++odPos_ > odDelay_) odPos_ = 0;
            y[i] = acc;
        }
    }

private:
    int N_ = 0, c_ = 0, E_ = 0, Ep_ = 0, odDelay_ = 1;
    float centre_ = 0.5f;
    std::vector<float> even_, upHist_, evHist_, odHist_;
    int upPos_ = 0, evPos_ = 0, odPos_ = 0;
};

// Stereo 2x or 4x oversampler with an exact integer round-trip delay in base samples.
class Oversampler
{
public:
    // factor 2 or 4; precise selects the longer stage-1 filter
    void prepare(int factor, bool precise, int maxBlock)
    {
        factor_ = factor;
        for (int c = 0; c < 2; ++c)
        {
            s1_[c].design(precise ? 139 : 111, precise ? 100.0 : 80.0);
            s2_[c].design(27, 100.0);
            buf2_[c].assign((size_t)(2 * maxBlock), 0.0f);
            hi_[c].assign((size_t)(4 * maxBlock), 0.0f);
            pad_[c].allocate(4);
        }
        // round-trip delay: stage 1 contributes c1 base samples; stage 2 (2 c2 + pad) / 4
        const int c1 = s1_[0].delayAtHighRate();
        int extra = 0;
        if (factor_ == 4)
        {
            const int c2 = s2_[0].delayAtHighRate();
            int r = (2 * c2) % 4; extra = r ? 4 - r : 0;          // pad to a whole base sample
            latency_ = c1 + (2 * c2 + extra) / 4;
        }
        else latency_ = c1;
        for (int c = 0; c < 2; ++c) pad_[c].setDelay(extra);
        reset();
    }
    void reset() { for (int c = 0; c < 2; ++c) { s1_[c].reset(); s2_[c].reset(); pad_[c].clear(); } }
    int latency() const { return latency_; }
    int factor() const { return factor_; }

    // in[c]: n base samples. Returns pointer to factor*n high-rate samples for channel c (valid until down()).
    float* up(int c, const float* in, int n)
    {
        if (factor_ == 2) { s1_[c].up(in, hi_[c].data(), n); return hi_[c].data(); }
        s1_[c].up(in, buf2_[c].data(), n);
        s2_[c].up(buf2_[c].data(), hi_[c].data(), 2 * n);
        float* h = hi_[c].data();
        for (int i = 0; i < 4 * n; ++i) h[i] = pad_[c].process(h[i]);
        return h;
    }
    void down(int c, float* out, int n)
    {
        if (factor_ == 2) { s1_[c].down(hi_[c].data(), out, n); return; }
        s2_[c].down(hi_[c].data(), buf2_[c].data(), 2 * n);
        s1_[c].down(buf2_[c].data(), out, n);
    }
    float* highBuffer(int c) { return hi_[c].data(); }

private:
    int factor_ = 2, latency_ = 0;
    HalfbandStage s1_[2], s2_[2];
    std::vector<float> buf2_[2], hi_[2];
    DelayBuf pad_[2];
};

} // namespace ms
