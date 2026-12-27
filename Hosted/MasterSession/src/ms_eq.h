// Master Session - surgical + tonal EQ, natural (minimum) phase and linear phase, mid/side per band.
//
// Both modes are built from ONE description: a fixed list of analog prototype sections, each
// with a channel mask (Mid, Side or both). So switching phase mode changes only the phase,
// not the curve:
//   Natural phase : each section becomes a magnitude-matched double-precision biquad (ms_core.h).
//   Linear phase  : the exact analog magnitude of all sections is sampled on a fine frequency grid,
//                   turned into a zero-phase impulse, Kaiser-windowed (beta 4) to L taps (L = 16384 Precise,
//                   4096 Light) and run through a uniformly partitioned FFT convolver (block 128).
//                   16384 taps hold a 50 Hz Q1 bell within 0.03 dB of the analog curve.
//                   Latency L/2 + 128 samples. A new filter is designed on the worker thread and
//                   cross-faded in over 8 blocks with an S-curve, so moving a band never clicks.
// The EQ always runs in the mid/side domain (M = (L+R)/2, S = (L-R)/2): a "Stereo" band is applied
// to both M and S, which is mathematically identical to applying it to L and R.
#pragma once

#include "ms_core.h"
#include "ms_fft.h"
#include <atomic>
#include <vector>

namespace ms {

enum ChTarget { kChStereo = 0, kChMid = 1, kChSide = 2 };

struct EqSettings
{
    bool   on = true;
    int    hpSlope = 0;   double hpFreq = 20;    int hpCh = 0;    // slope index: 0 Off, 1 6, 2 12, 3 24, 4 36, 5 48 dB/oct
    int    lpSlope = 0;   double lpFreq = 20000; int lpCh = 0;
    static constexpr int kBands = 6;
    double bFreq[kBands] = {80, 400, 2500, 8000, 1000, 12000}, bGain[kBands] = {0, 0, 0, 0, 0, 0},
           bQ[kBands] = {0.7, 0.7, 0.7, 0.7, 0.7, 0.7}; int bCh[kBands] = {0, 0, 0, 0, 0, 0};
    double bassFreq = 100, bassGain = 0, tilt = 0, tiltPivot = 1000, airFreq = 12000, airGain = 0; int tonalCh = 0;

    bool operator==(const EqSettings& o) const
    {
        if (on != o.on || hpSlope != o.hpSlope || hpFreq != o.hpFreq || hpCh != o.hpCh) return false;
        if (lpSlope != o.lpSlope || lpFreq != o.lpFreq || lpCh != o.lpCh) return false;
        for (int b = 0; b < kBands; ++b)
            if (bFreq[b] != o.bFreq[b] || bGain[b] != o.bGain[b] || bQ[b] != o.bQ[b] || bCh[b] != o.bCh[b]) return false;
        return bassFreq == o.bassFreq && bassGain == o.bassGain && tilt == o.tilt && tiltPivot == o.tiltPivot
            && airFreq == o.airFreq && airGain == o.airGain && tonalCh == o.tonalCh;
    }
    bool operator!=(const EqSettings& o) const { return !(*this == o); }
};

inline int slopeOrder(int idx) { static const int o[6] = {0, 1, 2, 4, 6, 8}; return o[clampv(idx, 0, 5)]; }

// One section slot
struct EqSection
{
    bool   active = false;
    int    mask = 3;          // bit0 = Mid, bit1 = Side
    Analog2 proto;
    double wMatch = 1000;     // rad/s
};

constexpr int kEqSlots = 17;  // HP 4, LP 4, bells 6, bass 1, tilt 1, air 1

inline int chMask(int ch) { return ch == kChMid ? 1 : (ch == kChSide ? 2 : 3); }

// Build the fixed slot list from settings. Slot positions never move, so filter states stay put.
inline void buildSections(const EqSettings& s, EqSection out[kEqSlots])
{
    for (int i = 0; i < kEqSlots; ++i) out[i] = EqSection();
    auto w = [](double hz) { return kTwoPi * hz; };

    // High-pass: slots 0..3
    {
        const int N = slopeOrder(s.hpSlope);
        const double w0 = w(s.hpFreq);
        if (N == 1) { out[0].active = true; out[0].proto = protoHP1(w0); out[0].wMatch = w0; out[0].mask = chMask(s.hpCh); }
        else for (int k = 0; k < N / 2; ++k)
        {
            out[k].active = true; out[k].proto = protoHP2(w0, butterQ(N, k)); out[k].wMatch = w0; out[k].mask = chMask(s.hpCh);
        }
    }
    // Low-pass: slots 4..7
    {
        const int N = slopeOrder(s.lpSlope);
        const double w0 = w(s.lpFreq);
        if (N == 1) { out[4].active = true; out[4].proto = protoLP1(w0); out[4].wMatch = w0; out[4].mask = chMask(s.lpCh); }
        else for (int k = 0; k < N / 2; ++k)
        {
            out[4 + k].active = true; out[4 + k].proto = protoLP2(w0, butterQ(N, k)); out[4 + k].wMatch = w0; out[4 + k].mask = chMask(s.lpCh);
        }
    }
    // Bells: slots 8..13
    for (int b = 0; b < EqSettings::kBands; ++b)
    {
        if (std::fabs(s.bGain[b]) < 1e-4) continue;
        EqSection& e = out[8 + b];
        e.active = true; e.proto = protoBell(w(s.bFreq[b]), s.bGain[b], s.bQ[b]); e.wMatch = w(s.bFreq[b]); e.mask = chMask(s.bCh[b]);
    }
    const int tm = chMask(s.tonalCh);
    if (std::fabs(s.bassGain) > 1e-4) { EqSection& e = out[14]; e.active = true; e.proto = protoLowShelf(w(s.bassFreq), s.bassGain, 0.55); e.wMatch = w(s.bassFreq); e.mask = tm; }
    if (std::fabs(s.tilt) > 1e-4)     { EqSection& e = out[15]; e.active = true; e.proto = protoTilt(w(s.tiltPivot), s.tilt); e.wMatch = w(s.tiltPivot); e.mask = tm; }
    if (std::fabs(s.airGain) > 1e-4)  { EqSection& e = out[16]; e.active = true; e.proto = protoHighShelf(w(s.airFreq), s.airGain, 0.5); e.wMatch = w(s.airFreq); e.mask = tm; }
}

// Exact analog magnitude of the whole EQ for one channel (bit = 1 Mid, 2 Side) at f Hz.
inline double eqAnalogMag(const EqSection sec[kEqSlots], int chBit, double hz)
{
    const double wv = kTwoPi * hz;
    double m2 = 1.0;
    for (int i = 0; i < kEqSlots; ++i) if (sec[i].active && (sec[i].mask & chBit)) m2 *= sec[i].proto.mag2(wv);
    return std::sqrt(m2);
}

// ---------------------------------------------------------------------------
// Natural-phase engine (audio thread). Parameters are smoothed per 32-sample sub-block.
// ---------------------------------------------------------------------------
class NaturalEq
{
public:
    void prepare(double fs) { fs_ = fs; grid_.init(fs); reset(); first_ = true; }
    void reset() { for (auto& c : biq_) for (auto& b : c) b.reset(); }

    // Smoothly move toward target settings (call once per sub-block); recomputes coefficients if needed.
    void update(const EqSettings& target, double subBlockSeconds)
    {
        rampLen_ = std::max(1, (int)std::lround(subBlockSeconds * fs_));
        if (first_) { cur_ = target; first_ = false; design(true); return; }
        const double a = 1.0 - std::exp(-subBlockSeconds / 0.025);    // 25 ms smoothing
        EqSettings n = target;     // discrete fields jump
        bool changed = false;
        auto sm = [&](double& c, double t, bool logDomain) {
            double v;
            if (logDomain) v = std::exp(std::log(c) + a * (std::log(t) - std::log(c)));
            else v = c + a * (t - c);
            if (std::fabs(v - t) < (logDomain ? 1e-5 * t : 1e-5)) v = t;
            if (v != c) changed = true;
            return v;
        };
        n.hpFreq = sm(cur_.hpFreq, target.hpFreq, true);
        n.lpFreq = sm(cur_.lpFreq, target.lpFreq, true);
        for (int b = 0; b < EqSettings::kBands; ++b)
        {
            n.bFreq[b] = sm(cur_.bFreq[b], target.bFreq[b], true);
            n.bGain[b] = sm(cur_.bGain[b], target.bGain[b], false);
            n.bQ[b]    = sm(cur_.bQ[b], target.bQ[b], true);
        }
        n.bassFreq = sm(cur_.bassFreq, target.bassFreq, true);  n.bassGain = sm(cur_.bassGain, target.bassGain, false);
        n.tilt = sm(cur_.tilt, target.tilt, false);             n.tiltPivot = sm(cur_.tiltPivot, target.tiltPivot, true);
        n.airFreq = sm(cur_.airFreq, target.airFreq, true);     n.airGain = sm(cur_.airGain, target.airGain, false);
        if (n != cur_ || changed) { cur_ = n; design(); }
    }

    // Coefficients glide sample by sample to each new design (no 32-sample steps), and the sections run in
    // direct form I, which stays clean while its coefficients move. Together: no zipper noise or crackle when
    // a band is swept quickly (for example dragging a node on the EQ graph).
    inline void process(double& m, double& s)
    {
        if (rampLeft_ > 0)
        {
            if (--rampLeft_ == 0)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < kEqSlots; ++i) if (use_[c][i]) biq_[c][i].k = tgt_[c][i];
                retireFaded();
            }
            else
            {
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < kEqSlots; ++i)
                        if (use_[c][i])
                        {
                            BiquadCoef& k = biq_[c][i].k; const BiquadCoef& d = dk_[c][i];
                            k.b0 += d.b0; k.b1 += d.b1; k.b2 += d.b2; k.a1 += d.a1; k.a2 += d.a2;
                        }
            }
        }
        for (int i = 0; i < kEqSlots; ++i)
        {
            if (use_[0][i]) m = biq_[0][i].process(m);
            if (use_[1][i]) s = biq_[1][i].process(s);
        }
    }

    const EqSettings& current() const { return cur_; }

private:
    void design(bool snap = false)
    {
        EqSection sec[kEqSlots];
        buildSections(cur_, sec);
        // finish any glide still running, so each new one starts from exact coefficients
        if (rampLeft_ > 0) for (int c = 0; c < 2; ++c) for (int i = 0; i < kEqSlots; ++i) if (use_[c][i]) biq_[c][i].k = tgt_[c][i];
        const double inv = 1.0 / rampLen_;
        for (int i = 0; i < kEqSlots; ++i)
        {
            BiquadCoef k;
            if (sec[i].active) k = lsMatchedDesign(sec[i].proto, grid_, sec[i].wMatch);
            for (int c = 0; c < 2; ++c)
            {
                const bool u = sec[i].active && (sec[i].mask & (1 << c));
                Df1& f = biq_[c][i];
                if (u && !use_[c][i])
                {   // a section coming alive starts as a pass-through and glides into shape (no reset click)
                    f.k = BiquadCoef(); f.prime();
                }
                if (!u && use_[c][i])
                {   // a section going away glides to pass-through first, then switches off
                    tgt_[c][i] = BiquadCoef();
                    if (snap) { use_[c][i] = false; f.k = BiquadCoef(); continue; }
                    fading_[c][i] = true;
                }
                else if (u) { tgt_[c][i] = k; fading_[c][i] = false; use_[c][i] = true; }
                if (use_[c][i])
                {
                    if (snap) { f.k = tgt_[c][i]; dk_[c][i] = BiquadCoef(); }
                    else
                    {
                        const BiquadCoef& a = f.k; const BiquadCoef& b = tgt_[c][i];
                        dk_[c][i].b0 = (b.b0 - a.b0) * inv; dk_[c][i].b1 = (b.b1 - a.b1) * inv; dk_[c][i].b2 = (b.b2 - a.b2) * inv;
                        dk_[c][i].a1 = (b.a1 - a.a1) * inv; dk_[c][i].a2 = (b.a2 - a.a2) * inv;
                    }
                }
            }
        }
        rampLeft_ = snap ? 0 : rampLen_;
    }
    // called after a glide ends: sections that faded to pass-through are switched off
    void retireFaded()
    {
        for (int c = 0; c < 2; ++c) for (int i = 0; i < kEqSlots; ++i)
            if (fading_[c][i]) { fading_[c][i] = false; use_[c][i] = false; biq_[c][i].k = BiquadCoef(); }
    }

    // direct form I: input and output history, robust under time-varying coefficients
    struct Df1
    {
        BiquadCoef k;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        inline double process(double x)
        {
            const double y = k.b0 * x + k.b1 * x1 + k.b2 * x2 - k.a1 * y1 - k.a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
        void reset() { x1 = x2 = y1 = y2 = 0; }
        void prime() { reset(); }   // pass-through coefficients ignore history; it refills from the signal at once
    };

    double fs_ = 44100;
    LsGrid grid_;
    bool first_ = true;
    EqSettings cur_;
    Df1 biq_[2][kEqSlots];
    BiquadCoef tgt_[2][kEqSlots], dk_[2][kEqSlots];
    bool use_[2][kEqSlots] = {};
    bool fading_[2][kEqSlots] = {};
    int rampLeft_ = 0, rampLen_ = 64;
};

// ---------------------------------------------------------------------------
// Linear-phase FIR designer (worker thread; allocates).
// ---------------------------------------------------------------------------
struct LinearFilterSet          // frequency-domain partitions for M and S, structure-of-arrays
{
    int P = 0, B = 0, bins = 0;
    std::vector<float> re[2], im[2];   // [channel][p * bins + k]
    void allocate(int partitions, int block)
    {
        P = partitions; B = block; bins = block + 1;
        for (int c = 0; c < 2; ++c) { re[c].assign((size_t)(P * bins), 0.0f); im[c].assign((size_t)(P * bins), 0.0f); }
    }
};

class LinearDesigner
{
public:
    void init(int maxTaps, int block)
    {
        maxTaps_ = maxTaps; B_ = block;
        gridFft_.init(4 * maxTaps);                      // frequency grid 4x finer than the filter length
        grid_.assign((size_t)(4 * maxTaps + 2), 0.0);
        imp_.assign((size_t)(4 * maxTaps), 0.0);
        part_.init(2 * block);
        tmpIn_.assign((size_t)(2 * block), 0.0f);
        tmpOut_.assign((size_t)(2 * block + 2), 0.0f);
    }

    // Design an L-tap linear-phase filter set (L <= maxTaps, multiple of B) for settings s.
    void design(const EqSettings& s, double fs, int L, LinearFilterSet& out, double* impulseOut[2] = nullptr)
    {
        EqSection sec[kEqSlots];
        buildSections(s, sec);
        const int G = 4 * maxTaps_;                // frequency grid (FFT size)
        const int P = L / B_;
        if (out.P != P || out.B != B_) out.allocate(P, B_);
        const double beta = 4.0;                   // Kaiser: narrow main lobe = best low-frequency resolution
        const double norm = besselI0(beta);
        RealFFT<double>& f = gridFft_;
        if (f.size() != G) f.init(G);

        for (int c = 0; c < 2; ++c)
        {
            const int bit = 1 << c;
            for (int k = 0; k <= G / 2; ++k)
            {
                const double hz = (double)k * fs / (double)G;
                grid_[(size_t)(2 * k)] = s.on ? eqAnalogMag(sec, bit, hz) : 1.0;
                grid_[(size_t)(2 * k + 1)] = 0.0;
            }
            f.inverse(grid_.data(), imp_.data());   // zero-phase, circular impulse around index 0
            // centre at L/2, Kaiser window over L+1 points (last point dropped, its weight ~ 1e-4)
            const int c0 = L / 2;
            for (int p = 0; p < P; ++p)
            {
                for (int n = 0; n < B_; ++n)
                {
                    const int t = p * B_ + n;                  // tap index 0..L-1
                    const int off = t - c0;                    // offset from centre
                    const double hv = imp_[(size_t)((off % G + G) % G)];
                    const double r = (2.0 * t / (double)L) - 1.0;
                    const double wv = besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / norm;
                    const double v = hv * wv;
                    tmpIn_[(size_t)n] = (float)v;
                    if (impulseOut && impulseOut[c]) impulseOut[c][t] = v;
                }
                for (int n = B_; n < 2 * B_; ++n) tmpIn_[(size_t)n] = 0.0f;
                part_.forward(tmpIn_.data(), tmpOut_.data());
                for (int k = 0; k <= B_; ++k)
                {
                    out.re[c][(size_t)(p * (B_ + 1) + k)] = tmpOut_[(size_t)(2 * k)];
                    out.im[c][(size_t)(p * (B_ + 1) + k)] = tmpOut_[(size_t)(2 * k + 1)];
                }
            }
        }
    }

private:
    int maxTaps_ = 0, B_ = 128;
    RealFFT<double> gridFft_;
    RealFFT<float> part_;
    std::vector<double> grid_, imp_;
    std::vector<float> tmpIn_, tmpOut_;
};

// ---------------------------------------------------------------------------
// Uniformly partitioned overlap-save convolver for 2 channels (M, S), with filter cross-fade.
// Audio thread; allocation only in prepare().
// ---------------------------------------------------------------------------
class PartitionedConvolver
{
public:
    static constexpr int B = 128;
    static constexpr int kFadeBlocks = 8;      // ~21 ms at 48 kHz, S-shaped: no corners to click on

    void prepare(int maxPartitions)
    {
        maxP_ = maxPartitions;
        fft_.init(2 * B);
        for (int c = 0; c < 2; ++c)
        {
            fdlRe_[c].assign((size_t)(maxP_ * (B + 1)), 0.0f);
            fdlIm_[c].assign((size_t)(maxP_ * (B + 1)), 0.0f);
            frame_[c].assign((size_t)(2 * B), 0.0f);
            inBlock_[c].assign((size_t)B, 0.0f);
            outBlock_[c].assign((size_t)B, 0.0f);
        }
        spec_.assign((size_t)(2 * B + 2), 0.0f);
        accRe_.assign((size_t)(B + 1), 0.0f); accIm_.assign((size_t)(B + 1), 0.0f);
        tOut_.assign((size_t)(2 * B), 0.0f);
        yNew_.assign((size_t)B, 0.0f);
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            std::fill(fdlRe_[c].begin(), fdlRe_[c].end(), 0.0f); std::fill(fdlIm_[c].begin(), fdlIm_[c].end(), 0.0f);
            std::fill(frame_[c].begin(), frame_[c].end(), 0.0f);
            std::fill(inBlock_[c].begin(), inBlock_[c].end(), 0.0f); std::fill(outBlock_[c].begin(), outBlock_[c].end(), 0.0f);
        }
        pos_ = 0; head_ = 0;
    }

    // Filter sets are owned elsewhere. cur must be non-null before processing.
    void setFilter(const LinearFilterSet* f) { cur_ = f; next_ = nullptr; fade_ = 0; }
    bool busyFading() const { return next_ != nullptr; }
    void beginFade(const LinearFilterSet* f) { if (!cur_) { cur_ = f; return; } next_ = f; fade_ = 0; }
    const LinearFilterSet* current() const { return cur_; }
    const LinearFilterSet* fadingTo() const { return next_; }

    // Latency is exactly B samples on top of the FIR's own delay.
    inline void process(float& m, float& s)
    {
        inBlock_[0][(size_t)pos_] = m; inBlock_[1][(size_t)pos_] = s;
        m = outBlock_[0][(size_t)pos_]; s = outBlock_[1][(size_t)pos_];
        if (++pos_ == B) { pos_ = 0; runBlock(); }
    }

private:
    void runBlock()
    {
        head_ = (head_ == 0) ? maxP_ - 1 : head_ - 1;      // newest spectrum goes to slot head_
        const int bins = B + 1;
        const LinearFilterSet* a = cur_;
        const LinearFilterSet* bset = next_;
        for (int c = 0; c < 2; ++c)
        {
            // frame = [previous block | new block]
            float* fr = frame_[c].data();
            std::memmove(fr, fr + B, sizeof(float) * B);
            std::memcpy(fr + B, inBlock_[c].data(), sizeof(float) * B);
            fft_.forward(fr, spec_.data());
            float* xr = &fdlRe_[c][(size_t)(head_ * bins)];
            float* xi = &fdlIm_[c][(size_t)(head_ * bins)];
            for (int k = 0; k < bins; ++k) { xr[k] = spec_[(size_t)(2 * k)]; xi[k] = spec_[(size_t)(2 * k + 1)]; }

            if (!a) { for (int n = 0; n < B; ++n) outBlock_[c][(size_t)n] = 0.0f; continue; }
            convolve(c, *a, outBlock_[c].data());
            if (bset)
            {
                convolve(c, *bset, yNew_.data());
                const float g0 = (float)fade_ / kFadeBlocks, g1 = (float)(fade_ + 1) / kFadeBlocks;
                for (int n = 0; n < B; ++n)
                {
                    const float lin = g0 + (g1 - g0) * ((float)n + 0.5f) / (float)B;
                    const float g = lin * lin * (3.0f - 2.0f * lin);     // smoothstep: zero slope at both ends
                    outBlock_[c][(size_t)n] += g * (yNew_[(size_t)n] - outBlock_[c][(size_t)n]);
                }
            }
        }
        if (bset && ++fade_ >= kFadeBlocks) { cur_ = bset; next_ = nullptr; fade_ = 0; }
    }

    void convolve(int c, const LinearFilterSet& h, float* y)
    {
        const int bins = B + 1;
        float* ar = accRe_.data(); float* ai = accIm_.data();
        for (int k = 0; k < bins; ++k) { ar[k] = 0.0f; ai[k] = 0.0f; }
        const int P = std::min(h.P, maxP_);
        for (int p = 0; p < P; ++p)
        {
            int slot = head_ + p; if (slot >= maxP_) slot -= maxP_;
            const float* xr = &fdlRe_[c][(size_t)(slot * bins)];
            const float* xi = &fdlIm_[c][(size_t)(slot * bins)];
            const float* hr = &h.re[c][(size_t)(p * bins)];
            const float* hi = &h.im[c][(size_t)(p * bins)];
            for (int k = 0; k < bins; ++k)
            {
                ar[k] += xr[k] * hr[k] - xi[k] * hi[k];
                ai[k] += xr[k] * hi[k] + xi[k] * hr[k];
            }
        }
        for (int k = 0; k < bins; ++k) { spec_[(size_t)(2 * k)] = ar[k]; spec_[(size_t)(2 * k + 1)] = ai[k]; }
        fft_.inverse(spec_.data(), tOut_.data());
        std::memcpy(y, tOut_.data() + B, sizeof(float) * B);   // overlap-save: keep the last B samples
    }

    int maxP_ = 0, pos_ = 0, head_ = 0, fade_ = 0;
    RealFFT<float> fft_;
    std::vector<float> fdlRe_[2], fdlIm_[2], frame_[2], inBlock_[2], outBlock_[2];
    std::vector<float> spec_, accRe_, accIm_, tOut_, yNew_;
    const LinearFilterSet* cur_ = nullptr;
    const LinearFilterSet* next_ = nullptr;
};

} // namespace ms
