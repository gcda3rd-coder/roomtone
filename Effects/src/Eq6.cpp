// Roomtone effects - 6-band EQ. SPDX-License-Identifier: GPL-3.0-or-later
#include "roomtone/fx/Eq6.h"

#include <algorithm>

namespace roomtone::fx {

void Eq6::prepare(double sampleRate) {
    sr_ = sampleRate;
    smooth_ = 1.0 - std::exp(-double(kBlock) / (0.020 * sr_));   // ~20 ms glide
    reset();
}

void Eq6::reset() {
    for (int i = 0; i < kBands; ++i) {
        state_[size_t(i)].reset();
        for (auto& d : detState_[size_t(i)]) d.reset();
        env_[size_t(i)] = -120;
        dyn_[size_t(i)] = 0;
        updateBand(i, true);
    }
    outGain_ = dbToGain(outDb_);
    toBlock_ = 0;
}

void Eq6::setBand(int i, const EqBand& b) {
    if (i < 0 || i >= kBands) return;
    const bool wasOff = !target_[size_t(i)].on;
    const bool shapeChanged = target_[size_t(i)].shape != b.shape || target_[size_t(i)].slope != b.slope ||
                              target_[size_t(i)].place != b.place;
    target_[size_t(i)] = b;
    target_[size_t(i)].freq = std::clamp(b.freq, 10.0, sr_ * 0.45);
    target_[size_t(i)].q = std::clamp(b.q, 0.025, 40.0);
    target_[size_t(i)].gainDb = std::clamp(b.gainDb, -36.0, 36.0);
    if (wasOff || shapeChanged) {   // a new shape starts from its own values, not a glide from another shape
        state_[size_t(i)].reset();
        updateBand(i, true);
    }
}

void Eq6::updateBand(int i, bool snap) {
    const auto& t = target_[size_t(i)];
    auto& c = cur_[size_t(i)];
    const double gainTarget = t.gainDb + (t.dynamic ? dyn_[size_t(i)] : 0.0);
    if (snap) { c.freq = t.freq; c.gain = gainTarget; c.q = t.q; }
    else {
        c.freq = std::exp(std::log(c.freq) + (std::log(t.freq) - std::log(c.freq)) * smooth_);
        c.gain += (gainTarget - c.gain) * smooth_;
        c.q = std::exp(std::log(c.q) + (std::log(t.q) - std::log(c.q)) * smooth_);
    }
    filt_[size_t(i)].setup(t.shape, sr_, c.freq, c.q, c.gain, t.slope);
    det_[size_t(i)] = SvfCoeffs::make(Shape::BandPass, sr_, c.freq, std::max(c.q, 0.5), 0);
    live_[size_t(i)] = c.gain;
}

void Eq6::process(float* L, float* R, int n) {
    const bool stereo = R != nullptr && R != L;
    for (int pos = 0; pos < n;) {
        if (toBlock_ <= 0) {
            for (int i = 0; i < kBands; ++i)
                if (target_[size_t(i)].on) updateBand(i, false);
            outGain_ += (dbToGain(outDb_) - outGain_) * smooth_;
            toBlock_ = kBlock;
        }
        const int len = std::min(n - pos, toBlock_);
        for (int j = pos; j < pos + len; ++j) {
            double l = L[j], r = stereo ? R[j] : L[j];
            for (int i = 0; i < kBands; ++i) {
                const auto& t = target_[size_t(i)];
                if (!t.on) continue;
                const auto& f = filt_[size_t(i)];
                auto& st = state_[size_t(i)];
                if (t.dynamic) {   // detector on what reaches this band
                    const double dl = detState_[size_t(i)][0].process(det_[size_t(i)], l);
                    const double dr = detState_[size_t(i)][1].process(det_[size_t(i)], r);
                    const double lvl = gainToDb(std::max(std::abs(dl), std::abs(dr)));
                    auto& e = env_[size_t(i)];
                    const double ms = lvl > e ? t.attackMs : t.releaseMs;
                    e += (lvl - e) * (1.0 - std::exp(-1.0 / (std::max(ms, 0.1) * 0.001 * sr_)));
                    // the change grows over the 12 dB above the threshold, up to the full range
                    dyn_[size_t(i)] = t.range * std::clamp((e - t.threshold) / 12.0, 0.0, 1.0);
                }
                switch (t.place) {
                    case Placement::Stereo:
                        l = st.process(f, 0, l);
                        r = stereo ? st.process(f, 1, r) : l;
                        break;
                    case Placement::Mid: case Placement::Side: {
                        double m = 0.5 * (l + r), s = 0.5 * (l - r);
                        if (t.place == Placement::Mid) m = st.process(f, 0, m); else s = st.process(f, 1, s);
                        l = m + s; r = m - s;
                        break;
                    }
                    case Placement::Left:  l = st.process(f, 0, l); break;
                    case Placement::Right: r = st.process(f, 1, r); break;
                }
            }
            L[j] = float(l * outGain_);
            if (stereo) R[j] = float(r * outGain_);
        }
        for (auto& st : state_) st.flushDenormals();
        pos += len;
        toBlock_ -= len;
    }
}

double Eq6::bandResponseDb(int i, double f) const {
    const auto& t = target_[size_t(i)];
    if (!t.on) return 0.0;
    Cascade c;
    c.setup(t.shape, sr_, t.freq, t.q, t.gainDb, t.slope);
    return c.magnitudeDb(f, sr_);
}

double Eq6::responseDb(double f) const {
    double db = outDb_;
    for (int i = 0; i < kBands; ++i)
        if (target_[size_t(i)].place == Placement::Stereo || target_[size_t(i)].place == Placement::Mid)
            db += bandResponseDb(i, f);   // the display shows the stereo / mid curve; side-only bands draw their own
    return db;
}

} // namespace roomtone::fx
