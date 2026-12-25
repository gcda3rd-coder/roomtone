// Roomtone effects - 6-band limiter. SPDX-License-Identifier: GPL-3.0-or-later
#include "roomtone/fx/Limiter6.h"

namespace roomtone::fx {

void LookaheadLimiter::prepare(double sampleRate, int lookahead) {
    sr_ = sampleRate;
    n_ = std::max(1, lookahead);
    box_.assign(size_t(n_), 1.0);
    dl_.assign(size_t(n_), 0.0);
    dr_.assign(size_t(n_), 0.0);
    q_.assign(size_t(n_ + 2), { 0, 1.0 });
    setRelease(80.0);
    reset();
}

void LookaheadLimiter::setRelease(double ms) { rel_ = 1.0 - std::exp(-1.0 / (std::max(ms, 1.0) * 0.001 * sr_)); }

void LookaheadLimiter::reset() {
    std::fill(box_.begin(), box_.end(), 1.0);
    std::fill(dl_.begin(), dl_.end(), 0.0);
    std::fill(dr_.begin(), dr_.end(), 0.0);
    sum_ = double(n_); g_ = 1; bi_ = di_ = 0; minGain_ = 1;
    q_.clear(); qHead_ = 0; t_ = 0;
}

double LookaheadLimiter::holdMin(double x) {
    // monotonic queue: values increase from head to tail; drop expired and larger ones
    while (int(q_.size()) > qHead_ && q_.back().second >= x) q_.pop_back();
    q_.push_back({ t_, x });
    while (q_[size_t(qHead_)].first <= t_ - n_) ++qHead_;
    if (qHead_ > 4096) { q_.erase(q_.begin(), q_.begin() + qHead_); qHead_ = 0; }
    ++t_;
    return q_[size_t(qHead_)].second;
}

void Limiter6::prepare(double sampleRate, double lookaheadMs) {
    sr_ = sampleRate;
    xo_.prepare(sampleRate);
    const int la = std::max(1, int(std::lround(lookaheadMs * 0.001 * sampleRate)));
    for (int i = 0; i < kMaxBands; ++i) { band_[size_t(i)].prepare(sampleRate, la); setBand(i, set_[size_t(i)]); }
    final_.prepare(sampleRate, la);
    final_.setThreshold(ceilingDb_);
    reset();
}

void Limiter6::setBand(int i, const LimitBand& b) {
    set_[size_t(i)] = b;
    band_[size_t(i)].setThreshold(b.bypass ? 200.0 : b.threshold);   // bypassed: still delayed, so bands stay in time
    band_[size_t(i)].setRelease(b.releaseMs);
}

void Limiter6::reset() {
    xo_.reset();
    for (auto& b : band_) b.reset();
    final_.reset();
}

void Limiter6::process(float* L, float* R, int n) {
    const bool stereo = R != nullptr && R != L;
    const int nb = xo_.bands();
    bool anySolo = false;
    for (int i = 0; i < nb; ++i) anySolo |= set_[size_t(i)].solo;
    std::array<double, kMaxBands> bl {}, br {};
    for (int j = 0; j < n; ++j) {
        xo_.split(0, L[j] * inGain_, bl.data());
        if (stereo) xo_.split(1, R[j] * inGain_, br.data()); else br = bl;
        double ol = 0, orr = 0;
        for (int i = 0; i < nb; ++i) {
            double l = bl[size_t(i)], r = br[size_t(i)];
            band_[size_t(i)].process(l, r);
            if (anySolo && !set_[size_t(i)].solo) continue;
            ol += l; orr += r;
        }
        final_.process(ol, orr);
        L[j] = float(ol);
        if (stereo) R[j] = float(orr);
    }
    xo_.flushDenormals();
    for (int i = 0; i < nb; ++i) bandGr_[size_t(i)].store(band_[size_t(i)].takeMinGainDb(), std::memory_order_relaxed);
    gr_.store(final_.takeMinGainDb(), std::memory_order_relaxed);
}

} // namespace roomtone::fx
