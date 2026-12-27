// Master Session - tempo and key detection (offline, background threads only).
//
// Tempo: spectral-flux onset envelope (1024-point STFT, hop 512, log magnitude, half-wave rectified), local mean
//        removed, autocorrelation over 60..200 BPM with a broad prior centred on 115 BPM, parabolic peak
//        refinement, then a half/double check that prefers the musically common 70..175 BPM range.
// Key:   chroma (pitch-class energy, 55 Hz .. 4.2 kHz, 8192-point frames, log-weighted magnitudes) correlated
//        with the Krumhansl-Kessler major and minor key profiles in all 12 transpositions.
#pragma once

#include "ms_core.h"
#include "ms_fft.h"
#include <vector>
#include <string>

namespace ms {

struct TempoKey
{
    double bpm = 0, bpmConf = 0;   // bpm 0 = not found
    int key = 0;                   // 0 none, 1..12 major C..B, 13..24 minor C..B
    double keyConf = 0;
};

inline const char* keyName(int k)
{
    static const char* n[25] = {"--",
        "C major", "C# major", "D major", "Eb major", "E major", "F major", "F# major", "G major", "Ab major", "A major", "Bb major", "B major",
        "C minor", "C# minor", "D minor", "Eb minor", "E minor", "F minor", "F# minor", "G minor", "G# minor", "A minor", "Bb minor", "B minor"};
    return n[clampv(k, 0, 24)];
}
// Camelot wheel code (DJ notation), e.g. "8A"
inline std::string camelot(int k)
{
    if (k <= 0) return "";
    static const int maj[12] = {8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1};    // C, C#, D, ... B major -> nB
    static const int mnr[12] = {5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10};    // C, C#, ... B minor -> nA
    const int pc = (k - 1) % 12;
    return std::to_string(k <= 12 ? maj[pc] : mnr[pc]) + (k <= 12 ? "B" : "A");
}

inline double detectTempo(const float* L, const float* R, size_t n, double fs, double& conf)
{
    conf = 0;
    const int N = 1024, hop = 512, H = N / 2 + 1;
    if (n < (size_t)(fs * 4)) return 0;
    RealFFT<float> fft; fft.init(N);
    std::vector<float> win((size_t)N), buf((size_t)N), spec((size_t)N + 2), prev((size_t)H, 0.0f), mag((size_t)H);
    for (int i = 0; i < N; ++i) win[(size_t)i] = (float)(0.5 - 0.5 * std::cos(kTwoPi * i / N));
    const int kLo = std::max(1, (int)(30.0 / (fs / N))), kHi = std::min(H - 1, (int)(12000.0 / (fs / N)));
    std::vector<double> env;
    for (size_t s = 0; s + (size_t)N <= n; s += (size_t)hop)
    {
        for (int i = 0; i < N; ++i) buf[(size_t)i] = 0.5f * (L[s + (size_t)i] + R[s + (size_t)i]) * win[(size_t)i];
        fft.forward(buf.data(), spec.data());
        double flux = 0;
        for (int k = kLo; k <= kHi; ++k)
        {
            const float re = spec[(size_t)(2 * k)], im = spec[(size_t)(2 * k + 1)];
            mag[(size_t)k] = std::log1p(1000.0f * std::sqrt(re * re + im * im));
            const float d = mag[(size_t)k] - prev[(size_t)k];
            if (d > 0) flux += d;
            prev[(size_t)k] = mag[(size_t)k];
        }
        env.push_back(flux);
    }
    const double fr = fs / hop;                         // envelope rate
    const int M = (int)env.size();
    if (M < (int)(fr * 3)) return 0;
    // remove the local mean (0.5 s window) and half-wave rectify
    std::vector<double> e((size_t)M, 0.0);
    const int w = std::max(1, (int)(fr * 0.25));
    for (int i = 0; i < M; ++i)
    {
        double s = 0; int c = 0;
        for (int j = std::max(0, i - w); j <= std::min(M - 1, i + w); ++j) { s += env[(size_t)j]; ++c; }
        e[(size_t)i] = std::max(0.0, env[(size_t)i] - s / c);
    }
    // autocorrelation for lags covering 60..200 BPM
    const int lagMin = (int)std::floor(fr * 60.0 / 200.0), lagMax = (int)std::ceil(fr * 60.0 / 60.0);
    std::vector<double> ac((size_t)lagMax + 2, 0.0);
    double e0 = 0; for (double v : e) e0 += v * v;
    if (e0 <= 0) return 0;
    for (int lag = lagMin; lag <= lagMax + 1 && lag < M; ++lag)
    {
        double s = 0;
        for (int i = lag; i < M; ++i) s += e[(size_t)i] * e[(size_t)(i - lag)];
        ac[(size_t)lag] = s / e0 * (double)M / (M - lag);
    }
    auto score = [&](int lag) {
        const double bpm = 60.0 * fr / lag;
        const double prior = std::exp(-0.5 * std::pow(std::log2(bpm / 115.0) / 0.9, 2.0));
        return ac[(size_t)lag] * (0.6 + 0.4 * prior);
    };
    int best = -1; double bs = -1;
    for (int lag = lagMin + 1; lag < lagMax; ++lag)
        if (ac[(size_t)lag] >= ac[(size_t)(lag - 1)] && ac[(size_t)lag] >= ac[(size_t)(lag + 1)] && score(lag) > bs) { bs = score(lag); best = lag; }
    if (best < 0) return 0;
    // parabolic refinement
    const double y0 = ac[(size_t)(best - 1)], y1 = ac[(size_t)best], y2 = ac[(size_t)(best + 1)];
    const double den = y0 - 2 * y1 + y2;
    const double off = std::fabs(den) > 1e-12 ? clampv(0.5 * (y0 - y2) / den, -0.5, 0.5) : 0.0;
    double bpm = 60.0 * fr / (best + off);
    if (bpm < 70) bpm *= 2; else if (bpm > 175) bpm *= 0.5;
    double mean = 0; for (int lag = lagMin; lag <= lagMax; ++lag) mean += ac[(size_t)lag];
    mean /= (lagMax - lagMin + 1);
    conf = clampv((y1 - mean) / std::max(1e-9, y1), 0.0, 1.0);
    return std::round(bpm * 10.0) / 10.0;
}

inline int detectKey(const float* L, const float* R, size_t n, double fs, double& conf)
{
    conf = 0;
    const int N = 8192, H = N / 2 + 1;
    if (n < (size_t)N * 2) return 0;
    RealFFT<float> fft; fft.init(N);
    std::vector<float> win((size_t)N), buf((size_t)N), spec((size_t)N + 2);
    for (int i = 0; i < N; ++i) win[(size_t)i] = (float)(0.5 - 0.5 * std::cos(kTwoPi * i / N));
    std::vector<int> pcOf((size_t)H, -1);
    std::vector<float> wOf((size_t)H, 0.0f);
    for (int k = 1; k < H; ++k)
    {
        const double f = k * fs / N;
        if (f < 55.0 || f > 4200.0) continue;
        const double midi = 69.0 + 12.0 * std::log2(f / 440.0);
        const double nearest = std::round(midi);
        if (std::fabs(midi - nearest) > 0.35) continue;           // ignore bins between semitones
        pcOf[(size_t)k] = ((int)nearest % 12 + 12) % 12;
        wOf[(size_t)k] = (float)(1.0 - std::fabs(midi - nearest) / 0.35);
    }
    double chroma[12] = {};
    const size_t hop = std::max((size_t)(N / 2), (n - (size_t)N) / 300 + 1);
    for (size_t s = 0; s + (size_t)N <= n; s += hop)
    {
        for (int i = 0; i < N; ++i) buf[(size_t)i] = 0.5f * (L[s + (size_t)i] + R[s + (size_t)i]) * win[(size_t)i];
        fft.forward(buf.data(), spec.data());
        double frame[12] = {}, tot = 0;
        for (int k = 1; k < H; ++k)
        {
            if (pcOf[(size_t)k] < 0) continue;
            const float re = spec[(size_t)(2 * k)], im = spec[(size_t)(2 * k + 1)];
            const double m = std::log1p(100.0 * std::sqrt(re * re + im * im)) * wOf[(size_t)k];
            frame[pcOf[(size_t)k]] += m; tot += m;
        }
        if (tot > 0) for (int p = 0; p < 12; ++p) chroma[p] += frame[p] / tot;
    }
    static const double maj[12] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
    static const double mnr[12] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};
    auto corr = [&](const double* prof, int root) {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += chroma[(i + root) % 12]; my += prof[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double x = chroma[(i + root) % 12] - mx, y = prof[i] - my;
            sxy += x * y; sxx += x * x; syy += y * y;
        }
        return sxx > 0 && syy > 0 ? sxy / std::sqrt(sxx * syy) : 0.0;
    };
    double best = -2, second = -2; int bk = 0;
    for (int r = 0; r < 12; ++r)
        for (int m = 0; m < 2; ++m)
        {
            const double c = corr(m ? mnr : maj, r);
            if (c > best) { second = best; best = c; bk = 1 + r + 12 * m; }
            else if (c > second) second = c;
        }
    conf = clampv((best - second) * 5.0, 0.0, 1.0);
    return best > 0.3 ? bk : 0;
}

inline TempoKey detectTempoKey(const float* L, const float* R, size_t n, double fs)
{
    TempoKey t;
    t.bpm = detectTempo(L, R, n, fs, t.bpmConf);
    t.key = detectKey(L, R, n, fs, t.keyConf);
    return t;
}

} // namespace ms
