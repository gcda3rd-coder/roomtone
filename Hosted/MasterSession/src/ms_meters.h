// Master Session - metering and reference tools.
//
// Loudness: ITU-R BS.1770-4 / EBU R128.
//   K-weighting: the two BS.1770 filters re-derived for the actual sample rate from their analog
//   definitions (these formulas reproduce the standard's published 48 kHz coefficients exactly).
//   Momentary 400 ms, short-term 3 s, both updated every 100 ms (75 % overlap as in the standard).
//   Integrated: absolute gate -70 LUFS, relative gate -10 LU, over all 400 ms blocks since reset.
//   Loudness range (LRA): EBU Tech 3342 - short-term values every 100 ms, absolute gate -70 LUFS,
//   relative gate -20 LU, LRA = 95th minus 10th percentile.
//   Gating statistics use 0.01 LU histograms (energy sums kept exactly per bin), so memory and CPU
//   stay constant over hours of audio while the result matches a full-list computation to 0.01 LU.
// True peak: 4x oversampled (128 taps per phase Precise, 48 Light) plus parabolic crest refinement, so it
//   reads the reconstructed peak to within ~0.01 dB where a plain 4x meter can under-read by 0.17 dB.
// PLR = true-peak max - integrated loudness. PSR = true-peak max over the last 3 s - short-term loudness.
// Correlation: Pearson coefficient of L and R over a 300 ms exponential window.
// Spectrum: 16384-point Hann FFT of the mid signal, summed into the 31 ISO 1/3-octave bands
//   (20 Hz .. 20 kHz, exact base-2 band edges, fractional-bin weighting), calibrated so a full-scale
//   sine reads 0 dB in its band; optional 3 / 4.5 dB-per-octave display tilt about 1 kHz.
#pragma once

#include "ms_core.h"
#include "ms_fft.h"
#include <atomic>
#include <vector>

namespace ms {

// ---------------------------------------------------------------------------
// Lock-free single-producer single-consumer queue of doubles (audio -> worker)
// ---------------------------------------------------------------------------
class SpscQueue
{
public:
    void allocate(int cap) { buf_.assign((size_t)cap, 0.0); cap_ = cap; head_ = tail_ = 0; }
    bool push(double v)
    {
        const int h = head_.load(std::memory_order_relaxed), n = (h + 1) % cap_;
        if (n == tail_.load(std::memory_order_acquire)) return false;
        buf_[(size_t)h] = v; head_.store(n, std::memory_order_release); return true;
    }
    bool pop(double& v)
    {
        const int t = tail_.load(std::memory_order_relaxed);
        if (t == head_.load(std::memory_order_acquire)) return false;
        v = buf_[(size_t)t]; tail_.store((t + 1) % cap_, std::memory_order_release); return true;
    }
private:
    std::vector<double> buf_; int cap_ = 1;
    std::atomic<int> head_{0}, tail_{0};
};

inline void kWeightingCoefs(double fs, BiquadCoef& shelf, BiquadCoef& hp)
{
    {   // stage 1: high shelf
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan(kPi * f0 / fs), Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelf.b0 = (Vh + Vb * K / Q + K * K) / a0; shelf.b1 = 2.0 * (K * K - Vh) / a0; shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelf.a1 = 2.0 * (K * K - 1.0) / a0; shelf.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {   // stage 2: RLB high-pass
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan(kPi * f0 / fs), a0 = 1.0 + K / Q + K * K;
        hp.b0 = 1.0; hp.b1 = -2.0; hp.b2 = 1.0;
        hp.a1 = 2.0 * (K * K - 1.0) / a0; hp.a2 = (1.0 - K / Q + K * K) / a0;
    }
}

// Audio-thread loudness front end: K-weighting, 100 ms hops, momentary and short-term.
class LoudnessFrontEnd
{
public:
    void prepare(double fs)
    {
        BiquadCoef s, h; kWeightingCoefs(fs, s, h);
        for (int c = 0; c < 2; ++c) { k1_[c].k = s; k2_[c].k = h; }
        hopLen_ = (int)std::lround(0.1 * fs);
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { k1_[c].reset(); k2_[c].reset(); }
        acc_ = 0; cnt_ = 0; nHops_ = 0; head_ = 0;
        for (double& h : hops_) h = 0;
        mom_ = st_ = -200.0;
    }
    // Returns true when a 100 ms hop completed (then momentary(), shortTerm(), blockPower() are fresh).
    inline bool process(float l, float r)
    {
        const double a = k2_[0].process(k1_[0].process(l)), b = k2_[1].process(k1_[1].process(r));
        acc_ += a * a + b * b;                       // channel weights 1.0 (L, R)
        if (++cnt_ < hopLen_) return false;
        hops_[head_] = acc_ / (double)hopLen_;
        head_ = (head_ + 1) % 30; if (nHops_ < 30) ++nHops_;
        acc_ = 0; cnt_ = 0;
        double m = 0; for (int i = 1; i <= 4; ++i) m += hops_[(head_ - i + 30) % 30];
        double s = 0; for (int i = 1; i <= 30; ++i) s += hops_[(head_ - i + 30) % 30];
        blockPow_ = m / 4.0;
        stPow_ = s / 30.0;
        mom_ = nHops_ >= 4 ? lufs(blockPow_) : -200.0;
        st_ = nHops_ >= 30 ? lufs(stPow_) : -200.0;
        return true;
    }
    static double lufs(double p) { return p > 0 ? -0.691 + 10.0 * std::log10(p) : -200.0; }
    double momentary() const { return mom_; }
    double shortTerm() const { return st_; }
    double blockPower() const { return blockPow_; }
    double shortTermPower() const { return stPow_; }
    bool haveBlock() const { return nHops_ >= 4; }
    bool haveShortTerm() const { return nHops_ >= 30; }

private:
    Biquad k1_[2], k2_[2];
    int hopLen_ = 4410, cnt_ = 0, nHops_ = 0, head_ = 0;
    double acc_ = 0, hops_[30] = {}, mom_ = -200, st_ = -200, blockPow_ = 0, stPow_ = 0;
};

// Worker-side gated statistics (integrated loudness and LRA) on 0.01 LU histograms.
class GatedStats
{
public:
    static constexpr double kLo = -70.0, kHi = 10.0, kStep = 0.01;
    static constexpr int kBins = 8000;
    void init() { cnt_.assign(kBins, 0); pow_.assign(kBins, 0.0); stCnt_.assign(kBins, 0); stPow_.assign(kBins, 0.0); reset(); }
    void reset()
    {
        std::fill(cnt_.begin(), cnt_.end(), 0); std::fill(pow_.begin(), pow_.end(), 0.0);
        std::fill(stCnt_.begin(), stCnt_.end(), 0); std::fill(stPow_.begin(), stPow_.end(), 0.0);
        nBlk_ = nSt_ = 0; sumBlk_ = sumSt_ = 0;
    }
    static int bin(double lufs) { return clampv((int)std::floor((lufs - kLo) / kStep), 0, kBins - 1); }

    void addBlock(double power)   // 400 ms block mean square (K-weighted, summed channels)
    {
        const double l = LoudnessFrontEnd::lufs(power);
        if (l < kLo) return;                                     // absolute gate
        const int b = bin(l); ++cnt_[(size_t)b]; pow_[(size_t)b] += power; ++nBlk_; sumBlk_ += power;
    }
    void addShortTerm(double power)
    {
        const double l = LoudnessFrontEnd::lufs(power);
        if (l < kLo) return;
        const int b = bin(l); ++stCnt_[(size_t)b]; stPow_[(size_t)b] += power; ++nSt_; sumSt_ += power;
    }
    double integrated() const
    {
        if (nBlk_ == 0) return -200.0;
        const double rel = LoudnessFrontEnd::lufs(sumBlk_ / (double)nBlk_) - 10.0;
        double p = 0; long n = 0;
        for (int b = 0; b < kBins; ++b)
        {
            if (cnt_[(size_t)b] == 0) continue;
            const double lo = kLo + b * kStep;
            if (lo + kStep <= rel) continue;
            if (lo < rel)
            {   // straddling bin: decide by the mean of the bin
                const double mean = LoudnessFrontEnd::lufs(pow_[(size_t)b] / cnt_[(size_t)b]);
                if (mean <= rel) continue;
            }
            p += pow_[(size_t)b]; n += cnt_[(size_t)b];
        }
        return n ? LoudnessFrontEnd::lufs(p / (double)n) : -200.0;
    }
    double lra() const
    {
        if (nSt_ < 2) return 0.0;
        const double rel = LoudnessFrontEnd::lufs(sumSt_ / (double)nSt_) - 20.0;
        long n = 0; int first = bin(rel);
        for (int b = first; b < kBins; ++b) n += stCnt_[(size_t)b];
        if (n < 2) return 0.0;
        auto pct = [&](double q) {
            const double target = q * (double)(n - 1);
            long acc = 0;
            for (int b = first; b < kBins; ++b)
            {
                const long c = stCnt_[(size_t)b];
                if (c && (double)(acc + c - 1) >= target)
                    return LoudnessFrontEnd::lufs(stPow_[(size_t)b] / (double)c);
                acc += c;
            }
            return kHi;
        };
        return std::max(0.0, pct(0.95) - pct(0.10));
    }
private:
    std::vector<long> cnt_, stCnt_;
    std::vector<double> pow_, stPow_;
    long nBlk_ = 0, nSt_ = 0; double sumBlk_ = 0, sumSt_ = 0;
};

// 4x true-peak meter (same interpolator as the limiter: 128 taps per phase Precise, 48 Light),
// max since reset plus per-hop maxima for PSR.
class TruePeakMeter
{
public:
    static constexpr int kN = 128;
    void prepare(int taps = 128) { setTaps(taps); reset(); }
    void setTaps(int taps)
    {
        if (taps == T_) return;
        T_ = taps; off0_ = kN / 2 - T_ / 2;
        for (int ph = 1; ph < 4; ++ph)
        {
            const double mu = ph / 4.0; double sum = 0;
            for (int k = 0; k < kN; ++k) h_[ph - 1][k] = 0.0f;
            for (int k = 0; k < T_; ++k)
            {
                const double off = (double)(k - T_ / 2 + 1), t = mu - off;
                const double sinc = std::fabs(t) < 1e-12 ? 1.0 : std::sin(kPi * t) / (kPi * t);
                const double w = kaiser((t + T_ / 2.0) / T_ * (T_ - 1), T_, 8.0);
                h_[ph - 1][k] = (float)(sinc * w); sum += sinc * w;
            }
            for (int k = 0; k < T_; ++k) h_[ph - 1][k] = (float)(h_[ph - 1][k] / sum);
        }
    }
    void reset() { std::memset(buf_, 0, sizeof(buf_)); pos_ = 0; hopMax_ = 0; prevQ_[0] = prevQ_[1] = 0; }
    inline void process(float l, float r)
    {
        buf_[0][pos_] = l; buf_[0][pos_ + kN] = l; buf_[1][pos_] = r; buf_[1][pos_ + kN] = r;
        if (++pos_ == kN) pos_ = 0;
        float m = std::max(std::fabs(l), std::fabs(r));
        for (int c = 0; c < 2; ++c)
        {
            const float* hist = &buf_[c][pos_];
            const float* w = hist + off0_;
            const float p[5] = { hist[63], dot8(h_[0], w, T_), dot8(h_[1], w, T_), dot8(h_[2], w, T_), hist[64] };
            m = std::max(m, refinedPeak(p, prevQ_[c]));
            prevQ_[c] = p[3];
        }
        hopMax_ = std::max(hopMax_, m);
    }
    float takeHopMax() { const float m = hopMax_; hopMax_ = 0; return m; }
private:
    alignas(16) float h_[3][kN];
    alignas(16) float buf_[2][2 * kN];
    int pos_ = 0, T_ = 0, off0_ = 0;
    float hopMax_ = 0, prevQ_[2] = {0, 0};
};

// 1/3-octave analyser (worker thread)
class SpectrumAnalyser
{
public:
    static constexpr int kN = 16384;
    static constexpr int kBands = 31;
    void init(double fs)
    {
        fs_ = fs; fft_.init(kN);
        win_.resize(kN); in_.resize(kN); spec_.resize(kN + 2);
        double s2 = 0;
        for (int i = 0; i < kN; ++i) { const double w = 0.5 - 0.5 * std::cos(kTwoPi * i / kN); win_[(size_t)i] = (float)w; s2 += w * w; }
        // Parseval with window power s2: a sine of amplitude A puts N A^2 s2 / 4 into the one-sided spectrum,
        // so this scale makes a full-scale sine read 0 dB in its band (pink noise then falls 0 dB/oct per band).
        norm_ = 4.0 / (s2 * (double)kN);
        for (int b = 0; b < kBands; ++b)
        {
            const double fc = 1000.0 * std::pow(2.0, (b - 17) / 3.0);        // band 17 = 1 kHz, band 0 = 19.7 Hz (nominal 20)
            centre_[b] = fc; lo_[b] = fc * std::pow(2.0, -1.0 / 6.0); hi_[b] = fc * std::pow(2.0, 1.0 / 6.0);
            avg_[b] = 0;
        }
    }
    void reset() { for (double& a : avg_) a = 0; }
    double centre(int b) const { return centre_[b]; }

    // samples: kN newest samples (oldest first). dt: seconds since last call. tau: averaging time constant.
    void analyse(const float* samples, double dt, double tau)
    {
        for (int i = 0; i < kN; ++i) in_[(size_t)i] = samples[i] * win_[(size_t)i];
        fft_.forward(in_.data(), spec_.data());
        const double binHz = fs_ / kN;
        const double a = tau > 0 ? std::exp(-dt / tau) : 0.0;
        for (int b = 0; b < kBands; ++b)
        {
            const double k0 = lo_[b] / binHz, k1 = hi_[b] / binHz;
            double p = 0;
            for (int k = (int)std::floor(k0); k <= (int)std::ceil(k1) && k <= kN / 2; ++k)
            {
                // fraction of bin k (width 1 centred on k) that lies inside [k0, k1]
                const double ov = std::min(k1, k + 0.5) - std::max(k0, k - 0.5);
                if (ov <= 0) continue;
                const double re = spec_[(size_t)(2 * k)], im = spec_[(size_t)(2 * k + 1)];
                p += ov * (re * re + im * im);
            }
            p *= norm_;
            avg_[b] = p + a * (avg_[b] - p);
        }
        lastAvgCoef = a;
    }
    // High-resolution display spectrum for the VST3 editor: kHi points, log-spaced 20 Hz .. 20 kHz, each the
    // power in a 1/24-octave window, same averaging and calibration as the bands. Worker writes, editor reads.
    static constexpr int kHi = 256;
    float hiDb[kHi] = {};
    void updateHiRes(double a, double tiltDbPerOct)
    {
        const double binHz = fs_ / kN;
        for (int i = 0; i < kHi; ++i)
        {
            const double f = 20.0 * std::pow(1000.0, (double)i / (kHi - 1));
            const double k0 = f * std::pow(2.0, -1.0 / 48.0) / binHz, k1 = f * std::pow(2.0, 1.0 / 48.0) / binHz;
            double p = 0;
            for (int k = (int)std::floor(k0); k <= (int)std::ceil(k1) && k <= kN / 2; ++k)
            {
                const double ov = std::min(k1, k + 0.5) - std::max(k0, k - 0.5);
                if (ov <= 0) continue;
                const double re = spec_[(size_t)(2 * k)], im = spec_[(size_t)(2 * k + 1)];
                p += ov * (re * re + im * im);
            }
            p = std::max(p * norm_, 1e-20);
            hiAvg_[i] = p + a * (hiAvg_[i] - p);
            hiDb[i] = (float)(10.0 * std::log10(std::max(hiAvg_[i], 1e-20)) + tiltDbPerOct * std::log2(f / 1000.0));
        }
    }
    double lastAvgCoef = 0.0;

    double bandDb(int b, double tiltDbPerOct) const
    {
        const double db = 10.0 * std::log10(std::max(avg_[b], 1e-20));
        return db + tiltDbPerOct * std::log2(centre_[b] / 1000.0);
    }
private:
    double fs_ = 44100, norm_ = 1;
    RealFFT<float> fft_;
    std::vector<float> win_, in_, spec_;
    double centre_[kBands], lo_[kBands], hi_[kBands], avg_[kBands];
    double hiAvg_[kHi] = {};
};

} // namespace ms
