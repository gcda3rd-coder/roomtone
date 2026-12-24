// Roomtone effects - filter core. SPDX-License-Identifier: GPL-3.0-or-later
//
// One topology-preserving-transform state-variable filter (Andrew Simper's form) gives every shape the 6-band
// effects use. Its exact frequency response is known in closed form, so the displays draw precisely what is
// heard: H(s) = m0 + (m1 s + m2) / (s^2 + k s + 1) with s = j tan(pi f / fs) / g.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

namespace roomtone::fx {

constexpr double kPi = 3.14159265358979323846;

enum class Shape { Bell, LowShelf, HighShelf, Notch, BandPass, LowCut, HighCut, Tilt };

// Coefficients of one second-order section (or a first-order one when firstOrder is set).
struct SvfCoeffs {
    double g = 0, k = 1, a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;
    bool firstOrder = false;   // one-pole low or high pass: y = m0 * x + m2 * lp   (used for odd cut orders)
    static SvfCoeffs make(Shape s, double fs, double freq, double q, double gainDb);
    static SvfCoeffs lowPass(double fs, double freq, double q);
    static SvfCoeffs highPass(double fs, double freq, double q);
    static SvfCoeffs allPass(double fs, double freq, double q);
    static SvfCoeffs onePole(double fs, double freq, bool highPass);
    std::complex<double> response(double f, double fs) const;   // exact, at frequency f
    double magnitudeDb(double f, double fs) const { return 20.0 * std::log10(std::max(std::abs(response(f, fs)), 1e-12)); }
};

// One channel of one section.
struct SvfState {
    double ic1 = 0, ic2 = 0;
    void reset() { ic1 = ic2 = 0; }
    inline double process(const SvfCoeffs& c, double v0) {
        if (c.firstOrder) {   // TPT one-pole: v = g/(1+g) (x - s); lp = v + s
            const double v = c.a1 * (v0 - ic1);
            const double lp = v + ic1;
            ic1 = lp + v;
            return c.m0 * v0 + c.m2 * lp;
        }
        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
    }
    void flushDenormals() {
        if (std::abs(ic1) < 1e-20) ic1 = 0;
        if (std::abs(ic2) < 1e-20) ic2 = 0;
    }
};

// Low or high cut at 6, 12, 18, 24, 36, 48, 72 or 96 dB per octave (Butterworth), or a tilt / any single shape.
// A cascade of up to 8 sections; `response` multiplies them, exactly as the audio does.
class Cascade {
public:
    static constexpr int kMaxSections = 9;
    static constexpr int kSlopes[8] = { 6, 12, 18, 24, 36, 48, 72, 96 };
    void setup(Shape s, double fs, double freq, double q, double gainDb, int slopeDbPerOct = 12);
    std::complex<double> response(double f, double fs) const;
    double magnitudeDb(double f, double fs) const { return 20.0 * std::log10(std::max(std::abs(response(f, fs)), 1e-12)); }
    int sections() const { return n_; }
    const SvfCoeffs& section(int i) const { return c_[size_t(i)]; }
private:
    std::array<SvfCoeffs, kMaxSections> c_ {};
    int n_ = 0;
};

// Stereo state for a Cascade.
struct CascadeState {
    std::array<std::array<SvfState, Cascade::kMaxSections>, 2> s {};
    void reset() { for (auto& ch : s) for (auto& x : ch) x.reset(); }
    inline double process(const Cascade& c, int ch, double x) {
        for (int i = 0; i < c.sections(); ++i) x = s[size_t(ch)][size_t(i)].process(c.section(i), x);
        return x;
    }
    void flushDenormals() { for (auto& ch : s) for (auto& x : ch) x.flushDenormals(); }
};

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double gainToDb(double g) { return 20.0 * std::log10(std::max(g, 1e-12)); }

} // namespace roomtone::fx
