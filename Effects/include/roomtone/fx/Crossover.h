// Roomtone effects - multiband crossover. SPDX-License-Identifier: GPL-3.0-or-later
//
// Splits a signal into 1-6 bands with Linkwitz-Riley 24 dB/oct crossovers. Bands are split off one after another
// (lowest first); each lower band then passes through the all-pass of every crossover above it, so all bands share
// one phase response and add back up to a flat signal (an all-pass of the original: no level change at any
// frequency). Every multiband effect (compressor, gate, saturation, imager, transient shaper, limiter) uses it.
#pragma once
#include "roomtone/fx/Filters.h"

#include <array>

namespace roomtone::fx {

class Crossover {
public:
    static constexpr int kMaxBands = 6;
    void prepare(double sampleRate);
    void reset();
    // bands 1-6; freqs: bands-1 crossover frequencies, ascending (sorted and spaced if not)
    void setup(int bands, const double* freqs);
    int bands() const { return bands_; }
    double frequency(int i) const { return freqs_[size_t(i)]; }
    // splits one sample of one channel into out[0..bands-1]
    inline void split(int ch, double x, double* out) {
        auto& s = st_[size_t(ch)];
        double rest = x;
        for (int c = 0; c < bands_ - 1; ++c) {
            // LR4 = two Butterworth 2nd-order sections at Q 0.7071 in series
            double lo = s.lp[size_t(c)][0].process(lp_[size_t(c)], rest);
            lo = s.lp[size_t(c)][1].process(lp_[size_t(c)], lo);
            double hi = s.hp[size_t(c)][0].process(hp_[size_t(c)], rest);
            hi = s.hp[size_t(c)][1].process(hp_[size_t(c)], hi);
            // the band below this crossover still needs the phase of every crossover above it
            for (int a = c + 1; a < bands_ - 1; ++a) lo = s.ap[size_t(c)][size_t(a)].process(ap_[size_t(a)], lo);
            out[c] = lo;
            rest = hi;
        }
        out[bands_ - 1] = rest;
    }
    // exact response of band b (complex), for the display and the tests
    std::complex<double> bandResponse(int b, double f) const;
    void flushDenormals();

private:
    struct ChState {
        std::array<std::array<SvfState, 2>, kMaxBands> lp {}, hp {};
        std::array<std::array<SvfState, kMaxBands>, kMaxBands> ap {};
    };
    double sr_ = 48000;
    int bands_ = 1;
    std::array<double, kMaxBands> freqs_ {};
    std::array<SvfCoeffs, kMaxBands> lp_ {}, hp_ {}, ap_ {};
    std::array<ChState, 2> st_ {};
};

} // namespace roomtone::fx
