// Master Session - bus "glue" compressor and 4-band multiband dynamics.
//
// Gain computers follow Giannoulis, Massberg & Reiss, "Digital Dynamic Range Compressor Design"
// (JAES 2012): log-domain level, soft-knee static curve, smooth decoupled peak detector applied to
// the gain reduction (so attack and release are exactly the times you set).
//
// Glue: stereo-linked VCA-style bus compressor, ratios 1.5/2/3/4/10, attack 0.1..30 ms,
//   release 0.1..1.2 s or Auto. Auto = program-dependent two-stage release: a fast stage recovers
//   transient reduction in ~100 ms while a slow stage (attack 150 ms, release 1.2 s) holds the
//   sustained reduction, and the deeper of the two is applied. Side-chain high-pass, parallel mix.
// Multiband: 4 bands on Linkwitz-Riley 24 dB/oct crossovers with all-pass compensation, so with no
//   compression the bands sum to a flat magnitude response. Per band threshold, ratio, makeup;
//   shared attack/release scaled per band (lows slower, highs faster).
#pragma once

#include "ms_core.h"

namespace ms {

struct GainComputer
{
    float T = 0, R = 1, W = 6;   // threshold dB, ratio, knee width dB
    inline float grDb(float x) const   // gain reduction in dB (>= 0)
    {
        const float over = x - T;
        if (2.0f * over < -W) return 0.0f;
        const float slope = 1.0f - 1.0f / R;
        if (2.0f * over > W) return slope * over;
        const float t = over + 0.5f * W;
        return slope * t * t / (2.0f * W);
    }
};

struct DecoupledSmoother        // smooth decoupled detector on a gain-reduction signal (dB)
{
    float y = 0, aA = 0, aR = 0;
    void set(double attackMs, double releaseMs, double fs)
    {
        aA = attackMs <= 0 ? 0.0f : (float)std::exp(-1.0 / (attackMs * 0.001 * fs));
        aR = releaseMs <= 0 ? 0.0f : (float)std::exp(-1.0 / (releaseMs * 0.001 * fs));
    }
    inline float process(float gr)
    {
        const float a = gr > y ? aA : aR;
        y = gr + a * (y - gr);
        return y;
    }
};

// ---------------------------------------------------------------------------
class GlueComp
{
public:
    void prepare(double fs) { fs_ = fs; reset(); }
    void reset() { for (auto& b : sc_) { b[0].reset(); b[1].reset(); } fast_.y = slow_.y = 0; mix_.snap(mixT_); gain_.snap(1.0); }

    void set(float thrDb, float ratio, float attackMs, float releaseMs /* <0 = auto */, float makeupDb, float scHpfHz, float mix)
    {
        gc_.T = thrDb; gc_.R = ratio; gc_.W = 6.0f;
        autoRel_ = releaseMs < 0;
        if (autoRel_) { fast_.set(attackMs, 100.0, fs_); slow_.set(150.0, 1200.0, fs_); }
        else { fast_.set(attackMs, releaseMs, fs_); }
        makeup_ = makeupDb;
        if (scHpfHz != scHz_)
        {
            scHz_ = scHpfHz;
            for (auto& b : sc_) { b[0].k = scHpfHz > 0 ? bilinearHP(fs_, scHpfHz, 0.70710678) : BiquadCoef(); b[1].k = b[0].k; }
        }
        mixT_ = mix;
        mix_.setTime(20.0, fs_);
        gain_.setTime(5.0, fs_);
    }

    // In-place on L/R. Returns the deepest gain reduction (dB, positive) in this block.
    float process(float* L, float* R, int n)
    {
        float maxGr = 0.0f, maxIn = -120.0f;
        for (int i = 0; i < n; ++i)
        {
            double sl = L[i], sr = R[i];
            if (scHz_ > 0) { sl = sc_[0][0].process(sc_[0][1].process(sl)); sr = sc_[1][0].process(sc_[1][1].process(sr)); }
            const float lvl = (float)std::max(std::fabs(sl), std::fabs(sr));
            const float x = fastGainToDb(lvl + 1e-12f);
            maxIn = std::max(maxIn, x);
            const float gr = gc_.grDb(x);
            float g = fast_.process(gr);
            if (autoRel_) g = std::max(g, slow_.process(g));
            maxGr = std::max(maxGr, g);
            const float wet = fastDbToGain(makeup_ - g);
            const float m = (float)mix_.next(mixT_);
            const float gain = 1.0f + m * (wet - 1.0f);       // parallel: dry + mix * (wet - dry)
            L[i] *= gain; R[i] *= gain;
        }
        lastInDb = maxIn;
        return maxGr;
    }

    float lastInDb = -120.0f;     // detector level of the last block (for the editor's transfer-curve dot)
private:
    double fs_ = 44100;
    GainComputer gc_;
    DecoupledSmoother fast_, slow_;
    bool autoRel_ = false;
    float makeup_ = 0, scHz_ = -1, mixT_ = 1;
    Biquad sc_[2][2];
    Smooth mix_, gain_;
};

// ---------------------------------------------------------------------------
class Multiband
{
public:
    static constexpr int kBands = 4;

    void prepare(double fs) { fs_ = fs; setCrossovers(120, 1000, 5000, true); reset(); }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { x1_[c].reset(); x2_[c].reset(); x3_[c].reset(); ap1_[c].reset(); ap3_[c].reset(); }
        for (auto& d : det_) d.y = 0;
        for (int b = 0; b < kBands; ++b) mk_[b].snap(mkT_[b]);   // makeup smoothers hold dB values
    }

    void setCrossovers(double f1, double f2, double f3, bool force = false)
    {
        f1 = clampv(f1, 20.0, 0.45 * fs_); f2 = clampv(f2, f1 * 1.5, 0.45 * fs_); f3 = clampv(f3, f2 * 1.5, 0.45 * fs_);
        if (!force && f1 == f1_ && f2 == f2_ && f3 == f3_) return;
        f1_ = f1; f2_ = f2; f3_ = f3;
        for (int c = 0; c < 2; ++c)
        {
            x1_[c].set(fs_, f1); x2_[c].set(fs_, f2); x3_[c].set(fs_, f3);
            ap1_[c].set(fs_, f1); ap3_[c].set(fs_, f3);
        }
    }

    void setBand(int b, float thrDb, float ratio, float makeupDb, float attackMs, float releaseMs)
    {
        static const float scale[kBands] = {1.6f, 1.0f, 0.7f, 0.5f};
        gc_[b].T = thrDb; gc_[b].R = std::max(1.0f, ratio); gc_[b].W = 6.0f;
        det_[b].set(attackMs * scale[b], releaseMs * scale[b], fs_);
        mkT_[b] = makeupDb;
        mk_[b].setTime(20.0, fs_);
    }

    // In place. grOut[b] receives the deepest reduction per band in this block (dB).
    void process(float* L, float* R, int n, float grOut[kBands])
    {
        for (int b = 0; b < kBands; ++b) grOut[b] = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            double band[2][kBands];
            const double in[2] = {L[i], R[i]};
            for (int c = 0; c < 2; ++c)
            {
                double lo, hi, b0, b1, b2, b3;
                x2_[c].process(in[c], lo, hi);
                lo = ap3_[c].process(lo);          // low branch gets the X3 all-pass
                hi = ap1_[c].process(hi);          // high branch gets the X1 all-pass
                x1_[c].process(lo, b0, b1);
                x3_[c].process(hi, b2, b3);
                band[c][0] = b0; band[c][1] = b1; band[c][2] = b2; band[c][3] = b3;
            }
            double oL = 0, oR = 0;
            for (int b = 0; b < kBands; ++b)
            {
                const float lvl = (float)std::max(std::fabs(band[0][b]), std::fabs(band[1][b]));
                const float gr = det_[b].process(gc_[b].grDb(fastGainToDb(lvl + 1e-12f)));
                grOut[b] = std::max(grOut[b], gr);
                const double g = fastDbToGain((float)mk_[b].next(mkT_[b]) - gr);
                oL += band[0][b] * g; oR += band[1][b] * g;
            }
            L[i] = (float)oL; R[i] = (float)oR;
        }
    }

private:
    double fs_ = 44100, f1_ = 0, f2_ = 0, f3_ = 0;
    LR4 x1_[2], x2_[2], x3_[2];
    LRAllpass ap1_[2], ap3_[2];
    GainComputer gc_[kBands];
    DecoupledSmoother det_[kBands];
    Smooth mk_[kBands];
    float mkT_[kBands] = {0, 0, 0, 0};
};

} // namespace ms
