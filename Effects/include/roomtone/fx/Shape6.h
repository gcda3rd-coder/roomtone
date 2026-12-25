// Roomtone effects - 6-band saturation, stereo imager and transient shaper. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "roomtone/fx/Crossover.h"

#include <algorithm>
#include <array>
#include <atomic>

namespace roomtone::fx {

// ---------------------------------------------------------------- saturation
// Each band has its own drive and character. Curves are anti-aliased with first-order ADAA (the average of the
// curve over each sample step, from its antiderivative), which removes most of the harsh fold-back that plain
// waveshaping makes at high drive, without oversampling's latency. `autoGain` keeps the loudness roughly equal
// as drive goes up, so you hear tone, not volume.
enum class SatType { Tape, Tube, Clip, Fuzz };

struct SatBand {
    double driveDb = 0, mix = 1, outDb = 0;
    SatType type = SatType::Tape;
    bool solo = false, bypass = false;
};

class Saturate6 {
public:
    static constexpr int kMaxBands = Crossover::kMaxBands;
    void prepare(double sampleRate);
    void reset();
    void setBands(int bands, const double* freqs) { xo_.setup(bands, freqs); }
    void setBand(int i, const SatBand& b) { band_[size_t(i)] = b; }
    void setAutoGain(bool on) { autoGain_ = on; }
    void process(float* L, float* R, int n);
    static double curve(SatType t, double x);          // the transfer curve (for the display), unit drive
    int bands() const { return xo_.bands(); }
    Crossover& crossover() { return xo_; }
private:
    double shape(int i, int ch, double x);
    double sr_ = 48000;
    Crossover xo_;
    std::array<SatBand, kMaxBands> band_ {};
    std::array<std::array<double, 2>, kMaxBands> prevX_ {}, prevF_ {}, dc_ {}, dcIn_ {};
    bool autoGain_ = true;
};

// ---------------------------------------------------------------- stereo imager
// Per band width (0 = mono, 1 = as is, 2 = twice as wide) and pan, plus a correlation meter for each band
// (+1 mono, 0 wide, -1 out of phase). Keeping the low bands at 0 makes bass mono-safe.
struct ImageBand { double width = 1, pan = 0; bool solo = false, bypass = false; };

class Imager6 {
public:
    static constexpr int kMaxBands = Crossover::kMaxBands;
    void prepare(double sampleRate);
    void reset();
    void setBands(int bands, const double* freqs) { xo_.setup(bands, freqs); }
    void setBand(int i, const ImageBand& b) { band_[size_t(i)] = b; }
    void process(float* L, float* R, int n);   // stereo only
    double correlation(int i) const { return corr_[size_t(i)].load(std::memory_order_relaxed); }
    int bands() const { return xo_.bands(); }
    Crossover& crossover() { return xo_; }
private:
    double sr_ = 48000;
    Crossover xo_;
    std::array<ImageBand, kMaxBands> band_ {};
    std::array<double, kMaxBands> sLL_ {}, sRR_ {}, sLR_ {};
    std::array<std::atomic<double>, kMaxBands> corr_ {};
};

// ---------------------------------------------------------------- transient shaper
// Per band attack and sustain (dB, -24 to +24): a fast and a slow envelope follow the band; where the fast one is
// above the slow one a hit is starting (attack gets more or less), where it is below the sound is ringing out
// (sustain gets more or less). Level-independent: the same settings work on a quiet or a loud part.
struct TransientBand { double attackDb = 0, sustainDb = 0, speedMs = 20; bool solo = false, bypass = false; };

class Transient6 {
public:
    static constexpr int kMaxBands = Crossover::kMaxBands;
    void prepare(double sampleRate);
    void reset();
    void setBands(int bands, const double* freqs) { xo_.setup(bands, freqs); }
    void setBand(int i, const TransientBand& b) { band_[size_t(i)] = b; }
    void process(float* L, float* R, int n);
    double gainDb(int i) const { return meter_[size_t(i)].load(std::memory_order_relaxed); }
    int bands() const { return xo_.bands(); }
    Crossover& crossover() { return xo_; }
private:
    double sr_ = 48000;
    Crossover xo_;
    std::array<TransientBand, kMaxBands> band_ {};
    std::array<double, kMaxBands> fast_ {}, slow_ {}, g_ {};
    std::array<std::atomic<double>, kMaxBands> meter_ {};
};

} // namespace roomtone::fx
