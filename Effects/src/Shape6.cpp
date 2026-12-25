// Roomtone effects - 6-band saturation, stereo imager and transient shaper. SPDX-License-Identifier: GPL-3.0-or-later
#include "roomtone/fx/Shape6.h"

namespace roomtone::fx {

namespace {
double coef(double ms, double sr) { return 1.0 - std::exp(-1.0 / (std::max(ms, 0.02) * 0.001 * sr)); }
// numerically safe log(cosh(x)), the antiderivative of tanh
double logcosh(double x) { const double a = std::abs(x); return a + std::log1p(std::exp(-2.0 * a)) - std::log(2.0); }
constexpr double kTubeBias = 0.25;   // the tube curve's asymmetry (even harmonics)
const double kTubeNorm = 1.0 / (1.0 - std::tanh(kTubeBias) * std::tanh(kTubeBias));   // unity gain for small signals
constexpr double kFuzzLo = -0.55;    // fuzz: clips the negative side earlier (asymmetric, gritty, even + odd)
// f and its antiderivative F for each character (unit drive)
double f(SatType t, double x) {
    switch (t) {
        case SatType::Tape: return std::tanh(x);
        case SatType::Tube: return (std::tanh(x + kTubeBias) - std::tanh(kTubeBias)) * kTubeNorm;   // +0.8 / -1.33
        case SatType::Clip: return std::clamp(x, -1.0, 1.0);
        case SatType::Fuzz: return std::clamp(x, kFuzzLo, 1.0);
    }
    return x;
}
double F(SatType t, double x) {
    switch (t) {
        case SatType::Tape: return logcosh(x);
        case SatType::Tube: return (logcosh(x + kTubeBias) - logcosh(kTubeBias) - x * std::tanh(kTubeBias)) * kTubeNorm;
        case SatType::Clip: return std::abs(x) <= 1.0 ? 0.5 * x * x : std::abs(x) - 0.5;
        case SatType::Fuzz: return x > 1.0 ? x - 0.5 : x < kFuzzLo ? kFuzzLo * x - 0.5 * kFuzzLo * kFuzzLo : 0.5 * x * x;
    }
    return 0.5 * x * x;
}
} // namespace

// ---------------------------------------------------------------- saturation
void Saturate6::prepare(double sampleRate) { sr_ = sampleRate; xo_.prepare(sampleRate); reset(); }
void Saturate6::reset() { xo_.reset(); prevX_ = {}; prevF_ = {}; dc_ = {}; dcIn_ = {}; }
double Saturate6::curve(SatType t, double x) { return f(t, x); }

double Saturate6::shape(int i, int ch, double x) {
    const auto& b = band_[size_t(i)];
    const double drive = dbToGain(b.driveDb);
    const double u = x * drive;
    // first-order ADAA: (F(u) - F(u_prev)) / (u - u_prev), or f at the midpoint when the step is tiny
    double& up = prevX_[size_t(i)][size_t(ch)];
    double& Fp = prevF_[size_t(i)][size_t(ch)];
    const double Fu = F(b.type, u);
    const double d = u - up;
    double y = std::abs(d) > 1e-6 ? (Fu - Fp) / d : f(b.type, 0.5 * (u + up));
    up = u; Fp = Fu;
    // the tube's bias and the fuzz's asymmetry add DC: a gentle 5 Hz high-pass removes it
    if (b.type == SatType::Tube || b.type == SatType::Fuzz) {
        double& z = dc_[size_t(i)][size_t(ch)];
        double& xin = dcIn_[size_t(i)][size_t(ch)];
        const double r = 1.0 - 2.0 * kPi * 5.0 / sr_;
        const double out = y - xin + r * z;
        xin = y; z = out; y = out;
    }
    if (autoGain_) y /= std::max(1.0, std::sqrt(drive));   // about equal loudness as drive rises
    y *= dbToGain(b.outDb);
    return x + (y - x) * std::clamp(b.mix, 0.0, 1.0);
}

void Saturate6::process(float* L, float* R, int n) {
    const bool stereo = R != nullptr && R != L;
    const int nb = xo_.bands();
    bool anySolo = false;
    for (int i = 0; i < nb; ++i) anySolo |= band_[size_t(i)].solo;
    std::array<double, kMaxBands> bl {}, br {};
    for (int j = 0; j < n; ++j) {
        xo_.split(0, L[j], bl.data());
        if (stereo) xo_.split(1, R[j], br.data());
        double ol = 0, orr = 0;
        for (int i = 0; i < nb; ++i) {
            const auto& b = band_[size_t(i)];
            if (anySolo && !b.solo) continue;
            ol += b.bypass ? bl[size_t(i)] : shape(i, 0, bl[size_t(i)]);
            if (stereo) orr += b.bypass ? br[size_t(i)] : shape(i, 1, br[size_t(i)]);
        }
        L[j] = float(ol);
        if (stereo) R[j] = float(orr);
    }
    xo_.flushDenormals();
}

// ---------------------------------------------------------------- stereo imager
void Imager6::prepare(double sampleRate) { sr_ = sampleRate; xo_.prepare(sampleRate); reset(); }
void Imager6::reset() {
    xo_.reset();
    sLL_ = {}; sRR_ = {}; sLR_ = {};
    for (auto& c : corr_) c.store(1.0);
}

void Imager6::process(float* L, float* R, int n) {
    if (R == nullptr || R == L) return;   // nothing to widen in mono
    const int nb = xo_.bands();
    bool anySolo = false;
    for (int i = 0; i < nb; ++i) anySolo |= band_[size_t(i)].solo;
    std::array<double, kMaxBands> bl {}, br {};
    const double a = coef(300.0, sr_);   // correlation meter: 300 ms
    for (int j = 0; j < n; ++j) {
        xo_.split(0, L[j], bl.data());
        xo_.split(1, R[j], br.data());
        double ol = 0, orr = 0;
        for (int i = 0; i < nb; ++i) {
            const auto& b = band_[size_t(i)];
            double l = bl[size_t(i)], r = br[size_t(i)];
            if (!b.bypass) {
                const double m = 0.5 * (l + r), s = 0.5 * (l - r) * std::clamp(b.width, 0.0, 2.0);
                l = m + s; r = m - s;
                // constant-power pan
                const double p = (std::clamp(b.pan, -1.0, 1.0) + 1.0) * 0.25 * kPi;
                l *= std::cos(p) * std::sqrt(2.0); r *= std::sin(p) * std::sqrt(2.0);
            }
            sLL_[size_t(i)] += (l * l - sLL_[size_t(i)]) * a;
            sRR_[size_t(i)] += (r * r - sRR_[size_t(i)]) * a;
            sLR_[size_t(i)] += (l * r - sLR_[size_t(i)]) * a;
            if (anySolo && !b.solo) continue;
            ol += l; orr += r;
        }
        L[j] = float(ol); R[j] = float(orr);
    }
    xo_.flushDenormals();
    for (int i = 0; i < nb; ++i) {
        const double den = std::sqrt(sLL_[size_t(i)] * sRR_[size_t(i)]);
        corr_[size_t(i)].store(den > 1e-12 ? std::clamp(sLR_[size_t(i)] / den, -1.0, 1.0) : 1.0, std::memory_order_relaxed);
    }
}

// ---------------------------------------------------------------- transient shaper
void Transient6::prepare(double sampleRate) { sr_ = sampleRate; xo_.prepare(sampleRate); reset(); }
void Transient6::reset() {
    xo_.reset();
    fast_.fill(-120); slow_.fill(-120); g_.fill(0);
    for (auto& m : meter_) m.store(0);
}

void Transient6::process(float* L, float* R, int n) {
    const bool stereo = R != nullptr && R != L;
    const int nb = xo_.bands();
    bool anySolo = false;
    for (int i = 0; i < nb; ++i) anySolo |= band_[size_t(i)].solo;
    std::array<double, kMaxBands> bl {}, br {}, extreme {};
    const double smooth = coef(1.0, sr_);
    for (int j = 0; j < n; ++j) {
        xo_.split(0, L[j], bl.data());
        if (stereo) xo_.split(1, R[j], br.data()); else br = bl;
        double ol = 0, orr = 0;
        for (int i = 0; i < nb; ++i) {
            const auto& b = band_[size_t(i)];
            const double lvl = gainToDb(std::max(std::abs(bl[size_t(i)]), std::abs(br[size_t(i)])));
            auto& fe = fast_[size_t(i)];
            auto& se = slow_[size_t(i)];
            fe += (lvl - fe) * (lvl > fe ? coef(0.5, sr_) : coef(b.speedMs * 0.5, sr_));
            se += (lvl - se) * (lvl > se ? coef(b.speedMs, sr_) : coef(b.speedMs * 6.0, sr_));
            const double diff = fe - se;   // > 0: a hit starting; < 0: the tail
            double target = 0;
            if (!b.bypass && fe > -90) {
                // scaled so a 12 dB jump gets the full attack amount
                target = diff > 0 ? b.attackDb * std::min(diff / 12.0, 1.0) : b.sustainDb * std::min(-diff / 12.0, 1.0);
            }
            auto& g = g_[size_t(i)];
            g += (target - g) * smooth;
            if (std::abs(g) > std::abs(extreme[size_t(i)])) extreme[size_t(i)] = g;
            if (anySolo && !b.solo) continue;
            const double lin = dbToGain(g);
            ol += bl[size_t(i)] * lin; orr += br[size_t(i)] * lin;
        }
        L[j] = float(ol);
        if (stereo) R[j] = float(orr);
    }
    xo_.flushDenormals();
    for (int i = 0; i < nb; ++i) meter_[size_t(i)].store(extreme[size_t(i)], std::memory_order_relaxed);
}

} // namespace roomtone::fx
