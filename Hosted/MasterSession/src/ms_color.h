// Master Session - analog character, harmonic saturation, harmonic exciter, soft/hard clipper.
//
// Aliasing strategy (the reason these sound clean):
//   * Analog character runs at 2x and uses only polynomials of degree <= 3 around a linear core.
//     A cubic at 2x oversampling is mathematically alias-free in the audio band: its highest product
//     (3 x 22.05 kHz) folds back above 22.05 kHz and is removed by the 100 dB decimation filter.
//   * The exciter also uses degree <= 3 polynomials on an envelope-normalised high band (alias-free at 2x).
//   * Saturation (tanh-family), exciter and clipper run at 4x inside a linear-phase oversampler
//     (100 dB stopband Precise, 80 dB Light).
// Every non-linearity has unity small-signal gain, so turning Drive up rounds peaks instead of just
// making things louder, and pre/de-emphasis pairs are exact inverses (transparent at low level).
#pragma once

#include "ms_core.h"

namespace ms {

// First-order section helper (exactly invertible)
struct FirstOrder
{
    double b0 = 1, b1 = 0, a1 = 0, z = 0;
    inline double process(double x) { const double y = b0 * x + z; z = b1 * x - a1 * y; return y; }
    void reset() { z = 0; }
    void setFromBiquad(const BiquadCoef& k) { b0 = k.b0; b1 = k.b1; a1 = k.a1; }
    FirstOrder inverse() const { FirstOrder f; f.b0 = 1.0 / b0; f.b1 = a1 / b0; f.a1 = b1 / b0; return f; }
};

inline BiquadCoef firstOrderShelf(double fs, double hz, double dB, bool high)
{
    // analog: high shelf  (g s + w0)/(s + w0)  ->  0 dB at DC, dB at HF ; low shelf mirrors it
    const double g = std::pow(10.0, dB / 20.0), w0 = kTwoPi * hz;
    Analog2 p;
    if (high) { p.n1 = g; p.n0 = w0; p.d1 = 1; p.d0 = w0; }
    else      { p.n1 = 1; p.n0 = g * w0; p.d1 = 1; p.d0 = w0; }
    p.n2 = p.d2 = 0;
    return matchedDesign(p, fs, w0);
}

// ---------------------------------------------------------------------------
// Analog character (runs at 2x). Models: Console, Tape, Tube, Iron.
// ---------------------------------------------------------------------------
class AnalogStage
{
public:
    enum Model { Console = 0, Tape, Tube, Iron };

    void prepare(double fsHigh) { fs_ = fsHigh; model_ = -1; reset(); }
    void reset() { for (int c = 0; c < 2; ++c) { pre_[c].reset(); de_[c].reset(); dc_[c].reset(); bump_[c].reset(); loss_[c].reset(); } }

    void set(int model, float drive01, float color01)
    {
        drive01 = clampv(drive01, 0.0f, 1.0f); color01 = clampv(color01, 0.0f, 1.0f);
        if (model != model_ || color01 != color_)
        {
            model_ = model; color_ = color01;
            // emphasis pair decides WHERE the non-linearity bites
            BiquadCoef pk;
            switch (model)
            {
                case Tape: pk = firstOrderShelf(fs_, 4000.0, 9.0, true); break;    // HF saturates first (tape)
                case Iron: pk = firstOrderShelf(fs_, 120.0, 9.0, false); break;    // LF saturates first (transformer core)
                default:   pk = BiquadCoef(); break;
            }
            FirstOrder pre; pre.setFromBiquad(pk);
            for (int c = 0; c < 2; ++c) { pre_[c] = pre; de_[c] = pre.inverse(); pre_[c].reset(); de_[c].reset(); }
            // static character EQ scaled by Colour
            BiquadCoef bump, loss;
            switch (model)
            {
                case Tape:    bump = lsMatchedDesign(protoBell(kTwoPi * 75.0, 1.2 * color01, 1.0), grid(), kTwoPi * 75.0);
                              loss = lsMatchedDesign(protoHighShelf(kTwoPi * 16000.0, -1.0 * color01, 0.6), grid(), kTwoPi * 16000.0); break;
                case Tube:    bump = lsMatchedDesign(protoLowShelf(kTwoPi * 90.0, 0.6 * color01, 0.6), grid(), kTwoPi * 90.0);
                              loss = lsMatchedDesign(protoHighShelf(kTwoPi * 12000.0, 0.5 * color01, 0.6), grid(), kTwoPi * 12000.0); break;
                case Iron:    bump = lsMatchedDesign(protoLowShelf(kTwoPi * 60.0, 0.8 * color01, 0.6), grid(), kTwoPi * 60.0);
                              loss = lsMatchedDesign(protoHighShelf(kTwoPi * 18000.0, -0.6 * color01, 0.6), grid(), kTwoPi * 18000.0); break;
                default:      bump = lsMatchedDesign(protoBell(kTwoPi * 120.0, 0.4 * color01, 0.7), grid(), kTwoPi * 120.0);
                              loss = lsMatchedDesign(protoHighShelf(kTwoPi * 14000.0, 0.3 * color01, 0.6), grid(), kTwoPi * 14000.0); break;
            }
            for (int c = 0; c < 2; ++c) { bump_[c].k = color01 > 0 ? bump : BiquadCoef(); loss_[c].k = color01 > 0 ? loss : BiquadCoef(); }
            useEq_ = color01 > 0;
            const double p = std::exp(-kTwoPi * 4.0 / fs_);   // 4 Hz DC blocker
            for (int c = 0; c < 2; ++c) { dc_[c].b0 = 1; dc_[c].b1 = -1; dc_[c].a1 = -p; dc_[c].b0 = 0.5 * (1 + p); dc_[c].b1 = -0.5 * (1 + p); }
        }
        // harmonic coefficients (maximum THD at 0 dBFS about 2 % = -34 dB: subtle, like real hardware)
        const float d = drive01 * drive01;
        switch (model)
        {
            case Console: k2_ = 0.004f * d; k3_ = 0.075f * d; break;
            case Tape:    k2_ = 0.006f * d; k3_ = 0.070f * d; break;
            case Tube:    k2_ = 0.060f * d; k3_ = 0.020f * d; break;
            case Iron:    k2_ = 0.012f * d; k3_ = 0.065f * d; break;
            default:      k2_ = 0; k3_ = 0; break;
        }
    }

    inline double process(int c, double x)
    {
        double u = pre_[c].process(x);
        u = clampv(u, -1.8, 1.8);                     // stays in the monotonic region of the cubic
        double y = u + k2_ * u * u - k3_ * u * u * u;
        if (k2_ > 0) y = dc_[c].process(y);
        y = de_[c].process(y);
        if (useEq_) y = loss_[c].process(bump_[c].process(y));
        return y;
    }

private:
    const LsGrid& grid() { if (grid_.fs != fs_) grid_.init(fs_); return grid_; }
    double fs_ = 88200;
    int model_ = -1; float color_ = -1;
    float k2_ = 0, k3_ = 0;
    bool useEq_ = false;
    FirstOrder pre_[2], de_[2], dc_[2];
    Biquad bump_[2], loss_[2];
    LsGrid grid_;
};

// ---------------------------------------------------------------------------
// Saturation (runs at the colour stage's oversampled rate)
// ---------------------------------------------------------------------------
class Saturator
{
public:
    enum Type { Tape = 0, Tube, Transistor };
    void prepare(double fsHigh) { fs_ = fsHigh; const double p = std::exp(-kTwoPi * 4.0 / fs_);
        for (auto& d : dc_) { d.b0 = 0.5 * (1 + p); d.b1 = -0.5 * (1 + p); d.a1 = -p; } reset(); }
    void reset() { for (auto& d : dc_) d.reset(); }
    void set(int type, float driveDb, float mix01)
    {
        type_ = type; g_ = (float)dbToGain(driveDb); inv_ = 1.0f / g_; mix_ = clampv(mix01, 0.0f, 1.0f);
        bias_ = 0.25f; tb_ = std::tanh(bias_); norm_ = 1.0f / (1.0f - tb_ * tb_);
    }
    inline float process(int c, float x)
    {
        if (mix_ <= 0.0f) return x;
        const float u = g_ * x;
        float y;
        switch (type_)
        {
            case Tube:   y = (tanhApprox(u + bias_) - tb_) * norm_; y = (float)dc_[c].process(y); break;
            case Transistor: { const float v = clampv(u, -1.0f, 1.0f); y = 1.5f * v - 0.5f * v * v * v; y = std::fabs(u) > 1.0f ? (u > 0 ? 1.0f : -1.0f) : y; break; }
            default:     y = tanhApprox(u); break;
        }
        y *= inv_;
        return x + mix_ * (y - x);
    }
private:
    double fs_ = 176400;
    int type_ = 0; float g_ = 1, inv_ = 1, mix_ = 0, bias_ = 0.25f, tb_ = 0, norm_ = 1;
    FirstOrder dc_[2];
};

// ---------------------------------------------------------------------------
// Harmonic exciter: high band -> envelope-normalised 2nd/3rd harmonic generator -> high-pass -> add.
// ---------------------------------------------------------------------------
class Exciter
{
public:
    void prepare(double fsHigh) { fs_ = fsHigh; freq_ = -1; reset(); envC_ = (float)std::exp(-1.0 / (0.010 * fs_)); }
    void reset() { for (int c = 0; c < 2; ++c) { for (auto& b : hp_[c]) b.reset(); for (auto& b : post_[c]) b.reset(); env_[c] = 0; inv_[c] = 0; pk_[c] = 0; n_[c] = 0; } }
    void set(float amount01, float freqHz, int color /*0 even, 1 balanced, 2 odd*/)
    {
        amt_ = 0.35f * clampv(amount01, 0.0f, 1.0f);
        if (freqHz != freq_)
        {
            freq_ = freqHz;
            const BiquadCoef k = bilinearHP(fs_, freqHz, 0.70710678);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 2; ++i) { hp_[c][i].set(k); post_[c][i].set(k); }
        }
        static const float ev[3] = {1.0f, 0.7f, 0.0f}, od[3] = {0.0f, 0.7f, 1.0f};
        even_ = ev[clampv(color, 0, 2)]; odd_ = od[clampv(color, 0, 2)];
    }
    inline float process(int c, float x)
    {
        if (amt_ <= 0.0f) return x;
        const float h = hp_[c][0].process(x);                           // 12 dB/oct split
        env_[c] = h * h + envC_ * (env_[c] - h * h);                 // mean square, 10 ms
        if ((n_[c]++ & 3) == 0)                                       // the 10 ms envelope barely moves in 4 samples
        {
            pk_[c] = 1.41421356f * std::sqrt(env_[c]) + 1e-9f;        // sine-equivalent peak
            inv_[c] = 1.0f / pk_[c];
        }
        const float pk = pk_[c];
        const float u = clampv(h * inv_[c], -2.0f, 2.0f);
        // for a sine, u^2 - 1 is a pure 2nd harmonic and (u^3 - 1.5 u) a pure 3rd (amplitudes matched)
        const float e2 = (u * u - 1.0f) * pk;
        const float e3 = (u * u * u - 1.5f * u) * 1.41421356f * pk;
        const float harm = post_[c][0].process(even_ * e2 + odd_ * e3);  // remove DC / low intermodulation
        return x + amt_ * harm;
    }
private:
    double fs_ = 176400; float freq_ = -1, amt_ = 0, even_ = 1, odd_ = 0, envC_ = 0.999f;
    BiquadF hp_[2][2], post_[2][2];
    float env_[2] = {0, 0}, inv_[2] = {0, 0}, pk_[2] = {0, 0};
    unsigned n_[2] = {0, 0};
};

// ---------------------------------------------------------------------------
// Clipper (oversampled). Soft: C1-continuous quadratic knee starting 6 dB below the ceiling and
// reaching the ceiling exactly; Hard: plain clamp. Both never exceed the ceiling (at the high rate).
// ---------------------------------------------------------------------------
class Clipper
{
public:
    void set(bool soft, float driveDb, float ceilingDb)
    {
        soft_ = soft; drive_ = (float)dbToGain(driveDb); c_ = (float)dbToGain(ceilingDb); invC_ = 1.0f / c_;
    }
    inline float process(float x, float& maxOver)
    {
        const float u = x * drive_ * invC_;          // 1.0 == ceiling
        const float a = std::fabs(u);
        maxOver = std::max(maxOver, a);
        float y;
        if (!soft_) y = clampv(u, -1.0f, 1.0f);
        else
        {
            const float k = 0.5f;                     // knee from 0.5 (-6 dB) to 1.5, ceiling reached at 1.5
            if (a <= 1.0f - k) y = u;
            else if (a >= 1.0f + k) y = u > 0 ? 1.0f : -1.0f;
            else { const float t = a - (1.0f - k); const float v = a - t * t / (4.0f * k); y = u > 0 ? v : -v; }
        }
        return y * c_;
    }
private:
    bool soft_ = true; float drive_ = 1, c_ = 1, invC_ = 1;
};

} // namespace ms
