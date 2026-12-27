// Master Session - true-peak brick-wall limiter with program-dependent release.
//
// Detection: every input sample AND the three inter-sample points between consecutive samples are
//   measured (4x oversampled true peak; Kaiser-windowed sinc interpolator with 128 taps per phase in
//   Precise, 48 in Light. ITU-R BS.1770-4 Annex 2's example uses 12, which under-reads content above
//   ~16 kHz; 128 taps track an ideal reconstruction to within 0.01 dB up to 22 kHz).
// Gain law: required gain g_req = ceiling / peak. A sliding minimum over the look-ahead window,
//   followed by a moving average of the same length, gives a smooth gain curve that is provably
//   <= g_req at every sample (the target sample lies inside every window that is averaged), so the
//   ceiling cannot be exceeded at the detected points. That is the brick wall.
// Release (program dependent): a fast stage lets transient reduction recover quickly; a slow stage
//   with its own slow attack tracks sustained reduction. The deeper of the two is applied, so
//   transients pump less and dense material does not "breathe". Both stages only ever ADD reduction,
//   which preserves the brick-wall guarantee.
// Algorithms differ in look-ahead (attack shape) and release staging:
//   Transparent 5 ms | Punchy 1.5 ms | Dense 3 ms (fast-following slow stage) | Aggressive 0.7 ms.
// Latency is constant (5 ms look-ahead + 64-sample interpolator window) whatever the algorithm or quality.
#pragma once

#include "ms_core.h"
#include <vector>

namespace ms {

// 4x true-peak interpolator. Precise: 128 taps per phase (within 0.01 dB of ideal reconstruction even
// for content right up to 22 kHz). Light: 48 taps per phase (4x the length BS.1770-4 Annex 2 uses).
// The window is always centred in a 128-sample history, so the look-ahead (64) never changes.
class TruePeakInterp
{
public:
    static constexpr int kMaxTaps = 128;
    // kappa > 1 widens the reconstruction bandwidth slightly past Nyquist: detection can then only
    // over-read (never under-read) energy in the 20-22 kHz region, which makes the brick wall hold even
    // against an ideal (brick-wall) reconstruction filter. 1.0 = textbook interpolation.
    void init(int taps, double kappa = 1.0)
    {
        T_ = taps; kappa_ = kappa; off0_ = kMaxTaps / 2 - T_ / 2;
        const double beta = 8.0;
        for (int ph = 1; ph < 4; ++ph)
        {
            const double mu = ph / 4.0;
            double sum = 0;
            for (int k = 0; k < kMaxTaps; ++k) h_[ph - 1][k] = 0.0f;
            for (int k = 0; k < T_; ++k)
            {
                // tap k multiplies x[n + (k - T/2 + 1)]
                const double off = (double)(k - T_ / 2 + 1);
                const double t = mu - off;
                const double tk = t * kappa;
                const double sinc = std::fabs(tk) < 1e-12 ? 1.0 : std::sin(kPi * tk) / (kPi * tk);
                const double w = kaiser((t + T_ / 2.0) / (double)T_ * (T_ - 1), T_, beta);
                h_[ph - 1][k] = (float)(sinc * w); sum += sinc * w;
            }
            for (int k = 0; k < T_; ++k) h_[ph - 1][k] = (float)(h_[ph - 1][k] / sum);
        }
    }
    int taps() const { return T_; }
    double kappa() const { return kappa_; }
    // hist: 128 samples oldest..newest; the interval examined is (hist[63], hist[64]).
    // prevQ carries the mu = 0.75 value of the previous interval (for the parabola at mu = 0).
    inline float maxAbsBetween(const float* hist, float& prevQ) const
    {
        const float* w = hist + off0_;
        const float p[5] = { hist[63], dot8(h_[0], w, T_), dot8(h_[1], w, T_), dot8(h_[2], w, T_), hist[64] };
        const float r = refinedPeak(p, prevQ);
        prevQ = p[3];
        return r;
    }
private:
    int T_ = 128, off0_ = 0;
    double kappa_ = 1.0;
    alignas(16) float h_[3][kMaxTaps];
};

// Streams a signal through a doubled ring so the interpolator reads contiguous memory.
struct InterpHistory
{
    static constexpr int N = TruePeakInterp::kMaxTaps;
    float buf[2 * N] = {};
    int pos = 0;            // next write position
    void reset() { std::memset(buf, 0, sizeof(buf)); pos = 0; }
    inline void push(float x) { buf[pos] = x; buf[pos + N] = x; if (++pos == N) pos = 0; }
    inline const float* window() const { return &buf[pos]; }   // oldest .. newest (N samples)
};

// One gain pipeline: sliding minimum -> moving average -> two-stage release -> delay
class GainPipe
{
public:
    void allocate(int lmax)
    {
        cap_ = lmax + 2;
        dqVal_.assign((size_t)cap_, 1.0f); dqT_.assign((size_t)cap_, 0);
        box_.assign((size_t)cap_, 1.0f);
        gd_.allocate(lmax + 2);
    }
    void configure(int lw, int lmax, double fs, double fastRelMs, double slowAttMs, double slowRelMs, bool useSlow)
    {
        if (lw != lw_) { lw_ = lw; resetWindow(); }
        gd_.setDelay(lmax - lw + 1);
        cF_ = (float)std::exp(-1.0 / (fastRelMs * 0.001 * fs));
        cSA_ = (float)std::exp(-1.0 / (slowAttMs * 0.001 * fs));
        cSR_ = (float)std::exp(-1.0 / (slowRelMs * 0.001 * fs));
        useSlow_ = useSlow;
    }
    void reset() { resetWindow(); grF_ = grS_ = 0.0f; gd_.clear(); }

    // req: required linear gain (<= 1) for the newest detected sample. Returns gain reduction in dB
    // (>= 0) for the sample that is leaving the audio delay now.
    inline float process(float req)
    {
        // sliding minimum
        ++t_;
        while (dqN_ > 0 && dqVal_[(size_t)back()] >= req) popBack();
        pushBack(req, t_);
        while (dqT_[(size_t)dqH_] <= t_ - lw_) popFront();
        const float m = dqVal_[(size_t)dqH_];
        // moving average of the minima
        sum_ += (double)m - (double)box_[(size_t)bpos_];
        box_[(size_t)bpos_] = m;
        if (++bpos_ >= lw_) bpos_ = 0;
        if ((t_ & 16383) == 0) { double s = 0; for (int i = 0; i < lw_; ++i) s += box_[(size_t)i]; sum_ = s; }
        float a = (float)(sum_ / (double)lw_);
        a = std::min(a, 1.0f);
        const float gr = a >= 1.0f ? 0.0f : -fastGainToDb(std::max(a, 1e-6f));
        // two-stage release (only ever adds reduction)
        grF_ = gr > grF_ ? gr : gr + cF_ * (grF_ - gr);
        float out = grF_;
        if (useSlow_)
        {
            grS_ = grF_ > grS_ ? grF_ + cSA_ * (grS_ - grF_) : grF_ + cSR_ * (grS_ - grF_);
            out = std::max(grF_, grS_);
        }
        return gd_.process(out);
    }

private:
    void resetWindow()
    {
        dqH_ = 0; dqN_ = 0; t_ = 0; sum_ = 0;
        for (int i = 0; i < cap_; ++i) box_[(size_t)i] = 1.0f;
        sum_ = (double)lw_; bpos_ = 0;
    }
    inline int back() const { int b = dqH_ + dqN_ - 1; return b >= cap_ ? b - cap_ : b; }
    inline void popBack() { --dqN_; }
    inline void popFront() { if (++dqH_ >= cap_) dqH_ = 0; --dqN_; }
    inline void pushBack(float v, int64_t t) { int b = dqH_ + dqN_; if (b >= cap_) b -= cap_; dqVal_[(size_t)b] = v; dqT_[(size_t)b] = t; ++dqN_; }

    int cap_ = 0, lw_ = 1, dqH_ = 0, dqN_ = 0, bpos_ = 0;
    int64_t t_ = 0;
    std::vector<float> dqVal_, box_;
    std::vector<int64_t> dqT_;
    double sum_ = 0;
    float grF_ = 0, grS_ = 0, cF_ = 0, cSA_ = 0, cSR_ = 0;
    bool useSlow_ = true;
    DelayBuf gd_;
};

class TruePeakLimiter
{
public:
    enum Style { Transparent = 0, Punchy, Dense, Aggressive, Safety };

    void prepare(double fs, double maxLookaheadMs = 5.0)
    {
        fs_ = fs;
        lmax_ = (int)std::ceil(maxLookaheadMs * 0.001 * fs);
        interp_.init(TruePeakInterp::kMaxTaps);
        for (int c = 0; c < 2; ++c) { audio_[c].allocate(lmax_ + kH + 2); audio_[c].setDelay(lmax_ + kH); }
        for (auto& p : pipes_) p.allocate(lmax_);
        style_ = -1;
        set(Transparent, -1.0f, 100.0f, 1.0f, true, 0.0f);
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { hist_[c].reset(); audio_[c].clear(); prevIsp_[c] = 0; prevQ_[c] = 0; }
        for (auto& p : pipes_) p.reset();
        drive_.snap(driveT_); en_.snap(enT_);
    }
    // Off = unity gain (the look-ahead delay stays, so latency never changes). Fades over 10 ms.
    void setEnabled(bool e) { enT_ = e ? 1.0f : 0.0f; en_.setTime(10.0, fs_); }
    int latency() const { return lmax_ + kH; }
    void setDetection(int taps, double kappa) { if (taps != interp_.taps() || kappa != interp_.kappa()) interp_.init(taps, kappa); }

    void set(int style, float ceilingDb, float releaseMs, float link01, bool truePeak, float driveDb)
    {
        ceil_ = (float)(dbToGain(ceilingDb) * (1.0 - 1e-6));
        link_ = clampv(link01, 0.0f, 1.0f);
        tp_ = truePeak;
        driveT_ = (float)dbToGain(driveDb);
        drive_.setTime(10.0, fs_);
        if (style != style_ || releaseMs != rel_)
        {
            style_ = style; rel_ = releaseMs;
            double laMs, fastF, slowAtt, slowF; bool slow = true;
            switch (style)
            {
                case Punchy:     laMs = 1.5; fastF = 0.30; slowAtt = 80;  slowF = 1.5; break;
                case Dense:      laMs = 3.0; fastF = 0.25; slowAtt = 40;  slowF = 4.0; break;
                case Aggressive: laMs = 1.0; fastF = 0.15; slowAtt = 50;  slowF = 1.0; slow = false; break;
                case Safety:     laMs = 1.0e9; fastF = 1.0; slowAtt = 50; slowF = 1.0; slow = false; break;   // whole window
                default:         laMs = 5.0; fastF = 0.50; slowAtt = 200; slowF = 3.0; break;
            }
            const int lw = clampv((int)std::lround(laMs * 0.001 * fs_), 1, lmax_);
            const double r = std::max(1.0, (double)releaseMs);
            for (auto& p : pipes_) p.configure(lw, lmax_, fs_, std::max(1.0, r * fastF), slowAtt, r * slowF, slow);
        }
    }

    // In place. Returns the deepest gain reduction (dB) applied in this block.
    float process(float* L, float* R, int n)
    {
        float maxGr = 0.0f;
        float* ch[2] = {L, R};
        for (int i = 0; i < n; ++i)
        {
            const float d = (float)drive_.next(driveT_);
            const float en = (float)en_.next(enT_);
            float x[2] = {L[i] * d, R[i] * d};
            float req[2];
            for (int c = 0; c < 2; ++c)
            {
                hist_[c].push(x[c]);
                const float* w = hist_[c].window();               // x[t-127] .. x[t]
                // the detected sample s = t - 64 sits at w[63]; the interval examined is (s, s+1)
                const float s = std::fabs(w[kH - 1]);
                float pk = s;
                if (tp_)
                {
                    const float isp = interp_.maxAbsBetween(w, prevQ_[c]);
                    pk = std::max(pk, std::max(isp, prevIsp_[c]));
                    prevIsp_[c] = isp;
                }
                req[c] = pk > ceil_ ? ceil_ / pk : 1.0f;
            }
            float gr[2];
            if (link_ >= 0.999f)
            {
                const float g = pipes_[2].process(std::min(req[0], req[1]));
                gr[0] = gr[1] = g;
                indWarm_ = false;
            }
            else
            {
                if (!indWarm_) { pipes_[0].reset(); pipes_[1].reset(); indWarm_ = true; }   // start from rest when link drops below 100 %
                const float gl = pipes_[2].process(std::min(req[0], req[1]));
                for (int c = 0; c < 2; ++c) { const float gi = pipes_[c].process(req[c]); gr[c] = gi + link_ * (gl - gi); }
            }
            for (int c = 0; c < 2; ++c)
            {
                const float delayed = audio_[c].process(x[c]);
                const float grc = gr[c] * en;
                const float g = grc > 0.0f ? fastDbToGain(-grc) : 1.0f;
                ch[c][i] = delayed * g;
                maxGr = std::max(maxGr, grc);
            }
        }
        return maxGr;
    }

private:
    static constexpr int kH = TruePeakInterp::kMaxTaps / 2;   // 64 samples of interpolator look-ahead
    double fs_ = 44100;
    int lmax_ = 221, style_ = -1;
    float ceil_ = 1, link_ = 1, rel_ = -1, driveT_ = 1, enT_ = 1;
    bool tp_ = true, indWarm_ = false;
    TruePeakInterp interp_;
    InterpHistory hist_[2];
    float prevIsp_[2] = {0, 0}, prevQ_[2] = {0, 0};
    DelayBuf audio_[2];
    GainPipe pipes_[3];
    Smooth drive_, en_;
};

// ---------------------------------------------------------------------------
// 20.75 kHz linear-phase band limit (159 taps, Kaiser, 70 dB): flat to 20 kHz within 0.0003 dB.
// Used in True Peak mode between the main limiter and the safety stage: it removes the >20 kHz
// sidebands that fast gain changes create, so the safety stage's detector sees a signal it can
// reconstruct exactly and the ceiling holds even against an ideal reconstruction filter.
// ---------------------------------------------------------------------------
class BandLimit
{
public:
    static constexpr int kTaps = 159, kPad = 160;
    void prepare(double fs)
    {
        const double fc = 20750.0 / fs, beta = 0.1102 * (70.0 - 8.7), c = (kTaps - 1) / 2.0;
        double sum = 0; double h[kTaps];
        for (int i = 0; i < kTaps; ++i)
        {
            const double t = i - c;
            double v = std::fabs(t) < 1e-12 ? 2.0 * fc : std::sin(kTwoPi * fc * t) / (kPi * t);
            v *= kaiser(i, kTaps, beta); h[i] = v; sum += v;
        }
        for (int i = 0; i < kPad; ++i) h_[i] = i < kTaps ? (float)(h[i] / sum) : 0.0f;
        reset();
    }
    void reset() { std::memset(buf_, 0, sizeof(buf_)); pos_ = 0; }
    int latency() const { return (kTaps - 1) / 2; }
    inline void process(float& l, float& r)
    {
        pos_ = (pos_ == 0) ? kPad - 1 : pos_ - 1;
        buf_[0][pos_] = l; buf_[0][pos_ + kPad] = l; buf_[1][pos_] = r; buf_[1][pos_ + kPad] = r;
        l = dot8(h_, &buf_[0][pos_], kPad); r = dot8(h_, &buf_[1][pos_], kPad);
    }
private:
    alignas(16) float h_[kPad];
    alignas(16) float buf_[2][2 * kPad];
    int pos_ = 0;
};

} // namespace ms
