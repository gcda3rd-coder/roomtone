// Roomtone effects - 6-band EQ. SPDX-License-Identifier: GPL-3.0-or-later
//
// Six bands, each any shape (bell, shelves, cuts at 6-96 dB/oct, notch, band-pass, tilt), placed on the stereo
// signal, the mid, the side, or one side only, and optionally dynamic: the band's gain moves by up to `range` dB
// as the level in its own frequency range rises above `threshold` (a cut that only acts when a resonance rings,
// or a boost that only fills in when the part is quiet).
// Changes glide over about 20 ms (frequency on a log scale), so moving a node never clicks.
// Not thread-safe: set parameters from the audio thread, or hand them over through your own queue.
#pragma once
#include "roomtone/fx/Filters.h"

#include <array>

namespace roomtone::fx {

enum class Placement { Stereo, Mid, Side, Left, Right };

struct EqBand {
    bool on = false;
    Shape shape = Shape::Bell;
    double freq = 1000, gainDb = 0, q = 0.7071;
    int slope = 12;                  // cuts: 6, 12, 18, 24, 36, 48, 72, 96 dB/oct
    Placement place = Placement::Stereo;
    bool dynamic = false;
    double threshold = -24, range = -6, attackMs = 5, releaseMs = 80;   // dynamic mode
};

class Eq6 {
public:
    static constexpr int kBands = 6;
    static constexpr int kBlock = 32;   // control rate: coefficients follow the smoothed values every 32 samples

    void prepare(double sampleRate);
    void reset();
    void setBand(int i, const EqBand& b);
    const EqBand& band(int i) const { return target_[size_t(i)]; }
    void setOutputDb(double db) { outDb_ = db; }
    void process(float* L, float* R, int n);   // in place; R may equal L for mono

    // display: the static response (target values) of one band, or of all of them, in dB at frequency f
    double bandResponseDb(int i, double f) const;
    double responseDb(double f) const;
    // live: the gain a dynamic band is applying right now (its static gain plus the dynamic change), dB
    double liveGainDb(int i) const { return live_[size_t(i)]; }

private:
    struct Live { double freq = 1000, gain = 0, q = 0.7071; };
    void updateBand(int i, bool snap);
    double sr_ = 48000;
    std::array<EqBand, kBands> target_ {};
    std::array<Live, kBands> cur_ {};
    std::array<Cascade, kBands> filt_ {};
    std::array<CascadeState, kBands> state_ {};
    // dynamic detection: a band-pass at the band, then an envelope in dB
    std::array<SvfCoeffs, kBands> det_ {};
    std::array<std::array<SvfState, 2>, kBands> detState_ {};
    std::array<double, kBands> env_ {}, dyn_ {}, live_ {};
    double outDb_ = 0, outGain_ = 1;
    double smooth_ = 0;   // per-block smoothing factor
    int toBlock_ = 0;
};

} // namespace roomtone::fx
