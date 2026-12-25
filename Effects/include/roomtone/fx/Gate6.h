// Roomtone effects - 6-band gate / expander and 6-band de-esser. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "roomtone/fx/Crossover.h"

#include <algorithm>
#include <array>
#include <atomic>

namespace roomtone::fx {

// Gate / downward expander per band: below the threshold the band is turned down by (ratio - 1) dB per dB under,
// at most `range` dB (a ratio of 100 is a hard gate). Hold keeps it open after the level drops; hysteresis stops
// chattering at the threshold. Reports each band's attenuation.
struct GateBand {
    double threshold = -50, ratio = 4, range = 40, attackMs = 1, holdMs = 30, releaseMs = 150, hysteresisDb = 4;
    bool solo = false, bypass = false;
};

class Gate6 {
public:
    static constexpr int kMaxBands = Crossover::kMaxBands;
    void prepare(double sampleRate);
    void reset();
    void setBands(int bands, const double* freqs) { xo_.setup(bands, freqs); }
    void setBand(int i, const GateBand& b) { band_[size_t(i)] = b; }
    void process(float* L, float* R, int n);
    double curveDb(int i, double inDb) const;   // static curve for the display
    double attenuationDb(int i) const { return att_[size_t(i)].load(std::memory_order_relaxed); }
    int bands() const { return xo_.bands(); }
    Crossover& crossover() { return xo_; }
private:
    double gainFor(int i, double inDb, bool open) const;
    double sr_ = 48000;
    Crossover xo_;
    std::array<GateBand, kMaxBands> band_ {};
    std::array<double, kMaxBands> env_ {}, gain_ {}, hold_ {};
    std::array<bool, kMaxBands> open_ {};
    std::array<std::atomic<double>, kMaxBands> att_ {};
};

// De-esser per band: a band is turned down when its level rises above the threshold *relative to the whole
// signal* (so it reacts to "s" sounds, not to singing louder), by at most `maxReduction` dB. Typically only the
// top one or two bands are switched on. Listen mode plays just what is being removed.
struct DeEssBand {
    bool on = false;
    double threshold = 6, maxReduction = 8, attackMs = 0.5, releaseMs = 60;   // threshold: dB above the full-band level
};

class DeEsser6 {
public:
    static constexpr int kMaxBands = Crossover::kMaxBands;
    void prepare(double sampleRate);
    void reset();
    void setBands(int bands, const double* freqs) { xo_.setup(bands, freqs); }
    void setBand(int i, const DeEssBand& b) { band_[size_t(i)] = b; }
    void setListen(bool on) { listen_ = on; }
    void process(float* L, float* R, int n);
    double reductionDb(int i) const { return red_[size_t(i)].load(std::memory_order_relaxed); }
    int bands() const { return xo_.bands(); }
    Crossover& crossover() { return xo_; }
private:
    double sr_ = 48000;
    Crossover xo_;
    std::array<DeEssBand, kMaxBands> band_ {};
    std::array<double, kMaxBands> env_ {}, gain_ {};
    double full_ = -120;
    bool listen_ = false;
    std::array<std::atomic<double>, kMaxBands> red_ {};
};

} // namespace roomtone::fx
