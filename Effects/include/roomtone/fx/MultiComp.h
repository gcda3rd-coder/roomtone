// Roomtone effects - 6-band compressor. SPDX-License-Identifier: GPL-3.0-or-later
//
// The signal is split into 1-6 bands (see Crossover); each band has its own threshold, ratio, soft knee, attack,
// release and make-up, can be soloed or bypassed, and reports its gain reduction for the display. Ratios below 1
// expand upward (a ratio of 0.5 lifts a band by twice what it is over the threshold). Detection is stereo-linked
// peak, in dB, with program-style smoothing. The bands add back to the original exactly when nothing compresses.
#pragma once
#include "roomtone/fx/Crossover.h"

#include <array>
#include <algorithm>
#include <atomic>

namespace roomtone::fx {

struct CompBand {
    double threshold = -18, ratio = 3, kneeDb = 6, attackMs = 10, releaseMs = 120, makeupDb = 0;
    bool solo = false, bypass = false;
};

class MultiComp {
public:
    static constexpr int kMaxBands = Crossover::kMaxBands;
    void prepare(double sampleRate);
    void reset();
    void setBands(int bands, const double* crossoverFreqs);
    void setBand(int i, const CompBand& b) { band_[size_t(i)] = b; }
    const CompBand& band(int i) const { return band_[size_t(i)]; }
    void setMix(double wet) { mix_ = std::clamp(wet, 0.0, 1.0); }   // parallel compression: 0 dry - 1 wet
    void setOutputDb(double db) { outDb_ = db; }
    void process(float* L, float* R, int n);
    int bands() const { return xo_.bands(); }
    Crossover& crossover() { return xo_; }

    // the static curve: output level for an input level in band i (dB), for the display
    double curveDb(int i, double inDb) const;
    // live meters (safe to read from the UI thread)
    double gainReductionDb(int i) const { return gr_[size_t(i)].load(std::memory_order_relaxed); }
    double bandLevelDb(int i) const { return lvl_[size_t(i)].load(std::memory_order_relaxed); }

private:
    double gainFor(int i, double inDb) const;   // gain change in dB (negative = compression)
    double sr_ = 48000;
    Crossover xo_;
    std::array<CompBand, kMaxBands> band_ {};
    std::array<double, kMaxBands> env_ {}, gainDb_ {};
    std::array<std::atomic<double>, kMaxBands> gr_ {}, lvl_ {};
    double mix_ = 1, outDb_ = 0;
};

} // namespace roomtone::fx
