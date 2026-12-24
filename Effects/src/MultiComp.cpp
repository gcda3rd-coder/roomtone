// Roomtone effects - 6-band compressor. SPDX-License-Identifier: GPL-3.0-or-later
#include "roomtone/fx/MultiComp.h"

#include <algorithm>

namespace roomtone::fx {

void MultiComp::prepare(double sampleRate) {
    sr_ = sampleRate;
    xo_.prepare(sampleRate);
    if (xo_.bands() == 1) { const double f[5] = { 120, 500, 2000, 6000, 12000 }; xo_.setup(1, f); }
    reset();
}

void MultiComp::reset() {
    xo_.reset();
    for (int i = 0; i < kMaxBands; ++i) {
        env_[size_t(i)] = -120;
        gainDb_[size_t(i)] = 0;
        gr_[size_t(i)].store(0);
        lvl_[size_t(i)].store(-120);
    }
}

void MultiComp::setBands(int bands, const double* f) { xo_.setup(bands, f); }

double MultiComp::gainFor(int i, double x) const {
    const auto& b = band_[size_t(i)];
    const double T = b.threshold, W = std::max(b.kneeDb, 0.0), slope = 1.0 / std::max(b.ratio, 0.05) - 1.0;
    // soft knee (quadratic over W dB around the threshold), as in the standard gain-computer design
    if (2.0 * (x - T) < -W) return 0.0;
    if (W > 0 && 2.0 * std::abs(x - T) <= W) return slope * (x - T + W / 2) * (x - T + W / 2) / (2.0 * W);
    return slope * (x - T);
}

double MultiComp::curveDb(int i, double inDb) const { return inDb + gainFor(i, inDb) + band_[size_t(i)].makeupDb; }

void MultiComp::process(float* L, float* R, int n) {
    const bool stereo = R != nullptr && R != L;
    const int nb = xo_.bands();
    bool anySolo = false;
    for (int i = 0; i < nb; ++i) anySolo |= band_[size_t(i)].solo;
    std::array<double, kMaxBands> bl {}, br {}, att {}, rel {}, makeup {};
    for (int i = 0; i < nb; ++i) {
        att[size_t(i)] = 1.0 - std::exp(-1.0 / (std::max(band_[size_t(i)].attackMs, 0.05) * 0.001 * sr_));
        rel[size_t(i)] = 1.0 - std::exp(-1.0 / (std::max(band_[size_t(i)].releaseMs, 1.0) * 0.001 * sr_));
        makeup[size_t(i)] = band_[size_t(i)].makeupDb;
    }
    std::array<double, kMaxBands> peakLvl {}, peakGr {};
    peakLvl.fill(-120);
    const double outG = dbToGain(outDb_);
    for (int j = 0; j < n; ++j) {
        const double dl = L[j], dr = stereo ? R[j] : L[j];
        xo_.split(0, dl, bl.data());
        if (stereo) xo_.split(1, dr, br.data()); else br = bl;
        double ol = 0, orr = 0;
        for (int i = 0; i < nb; ++i) {
            const auto& b = band_[size_t(i)];
            const double lvl = gainToDb(std::max(std::abs(bl[size_t(i)]), std::abs(br[size_t(i)])));
            auto& e = env_[size_t(i)];
            e += (lvl - e) * (lvl > e ? att[size_t(i)] : rel[size_t(i)]);
            double g = 0;
            if (!b.bypass) g = gainFor(i, e) + makeup[size_t(i)];
            gainDb_[size_t(i)] = g;
            peakLvl[size_t(i)] = std::max(peakLvl[size_t(i)], e);
            peakGr[size_t(i)] = std::min(peakGr[size_t(i)], b.bypass ? 0.0 : gainFor(i, e));
            if (anySolo && !b.solo) continue;
            const double lin = dbToGain(g);
            ol += bl[size_t(i)] * lin;
            orr += br[size_t(i)] * lin;
        }
        // parallel mix: the dry signal is the crossover's own sum (same phase), so blending never combs
        double drl = 0, drr = 0;
        if (mix_ < 1.0) for (int i = 0; i < nb; ++i) { drl += bl[size_t(i)]; drr += br[size_t(i)]; }
        L[j] = float((ol * mix_ + drl * (1.0 - mix_)) * outG);
        if (stereo) R[j] = float((orr * mix_ + drr * (1.0 - mix_)) * outG);
    }
    xo_.flushDenormals();
    for (int i = 0; i < nb; ++i) {
        gr_[size_t(i)].store(peakGr[size_t(i)], std::memory_order_relaxed);
        lvl_[size_t(i)].store(peakLvl[size_t(i)], std::memory_order_relaxed);
    }
}

} // namespace roomtone::fx
