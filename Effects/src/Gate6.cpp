// Roomtone effects - 6-band gate / expander and 6-band de-esser. SPDX-License-Identifier: GPL-3.0-or-later
#include "roomtone/fx/Gate6.h"

namespace roomtone::fx {

namespace {
double coef(double ms, double sr) { return 1.0 - std::exp(-1.0 / (std::max(ms, 0.02) * 0.001 * sr)); }
} // namespace

void Gate6::prepare(double sampleRate) { sr_ = sampleRate; xo_.prepare(sampleRate); reset(); }

void Gate6::reset() {
    xo_.reset();
    for (int i = 0; i < kMaxBands; ++i) {
        env_[size_t(i)] = -120; gain_[size_t(i)] = 0; hold_[size_t(i)] = 0; open_[size_t(i)] = false;
        att_[size_t(i)].store(0);
    }
}

double Gate6::gainFor(int i, double x, bool open) const {
    const auto& b = band_[size_t(i)];
    const double t = open ? b.threshold - b.hysteresisDb : b.threshold;   // once open, it closes a little lower
    if (x >= t) return 0.0;
    return std::max(-b.range, (x - t) * (std::max(b.ratio, 1.0) - 1.0));
}

double Gate6::curveDb(int i, double inDb) const { return inDb + gainFor(i, inDb, false); }

void Gate6::process(float* L, float* R, int n) {
    const bool stereo = R != nullptr && R != L;
    const int nb = xo_.bands();
    bool anySolo = false;
    for (int i = 0; i < nb; ++i) anySolo |= band_[size_t(i)].solo;
    std::array<double, kMaxBands> bl {}, br {}, peak {};
    for (int j = 0; j < n; ++j) {
        xo_.split(0, L[j], bl.data());
        if (stereo) xo_.split(1, R[j], br.data()); else br = bl;
        double ol = 0, orr = 0;
        for (int i = 0; i < nb; ++i) {
            const auto& b = band_[size_t(i)];
            const double lvl = gainToDb(std::max(std::abs(bl[size_t(i)]), std::abs(br[size_t(i)])));
            auto& e = env_[size_t(i)];
            e = lvl > e ? lvl : e + (lvl - e) * coef(5.0, sr_);   // peak level, 5 ms fall
            double target = b.bypass ? 0.0 : gainFor(i, e, open_[size_t(i)]);
            if (target >= 0.0) { open_[size_t(i)] = true; hold_[size_t(i)] = b.holdMs * 0.001 * sr_; }
            else if (hold_[size_t(i)] > 0) { hold_[size_t(i)] -= 1; target = 0.0; }
            else open_[size_t(i)] = false;
            auto& g = gain_[size_t(i)];
            g += (target - g) * (target > g ? coef(b.attackMs, sr_) : coef(b.releaseMs, sr_));
            peak[size_t(i)] = std::min(peak[size_t(i)], g);
            if (anySolo && !b.solo) continue;
            const double lin = dbToGain(g);
            ol += bl[size_t(i)] * lin;
            orr += br[size_t(i)] * lin;
        }
        L[j] = float(ol);
        if (stereo) R[j] = float(orr);
    }
    xo_.flushDenormals();
    for (int i = 0; i < nb; ++i) att_[size_t(i)].store(peak[size_t(i)], std::memory_order_relaxed);
}

void DeEsser6::prepare(double sampleRate) { sr_ = sampleRate; xo_.prepare(sampleRate); reset(); }

void DeEsser6::reset() {
    xo_.reset();
    full_ = -120;
    for (int i = 0; i < kMaxBands; ++i) { env_[size_t(i)] = -120; gain_[size_t(i)] = 0; red_[size_t(i)].store(0); }
}

void DeEsser6::process(float* L, float* R, int n) {
    const bool stereo = R != nullptr && R != L;
    const int nb = xo_.bands();
    std::array<double, kMaxBands> bl {}, br {}, peak {};
    const double fullRel = coef(30.0, sr_);
    for (int j = 0; j < n; ++j) {
        const double inL = L[j], inR = stereo ? R[j] : L[j];
        xo_.split(0, inL, bl.data());
        if (stereo) xo_.split(1, inR, br.data()); else br = bl;
        const double fl = gainToDb(std::max(std::abs(inL), std::abs(inR)));
        full_ = fl > full_ ? full_ + (fl - full_) * coef(1.0, sr_) : full_ + (fl - full_) * fullRel;
        double ol = 0, orr = 0, rl = 0, rr = 0;
        for (int i = 0; i < nb; ++i) {
            const auto& b = band_[size_t(i)];
            double g = 0;
            if (b.on) {
                const double lvl = gainToDb(std::max(std::abs(bl[size_t(i)]), std::abs(br[size_t(i)])));
                auto& e = env_[size_t(i)];
                e += (lvl - e) * (lvl > e ? coef(b.attackMs, sr_) : coef(b.releaseMs, sr_));
                // how far the band sits above the whole signal, past the threshold: turned down 1:1, up to the max
                const double over = e - (full_ + b.threshold);
                const double target = -std::clamp(over, 0.0, b.maxReduction);
                auto& gg = gain_[size_t(i)];
                gg += (target - gg) * (target < gg ? coef(b.attackMs, sr_) : coef(b.releaseMs, sr_));
                g = gg;
                peak[size_t(i)] = std::min(peak[size_t(i)], g);
            }
            const double lin = dbToGain(g);
            ol += bl[size_t(i)] * lin; orr += br[size_t(i)] * lin;
            rl += bl[size_t(i)] * (1.0 - lin); rr += br[size_t(i)] * (1.0 - lin);
        }
        L[j] = float(listen_ ? rl : ol);
        if (stereo) R[j] = float(listen_ ? rr : orr);
    }
    xo_.flushDenormals();
    for (int i = 0; i < nb; ++i) red_[size_t(i)].store(peak[size_t(i)], std::memory_order_relaxed);
}

} // namespace roomtone::fx
