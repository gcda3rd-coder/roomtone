// Roomtone effects - multiband crossover. SPDX-License-Identifier: GPL-3.0-or-later
#include "roomtone/fx/Crossover.h"

#include <algorithm>

namespace roomtone::fx {

void Crossover::prepare(double sampleRate) {
    sr_ = sampleRate;
    reset();
}

void Crossover::reset() { st_ = {}; }

void Crossover::setup(int bands, const double* freqs) {
    bands_ = std::clamp(bands, 1, kMaxBands);
    std::array<double, kMaxBands> f {};
    for (int i = 0; i < bands_ - 1; ++i) f[size_t(i)] = std::clamp(freqs[i], 20.0, sr_ * 0.45);
    std::sort(f.begin(), f.begin() + std::max(0, bands_ - 1));
    for (int i = 1; i < bands_ - 1; ++i) f[size_t(i)] = std::max(f[size_t(i)], f[size_t(i - 1)] * 1.25);   // at least a third of an octave apart
    for (int i = 0; i < bands_ - 1; ++i) {
        freqs_[size_t(i)] = f[size_t(i)];
        lp_[size_t(i)] = SvfCoeffs::lowPass(sr_, f[size_t(i)], 0.70710678);
        hp_[size_t(i)] = SvfCoeffs::highPass(sr_, f[size_t(i)], 0.70710678);
        ap_[size_t(i)] = SvfCoeffs::allPass(sr_, f[size_t(i)], 0.70710678);
    }
}

std::complex<double> Crossover::bandResponse(int b, double f) const {
    std::complex<double> h(1.0, 0.0);
    for (int c = 0; c < bands_ - 1; ++c) {
        if (b == c) {
            const auto lo = lp_[size_t(c)].response(f, sr_);
            h *= lo * lo;
            for (int a = c + 1; a < bands_ - 1; ++a) h *= ap_[size_t(a)].response(f, sr_);
            return h;
        }
        const auto hi = hp_[size_t(c)].response(f, sr_);
        h *= hi * hi;
    }
    return h;   // the top band
}

void Crossover::flushDenormals() {
    for (auto& ch : st_) {
        for (auto& p : ch.lp) for (auto& x : p) x.flushDenormals();
        for (auto& p : ch.hp) for (auto& x : p) x.flushDenormals();
        for (auto& p : ch.ap) for (auto& x : p) x.flushDenormals();
    }
}

} // namespace roomtone::fx
