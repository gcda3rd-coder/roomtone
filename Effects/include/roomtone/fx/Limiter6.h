// Roomtone effects - 6-band limiter. SPDX-License-Identifier: GPL-3.0-or-later
//
// Each band is held under its own threshold, then a final brickwall holds the sum under the ceiling. Both stages
// look ahead (1.5 ms by default): the gain is the minimum needed over the look-ahead window, smoothed by a moving
// average of the same length, so it is already down when a peak arrives and no sample ever passes the ceiling.
// Release brings the gain back up smoothly. Latency (2 x look-ahead) is reported for the host to compensate.
#pragma once
#include "roomtone/fx/Crossover.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <vector>

namespace roomtone::fx {

// Look-ahead peak limiter, stereo-linked.
class LookaheadLimiter {
public:
    void prepare(double sampleRate, int lookahead);
    void reset();
    void setThreshold(double db) { thr_ = dbToGain(db); }
    void setRelease(double ms);
    // one stereo sample in, the delayed and limited sample out
    inline void process(double& l, double& r) {
        const double peak = std::max(std::abs(l), std::abs(r));
        const double target = peak > thr_ ? thr_ / peak : 1.0;
        const double m = holdMin(target);
        sum_ += m - box_[size_t(bi_)];
        box_[size_t(bi_)] = m;
        bi_ = (bi_ + 1) % n_;
        const double avg = sum_ / n_;
        g_ = avg < g_ ? avg : g_ + (avg - g_) * rel_;
        const double dl = dl_[size_t(di_)], dr = dr_[size_t(di_)];
        dl_[size_t(di_)] = l; dr_[size_t(di_)] = r;
        di_ = (di_ + 1) % n_;
        l = dl * g_; r = dr * g_;
        minGain_ = std::min(minGain_, g_);
    }
    double takeMinGainDb() { const double g = gainToDb(minGain_); minGain_ = 1.0; return g; }
    int latency() const { return n_; }
private:
    double holdMin(double x);   // minimum of the last n_ values (monotonic queue)
    int n_ = 72;
    double sr_ = 48000;
    double thr_ = 1, rel_ = 0.001, g_ = 1, sum_ = 0, minGain_ = 1;
    std::vector<double> box_, dl_, dr_;
    int bi_ = 0, di_ = 0;
    std::vector<std::pair<long long, double>> q_;   // (time, value), increasing values
    int qHead_ = 0;
    long long t_ = 0;
};

struct LimitBand { double threshold = 0, releaseMs = 80; bool solo = false, bypass = false; };

class Limiter6 {
public:
    static constexpr int kMaxBands = Crossover::kMaxBands;
    void prepare(double sampleRate, double lookaheadMs = 1.5);
    void reset();
    void setBands(int bands, const double* freqs) { xo_.setup(bands, freqs); }
    void setBand(int i, const LimitBand& b);
    void setCeiling(double db) { final_.setThreshold(db); ceilingDb_ = db; }
    void setInputGain(double db) { inGain_ = dbToGain(db); }
    void setRelease(double ms) { final_.setRelease(ms); }
    void process(float* L, float* R, int n);
    int latency() const { return band_[0].latency() + final_.latency(); }
    double bandReductionDb(int i) const { return bandGr_[size_t(i)].load(std::memory_order_relaxed); }
    double reductionDb() const { return gr_.load(std::memory_order_relaxed); }
    int bands() const { return xo_.bands(); }
    Crossover& crossover() { return xo_; }
private:
    double sr_ = 48000, ceilingDb_ = -1, inGain_ = 1;
    Crossover xo_;
    std::array<LimitBand, kMaxBands> set_ {};
    std::array<LookaheadLimiter, kMaxBands> band_ {};
    LookaheadLimiter final_;
    std::array<std::atomic<double>, kMaxBands> bandGr_ {};
    std::atomic<double> gr_ { 0 };
};

} // namespace roomtone::fx
