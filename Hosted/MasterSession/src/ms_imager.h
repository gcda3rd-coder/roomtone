// Master Session - 3-band stereo imager with mono-bass and phase-safe width.
//
// Mid and Side are split into the SAME three Linkwitz-Riley bands, so both carry identical phase
// and L/R never pick up inter-channel phase errors from the crossovers ("phase safe"). Width acts
// on the Side band only: the mono sum (L + R) is untouched by width, whatever the setting.
// Mono Bass: side content below the chosen frequency is removed with an LR4 split (mid gets the
// matching all-pass), so low end is mono without smearing the stereo image above it.
// Safe mode (correlation guard): per band, width above 100 % is pulled back so the band's L/R
// correlation never goes below 0 (it never narrows what you did not widen).
#pragma once

#include "ms_core.h"

namespace ms {

class Imager
{
public:
    void prepare(double fs)
    {
        fs_ = fs;
        envC_ = (float)std::exp(-1.0 / (0.300 * fs));        // 300 ms energy averages
        for (auto& s : w_) s.setTime(30.0, fs);
        setFreqs(250, 4000, 0, true);
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { x1_[c].reset(); x2_[c].reset(); ap2_[c].reset(); mono_[c].reset(); monoAp_.reset(); }
        for (int b = 0; b < 3; ++b) { em_[b] = es_[b] = 0; w_[b].snap(wT_[b]); }
    }
    void setFreqs(double f1, double f2, double monoHz, bool force = false)
    {
        f1 = clampv(f1, 20.0, 0.45 * fs_); f2 = clampv(f2, f1 * 1.5, 0.45 * fs_);
        if (force || f1 != f1_ || f2 != f2_)
        {
            f1_ = f1; f2_ = f2;
            for (int c = 0; c < 2; ++c) { x1_[c].set(fs_, f1); x2_[c].set(fs_, f2); ap2_[c].set(fs_, f2); }
        }
        if (force || monoHz != monoHz_)
        {
            monoHz_ = monoHz;
            if (monoHz > 0) { mono_[1].set(fs_, monoHz); monoAp_.set(fs_, monoHz); }
        }
    }
    void setWidths(float low, float mid, float high, bool safe) { wT_[0] = low; wT_[1] = mid; wT_[2] = high; safe_ = safe; }

    // In place on L/R. corrOut receives the minimum per-band correlation estimate (for display, optional).
    void process(float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const double m = 0.5 * ((double)L[i] + R[i]), s = 0.5 * ((double)L[i] - R[i]);
            double mb[3], sb[3];
            split(0, m, mb); split(1, s, sb);
            double mo = 0, so = 0;
            for (int b = 0; b < 3; ++b)
            {
                em_[b] = (float)(mb[b] * mb[b]) + envC_ * (em_[b] - (float)(mb[b] * mb[b]));
                es_[b] = (float)(sb[b] * sb[b]) + envC_ * (es_[b] - (float)(sb[b] * sb[b]));
                float target = wT_[b];
                if (safe_ && target > 1.0f && es_[b] > 1e-12f)
                {
                    // correlation (Em - w^2 Es) / (Em + w^2 Es) >= 0  <=>  w^2 <= Em / Es
                    const float lim = std::sqrt(em_[b] / es_[b]);
                    target = std::max(1.0f, std::min(target, lim));
                }
                const double wv = w_[b].next(target);
                mo += mb[b]; so += sb[b] * wv;
            }
            if (monoHz_ > 0)
            {
                double lo, hi;
                mono_[1].process(so, lo, hi);       // keep only the side content above the split
                so = hi;
                mo = monoAp_.process(mo);           // mid gets the same all-pass phase
            }
            L[i] = (float)(mo + so); R[i] = (float)(mo - so);
        }
    }

private:
    inline void split(int c, double x, double out[3])
    {
        double lo, rest, mid, hi;
        x1_[c].process(x, lo, rest);
        x2_[c].process(rest, mid, hi);
        out[0] = ap2_[c].process(lo); out[1] = mid; out[2] = hi;
    }

    double fs_ = 44100, f1_ = 0, f2_ = 0, monoHz_ = -1;
    LR4 x1_[2], x2_[2], mono_[2];
    LRAllpass ap2_[2], monoAp_;
    float em_[3] = {0, 0, 0}, es_[3] = {0, 0, 0}, envC_ = 0.9999f, wT_[3] = {1, 1, 1};
    Smooth w_[3];
    bool safe_ = true;
};

} // namespace ms
