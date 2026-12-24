// Roomtone effects - filter core. SPDX-License-Identifier: GPL-3.0-or-later
#include "roomtone/fx/Filters.h"

#include <algorithm>

namespace roomtone::fx {

namespace {
double prewarp(double fs, double f) { return std::tan(kPi * std::clamp(f, 1.0, fs * 0.4999) / fs); }
void finish(SvfCoeffs& c) {
    c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k));
    c.a2 = c.g * c.a1;
    c.a3 = c.g * c.a2;
}
} // namespace

SvfCoeffs SvfCoeffs::make(Shape s, double fs, double freq, double q, double gainDb) {
    SvfCoeffs c;
    q = std::max(q, 0.025);
    const double A = std::pow(10.0, gainDb / 40.0);
    const double g = prewarp(fs, freq);
    switch (s) {
        case Shape::Bell:      c.g = g; c.k = 1.0 / (q * A); c.m0 = 1; c.m1 = c.k * (A * A - 1); c.m2 = 0; break;
        case Shape::LowShelf:  c.g = g / std::sqrt(A); c.k = 1.0 / q; c.m0 = 1; c.m1 = c.k * (A - 1); c.m2 = A * A - 1; break;
        case Shape::HighShelf: c.g = g * std::sqrt(A); c.k = 1.0 / q; c.m0 = A * A; c.m1 = c.k * (1 - A) * A; c.m2 = 1 - A * A; break;
        case Shape::Notch:     c.g = g; c.k = 1.0 / q; c.m0 = 1; c.m1 = -c.k; c.m2 = 0; break;
        case Shape::BandPass:  c.g = g; c.k = 1.0 / q; c.m0 = 0; c.m1 = c.k; c.m2 = 0; break;   // 0 dB at the centre
        case Shape::LowCut:    return highPass(fs, freq, q);
        case Shape::HighCut:   return lowPass(fs, freq, q);
        case Shape::Tilt:      return make(Shape::HighShelf, fs, freq, 0.5, gainDb);   // (the cascade pairs it)
    }
    finish(c);
    return c;
}

SvfCoeffs SvfCoeffs::lowPass(double fs, double freq, double q) {
    SvfCoeffs c; c.g = prewarp(fs, freq); c.k = 1.0 / std::max(q, 0.025); c.m0 = 0; c.m1 = 0; c.m2 = 1; finish(c); return c;
}
SvfCoeffs SvfCoeffs::highPass(double fs, double freq, double q) {
    SvfCoeffs c; c.g = prewarp(fs, freq); c.k = 1.0 / std::max(q, 0.025); c.m0 = 1; c.m1 = -c.k; c.m2 = -1; finish(c); return c;
}
SvfCoeffs SvfCoeffs::allPass(double fs, double freq, double q) {
    SvfCoeffs c; c.g = prewarp(fs, freq); c.k = 1.0 / std::max(q, 0.025); c.m0 = 1; c.m1 = -2.0 * c.k; c.m2 = 0; finish(c); return c;
}
SvfCoeffs SvfCoeffs::onePole(double fs, double freq, bool hp) {
    SvfCoeffs c;
    c.firstOrder = true;
    c.g = prewarp(fs, freq);
    c.a1 = c.g / (1.0 + c.g);
    c.m0 = hp ? 1.0 : 0.0;
    c.m2 = hp ? -1.0 : 1.0;   // hp = x - lp
    return c;
}

std::complex<double> SvfCoeffs::response(double f, double fs) const {
    const std::complex<double> s(0.0, std::tan(kPi * std::min(f, fs * 0.4999) / fs) / g);
    if (firstOrder) {
        const std::complex<double> lp = 1.0 / (s + 1.0);
        return m0 + m2 * lp;
    }
    const std::complex<double> den = s * s + k * s + 1.0;
    return m0 + (m1 * s + m2) / den;
}

void Cascade::setup(Shape s, double fs, double freq, double q, double gainDb, int slope) {
    n_ = 0;
    if (s == Shape::LowCut || s == Shape::HighCut) {
        // Butterworth of order n = slope / 6; the given q tilts the corner of the last pair (0.707 = flat)
        const int order = std::clamp(slope / 6, 1, 16);
        const bool hp = s == Shape::LowCut;
        if (order % 2 == 1) c_[size_t(n_++)] = SvfCoeffs::onePole(fs, freq, hp);
        const int pairs = order / 2;
        for (int i = 0; i < pairs; ++i) {
            // Butterworth pole pairs: angle pi (2i+1) / 2n (even order) or pi (i+1) / n (odd order, plus the real pole)
            const double angle = order % 2 == 0 ? kPi * (2.0 * i + 1.0) / (2.0 * order) : kPi * double(i + 1) / double(order);
            double qi = 1.0 / (2.0 * std::cos(angle));
            if (i == pairs - 1 && std::abs(q - 0.7071) > 1e-3) qi *= q / 0.7071;   // resonance on the corner
            c_[size_t(n_++)] = hp ? SvfCoeffs::highPass(fs, freq, qi) : SvfCoeffs::lowPass(fs, freq, qi);
        }
        // more than 8 pairs isn't offered (96 dB = order 16 = 8 pairs)
        return;
    }
    if (s == Shape::Tilt) {   // +g/2 above, -g/2 below the pivot: a gentle straight tilt
        c_[size_t(n_++)] = SvfCoeffs::make(Shape::HighShelf, fs, freq, 0.5, gainDb * 0.5);
        c_[size_t(n_++)] = SvfCoeffs::make(Shape::LowShelf, fs, freq, 0.5, -gainDb * 0.5);
        return;
    }
    c_[size_t(n_++)] = SvfCoeffs::make(s, fs, freq, q, gainDb);
}

std::complex<double> Cascade::response(double f, double fs) const {
    std::complex<double> h(1.0, 0.0);
    for (int i = 0; i < n_; ++i) h *= c_[size_t(i)].response(f, fs);
    return h;
}

} // namespace roomtone::fx
