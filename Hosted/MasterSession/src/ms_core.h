// Master Session - core DSP utilities
//
// Precision notes
//   * Every IIR filter in the signal path runs in double precision (transposed direct form II),
//     so low-frequency filters (20 Hz high-pass, 40 Hz crossovers) keep their exact response and
//     add no quantisation noise.
//   * Parametric sections are designed with the magnitude-matched method of M. Vicanek,
//     "Matched Second Order Digital Filters" (2016): poles by the matched-z transform and zeros
//     solved so the digital magnitude equals the analog prototype at DC, at Nyquist and at the
//     band's centre frequency. Unlike the bilinear transform this does not "cramp" bells and
//     shelves near 20 kHz at 44.1 kHz.
//   * Crossovers use bilinear Butterworth sections on purpose: Linkwitz-Riley LP + HP must sum
//     to an exact all-pass, an algebraic identity the bilinear transform preserves.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace ms {

constexpr double kPi  = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

template <typename T> inline T clampv(T x, T lo, T hi) { return x < lo ? lo : (x > hi ? hi : x); }

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double gainToDb(double g)  { return 20.0 * std::log10(std::max(g, 1e-30)); }
inline float  dbToGainF(float db) { return std::pow(10.0f, db / 20.0f); }

// ---------------------------------------------------------------------------
// Fast, accurate exp2 / log2 for per-sample gain computers.
// exp2: relative error < 2e-7; log2: absolute error < 1e-7 (both well below 0.00001 dB),
// at the cost of a handful of multiplies.
// ---------------------------------------------------------------------------
inline float fastExp2(float x)
{
    x = clampv(x, -126.0f, 126.0f);
    const float fi = std::floor(x + 0.5f);
    const float f  = x - fi;                        // f in [-0.5, 0.5)
    // Taylor series of 2^f, truncation error < 1.3e-7 relative on [-0.5, 0.5)
    const float p = 1.0f + f * (0.69314718f + f * (0.24022650f + f * (0.05550411f
                  + f * (0.00961813f + f * (0.00133336f + f * 0.00015403f)))));
    int32_t e = (int32_t)fi + 127;
    union { int32_t i; float f; } u; u.i = e << 23;
    return p * u.f;
}

inline float fastLog2(float x)
{
    if (!(x > 1e-30f)) return -100.0f;
    union { float f; int32_t i; } u; u.f = x;
    const int32_t e = ((u.i >> 23) & 255) - 127;
    int32_t e2 = e;
    u.i = (u.i & 0x007FFFFF) | 0x3F800000;           // mantissa in [1,2)
    float m = u.f;
    if (m > 1.41421356f) { m *= 0.5f; ++e2; }          // m in [0.707, 1.414): |t| <= 0.172
    // log2(m) via atanh series in t = (m-1)/(m+1), accurate to ~1e-7
    const float t = (m - 1.0f) / (m + 1.0f), t2 = t * t;
    const float s = t * (2.0f + t2 * (0.6666667f + t2 * (0.4f + t2 * (0.2857143f + t2 * 0.2222222f))));
    return (float)e2 + s * 1.44269504f;
}

inline float fastDbToGain(float db) { return fastExp2(db * 0.16609640474f); }   // 1/(20 log10 2)
inline float fastGainToDb(float g)  { return fastLog2(g) * 6.02059991328f; }    // 20 log10 2

// Accurate, cheap tanh (Pade 7/6, |error| < 1e-4, saturates exactly at +-1)
inline float tanhApprox(float x)
{
    if (x > 4.97f) return 1.0f;
    if (x < -4.97f) return -1.0f;
    const float x2 = x * x;
    const float num = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float den = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return clampv(num / den, -1.0f, 1.0f);
}

// One-pole parameter smoother (per-sample or per-block).
struct Smooth
{
    double y = 0.0, c = 0.0;
    void setTime(double ms, double rate) { c = ms <= 0.0 ? 0.0 : std::exp(-1.0 / (ms * 0.001 * rate)); }
    void snap(double v) { y = v; }
    double next(double target) { y = target + c * (y - target); return y; }
};

// ---------------------------------------------------------------------------
// Biquad, double precision, transposed direct form II.
// ---------------------------------------------------------------------------
struct BiquadCoef
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;   // a0 normalised to 1
    bool isIdentity() const { return b0 == 1 && b1 == 0 && b2 == 0 && a1 == 0 && a2 == 0; }
};

struct Biquad
{
    BiquadCoef k;
    double z1 = 0, z2 = 0;
    inline double process(double x)
    {
        const double y = k.b0 * x + z1;
        z1 = k.b1 * x - k.a1 * y + z2;
        z2 = k.b2 * x - k.a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

// Single-precision biquad for side chains and high-rate effect filters where double is unnecessary.
struct BiquadF
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(const BiquadCoef& k) { b0 = (float)k.b0; b1 = (float)k.b1; b2 = (float)k.b2; a1 = (float)k.a1; a2 = (float)k.a2; }
    inline float process(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

// |H(e^jw)| of a digital biquad
inline double biquadMag(const BiquadCoef& k, double w)
{
    const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
    const double nr = k.b0 + k.b1 * c1 + k.b2 * c2, ni = -(k.b1 * s1 + k.b2 * s2);
    const double dr = 1.0 + k.a1 * c1 + k.a2 * c2, di = -(k.a1 * s1 + k.a2 * s2);
    return std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
}

// ---------------------------------------------------------------------------
// Analog second-order prototype  H(s) = (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0)
// with s in rad/s (not normalised), so magnitudes can be evaluated at any real frequency.
// ---------------------------------------------------------------------------
struct Analog2
{
    double n2 = 0, n1 = 0, n0 = 1, d2 = 0, d1 = 0, d0 = 1;
    bool firstOrder() const { return n2 == 0 && d2 == 0; }
    double mag2(double w) const   // |H(jw)|^2
    {
        const double nr = n0 - n2 * w * w, ni = n1 * w;
        const double dr = d0 - d2 * w * w, di = d1 * w;
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }
};

// Prototypes. w0 in rad/s. A = 10^(dB/40) where relevant.
inline Analog2 protoBell(double w0, double dB, double Q)
{
    const double A = std::pow(10.0, dB / 40.0);
    Analog2 p; p.n2 = 1; p.n1 = A * w0 / Q; p.n0 = w0 * w0; p.d2 = 1; p.d1 = w0 / (A * Q); p.d0 = w0 * w0; return p;
}
inline Analog2 protoLowShelf(double w0, double dB, double Q)
{
    const double A = std::pow(10.0, dB / 40.0), sA = std::sqrt(A);
    Analog2 p; // A * (s^2 + sqrt(A)/Q w0 s + A w0^2) / (A s^2 + sqrt(A)/Q w0 s + w0^2)
    p.n2 = A; p.n1 = A * sA / Q * w0; p.n0 = A * A * w0 * w0;
    p.d2 = A; p.d1 = sA / Q * w0;     p.d0 = w0 * w0; return p;
}
inline Analog2 protoHighShelf(double w0, double dB, double Q)
{
    const double A = std::pow(10.0, dB / 40.0), sA = std::sqrt(A);
    Analog2 p; // A * (A s^2 + sqrt(A)/Q w0 s + w0^2) / (s^2 + sqrt(A)/Q w0 s + A w0^2)
    p.n2 = A * A; p.n1 = A * sA / Q * w0; p.n0 = A * w0 * w0;
    p.d2 = 1;     p.d1 = sA / Q * w0;     p.d0 = A * w0 * w0; return p;
}
inline Analog2 protoHP2(double w0, double Q) { Analog2 p; p.n2 = 1; p.n1 = 0; p.n0 = 0; p.d2 = 1; p.d1 = w0 / Q; p.d0 = w0 * w0; return p; }
inline Analog2 protoLP2(double w0, double Q) { Analog2 p; p.n2 = 0; p.n1 = 0; p.n0 = w0 * w0; p.d2 = 1; p.d1 = w0 / Q; p.d0 = w0 * w0; return p; }
inline Analog2 protoHP1(double w0) { Analog2 p; p.n2 = 0; p.n1 = 1; p.n0 = 0; p.d2 = 0; p.d1 = 1; p.d0 = w0; return p; }
inline Analog2 protoLP1(double w0) { Analog2 p; p.n2 = 0; p.n1 = 0; p.n0 = w0; p.d2 = 0; p.d1 = 1; p.d0 = w0; return p; }
// First-order tilt: H(0) = 1/g, H(inf) = g, |H(j w0)| = 1, g = 10^(dB/40) (dB = total treble-to-bass span / 2 each way)
inline Analog2 protoTilt(double w0, double dBHalf)
{
    const double g = std::pow(10.0, dBHalf / 20.0);
    Analog2 p; p.n2 = 0; p.n1 = g; p.n0 = w0; p.d2 = 0; p.d1 = 1; p.d0 = g * w0; return p;
}

// ---------------------------------------------------------------------------
// Magnitude-matched digital design (Vicanek 2016, generalised to any 2nd-order prototype).
// fs in Hz, wm = analog frequency (rad/s) at which magnitude is matched in addition to DC and Nyquist.
// ---------------------------------------------------------------------------
inline BiquadCoef matchedDesign(const Analog2& p, double fs, double wm)
{
    BiquadCoef k;
    const double T = 1.0 / fs;
    const double wNyq = kPi * fs;

    if (p.firstOrder())
    {
        // pole: s = -d0/d1  -> z = exp(sT); numerator matched at DC and Nyquist
        const double sp = -p.d0 / p.d1;
        const double zp = std::exp(sp * T);
        const double h0 = std::sqrt(p.mag2(0.0));
        const double hN = std::sqrt(p.mag2(wNyq));
        // H(z) = (b0 + b1 z^-1) / (1 - zp z^-1)
        const double s0 = h0 * (1.0 - zp);   // b0 + b1
        const double s1 = hN * (1.0 + zp);   // |b0 - b1|, sign chosen to keep the zero inside the unit circle
        k.b0 = 0.5 * (s0 + s1); k.b1 = 0.5 * (s0 - s1); k.b2 = 0;
        k.a1 = -zp; k.a2 = 0;
        return k;
    }

    // Normalise to monic denominator
    const double d1 = p.d1 / p.d2, d0 = p.d0 / p.d2;
    // poles: s^2 + d1 s + d0 = 0
    const double disc = d1 * d1 * 0.25 - d0;
    if (disc < 0)
    {
        const double re = -0.5 * d1, im = std::sqrt(-disc);
        const double r = std::exp(re * T);
        k.a1 = -2.0 * r * std::cos(im * T);
        k.a2 = r * r;
    }
    else
    {
        const double sq = std::sqrt(disc);
        const double p1 = std::exp((-0.5 * d1 + sq) * T), p2 = std::exp((-0.5 * d1 - sq) * T);
        k.a1 = -(p1 + p2);
        k.a2 = p1 * p2;
    }

    const double A0 = (1.0 + k.a1 + k.a2) * (1.0 + k.a1 + k.a2);
    const double A1 = (1.0 - k.a1 + k.a2) * (1.0 - k.a1 + k.a2);
    const double A2 = -4.0 * k.a2;

    const double wmd = clampv(wm * T, 1e-6, kPi - 1e-6);      // digital match frequency
    const double sn = std::sin(0.5 * wmd);
    const double phi1 = sn * sn, phi0 = 1.0 - phi1, phi2 = 4.0 * phi0 * phi1;

    const double H0 = p.mag2(0.0);
    const double HN = p.mag2(wNyq);
    const double Hm = p.mag2(wm);

    const double B0 = H0 * A0;
    const double B1 = HN * A1;
    double B2 = (Hm * (A0 * phi0 + A1 * phi1 + A2 * phi2) - B0 * phi0 - B1 * phi1) / phi2;

    const double sB0 = std::sqrt(std::max(B0, 0.0)), sB1 = std::sqrt(std::max(B1, 0.0));
    const double W = 0.5 * (sB0 + sB1);
    if (W * W + B2 < 0.0) B2 = -W * W;    // physically unreachable target: closest realisable
    k.b0 = 0.5 * (W + std::sqrt(W * W + B2));
    k.b1 = 0.5 * (sB0 - sB1);
    k.b2 = (k.b0 != 0.0) ? -B2 / (4.0 * k.b0) : 0.0;
    return k;
}

// ---------------------------------------------------------------------------
// Least-squares magnitude fit (used for every natural-phase EQ section).
// Poles: matched-z (exact images of the analog poles). Zeros: the numerator power spectrum
//   N(w) = r0 + 2 r1 cos w + 2 r2 cos 2w
// is fitted by weighted linear least squares to |Ha|^2 * D(w) on 40 log-spaced frequencies
// (relative error, i.e. error in dB), with heavy weights at DC, at the band's centre and at
// 20 kHz, then spectrally factorised into the minimum-phase numerator. This keeps bells and
// shelves within hundredths of a dB of the analog curve up to 20 kHz.
// ---------------------------------------------------------------------------
struct LsGrid
{
    static constexpr int K = 40;
    double fs = 0, w[K + 3], c1[K + 3], c2[K + 3], wt[K + 3];
    int n = 0;
    void init(double sampleRate)
    {
        fs = sampleRate; n = 0;
        const double f0 = 10.0, f1 = std::min(21000.0, 0.475 * fs);
        for (int i = 0; i < K; ++i)
        {
            const double hz = f0 * std::pow(f1 / f0, (double)i / (K - 1));
            w[n] = kTwoPi * hz; wt[n] = 1.0; ++n;
        }
        w[n] = 0.0; wt[n] = 30.0; ++n;                       // DC
        w[n] = kTwoPi * 20000.0; wt[n] = 4.0; ++n;           // top of the audio band
        for (int i = 0; i < n; ++i) { c1[i] = std::cos(w[i] / fs); c2[i] = std::cos(2.0 * w[i] / fs); }
    }
};

inline void solve3(double A[3][3], double b[3], double x[3])
{
    // Gaussian elimination with partial pivoting
    int idx[3] = {0, 1, 2};
    for (int c = 0; c < 3; ++c)
    {
        int piv = c; for (int r = c + 1; r < 3; ++r) if (std::fabs(A[r][c]) > std::fabs(A[piv][c])) piv = r;
        if (piv != c) { for (int k = 0; k < 3; ++k) std::swap(A[c][k], A[piv][k]); std::swap(b[c], b[piv]); }
        const double d = A[c][c]; if (std::fabs(d) < 1e-300) { x[0] = x[1] = x[2] = 0; return; }
        for (int r = c + 1; r < 3; ++r) { const double f = A[r][c] / d; for (int k = c; k < 3; ++k) A[r][k] -= f * A[c][k]; b[r] -= f * b[c]; }
    }
    (void)idx;
    for (int r = 2; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < 3; ++k) s -= A[r][k] * x[k]; x[r] = s / A[r][r]; }
}

// Minimum-phase b0,b1,b2 with |b(e^jw)|^2 = r0 + 2 r1 cos w + 2 r2 cos 2w (assumed >= 0).
inline void spectralFactor(double r0, double r1, double r2, double& b0, double& b1, double& b2)
{
    if (std::fabs(r2) < 1e-14 * std::max(1e-300, r0))
    {
        // first order: r0 = b0^2 + b1^2, r1 = b0 b1
        const double s = std::sqrt(std::max(0.0, r0 + 2 * r1)), d = std::sqrt(std::max(0.0, r0 - 2 * r1));
        b0 = 0.5 * (s + d); b1 = 0.5 * (s - d); b2 = 0; return;
    }
    // zeros of r2 z^4 + r1 z^3 + r0 z^2 + r1 z + r2; with y = z + 1/z: r2 y^2 + r1 y + (r0 - 2 r2) = 0
    const double disc = r1 * r1 - 4 * r2 * (r0 - 2 * r2);
    double zr[2], zi[2];
    if (disc >= 0)
    {
        const double sq = std::sqrt(disc);
        const double q = -0.5 * (r1 + (r1 >= 0 ? sq : -sq));
        double y[2] = { q / r2, (q != 0.0) ? (r0 - 2 * r2) / q : 0.0 };
        for (int i = 0; i < 2; ++i)
        {
            // z^2 - y z + 1 = 0
            const double d2 = y[i] * y[i] - 4.0;
            if (d2 >= 0) { const double s = std::sqrt(d2); double a = 0.5 * (y[i] + s), b = 0.5 * (y[i] - s);
                           zr[i] = std::fabs(a) <= 1.0 ? a : b; zi[i] = 0; }
            else          { zr[i] = 0.5 * y[i]; zi[i] = 0.5 * std::sqrt(-d2); }   // on the unit circle
        }
    }
    else
    {
        // complex y: y = u +- j v; z^2 - y z + 1 = 0 gives a conjugate pair inside the circle
        const double u = -r1 / (2 * r2), v = std::sqrt(-disc) / (2 * std::fabs(r2));
        // solve z^2 - (u + j v) z + 1 = 0
        const double ar = u * u - v * v - 4.0, ai = 2 * u * v;           // discriminant (u+jv)^2 - 4
        const double mod = std::sqrt(ar * ar + ai * ai);
        double sr = std::sqrt(std::max(0.0, 0.5 * (mod + ar))), si = std::sqrt(std::max(0.0, 0.5 * (mod - ar)));
        if (ai < 0) si = -si;
        double z1r = 0.5 * (u + sr), z1i = 0.5 * (v + si), z2r = 0.5 * (u - sr), z2i = 0.5 * (v - si);
        if (z1r * z1r + z1i * z1i > z2r * z2r + z2i * z2i) { z1r = z2r; z1i = z2i; }
        zr[0] = z1r; zi[0] = z1i; zr[1] = z1r; zi[1] = -z1i;
    }
    // numerator (1 - z1 q)(1 - z2 q) with q = z^-1; real coefficients when zeros are a conjugate pair or both real
    const double c1 = -(zr[0] + zr[1]);
    const double c2 = zr[0] * zr[1] - zi[0] * zi[1];
    // gain from r0 = g^2 (1 + c1^2 + c2^2)
    const double g = std::sqrt(std::max(0.0, r0) / (1.0 + c1 * c1 + c2 * c2));
    // choose the sign that makes the DC gain non-negative (zero-phase sign convention irrelevant for |H|)
    b0 = g; b1 = g * c1; b2 = g * c2;
    if (b0 + b1 + b2 < 0) { b0 = -b0; b1 = -b1; b2 = -b2; }
}

inline BiquadCoef lsMatchedDesign(const Analog2& p, const LsGrid& g, double wCentre)
{
    // Exact poles (matched-z) give the denominator.
    BiquadCoef k = matchedDesign(p, g.fs, wCentre);
    if (p.firstOrder()) return k;      // first-order sections are already exact at DC and Nyquist

    // Numerator power spectrum in Vicanek's basis: N(w) = B0 phi0 + B1 phi1 + B2 phi2,
    // phi1 = sin^2(w/2), phi0 = 1 - phi1, phi2 = 4 phi0 phi1. Denominator D(w) likewise with A0, A1, A2.
    const double A0 = (1.0 + k.a1 + k.a2) * (1.0 + k.a1 + k.a2);
    const double A1 = (1.0 - k.a1 + k.a2) * (1.0 - k.a1 + k.a2);
    const double A2 = -4.0 * k.a2;
    auto phis = [](double wd, double& f0, double& f1, double& f2) { const double sn = std::sin(0.5 * wd); f1 = sn * sn; f0 = 1.0 - f1; f2 = 4.0 * f0 * f1; };

    // Constraints: exact at DC (B0) and exact at the centre frequency; B1 is the one free parameter,
    // chosen by weighted least squares on the relative (dB) error over 10 Hz .. 21 kHz.
    const double B0 = p.mag2(0.0) * A0;
    double m0, m1, m2; phis(clampv(wCentre / g.fs, 1e-6, kPi - 1e-6), m0, m1, m2);
    const double Dm = A0 * m0 + A1 * m1 + A2 * m2;
    const double Tm = p.mag2(wCentre) * Dm;
    // B2 = (Tm - B0 m0 - B1 m1) / m2  ->  N_i = c_i + B1 d_i
    double num = 0, den = 0;
    for (int i = 0; i < g.n; ++i)
    {
        double f0, f1, f2; phis(g.w[i] / g.fs, f0, f1, f2);
        const double Di = A0 * f0 + A1 * f1 + A2 * f2;
        const double Ti = p.mag2(g.w[i]) * Di;
        const double ci = B0 * f0 + (Tm - B0 * m0) / m2 * f2;
        const double di = f1 - m1 / m2 * f2;
        const double sc = g.wt[i] / std::max(Ti, 1e-20 * Dm);
        num += sc * sc * di * (Ti - ci);
        den += sc * sc * di * di;
    }
    const double wN = 1e-9;   // tiny pull toward the Nyquist-exact value keeps the problem well posed
    const double B1nyq = p.mag2(kPi * g.fs) * A1;
    double B1 = (num + wN * B1nyq) / (den + wN);
    if (!std::isfinite(B1) || B1 < 0) B1 = std::max(0.0, B1nyq);
    const double B2 = (Tm - B0 * m0 - B1 * m1) / m2;

    double r0 = 0.5 * (B0 + B1 + B2), r1 = 0.25 * (B0 - B1), r2 = -0.25 * B2;
    // the fitted numerator power must be non-negative at every frequency
    double mn = 1e300;
    for (int i = 0; i <= 128; ++i) { const double wd = kPi * i / 128.0; mn = std::min(mn, r0 + 2 * r1 * std::cos(wd) + 2 * r2 * std::cos(2 * wd)); }
    if (mn < 0) r0 -= mn;
    if (!(r0 > 0) || !std::isfinite(r0 + r1 + r2)) return k;
    spectralFactor(r0, r1, r2, k.b0, k.b1, k.b2);
    return k;
}

// Bilinear 2nd-order Butterworth-family LP/HP/AP with frequency prewarp (for crossovers, K-weighting etc.)
inline BiquadCoef bilinearLP(double fs, double fc, double Q)
{
    const double K = std::tan(kPi * clampv(fc, 1.0, 0.49 * fs) / fs), K2 = K * K, n = 1.0 / (1.0 + K / Q + K2);
    BiquadCoef k; k.b0 = K2 * n; k.b1 = 2 * k.b0; k.b2 = k.b0; k.a1 = 2 * (K2 - 1) * n; k.a2 = (1 - K / Q + K2) * n; return k;
}
inline BiquadCoef bilinearHP(double fs, double fc, double Q)
{
    const double K = std::tan(kPi * clampv(fc, 1.0, 0.49 * fs) / fs), K2 = K * K, n = 1.0 / (1.0 + K / Q + K2);
    BiquadCoef k; k.b0 = n; k.b1 = -2 * n; k.b2 = n; k.a1 = 2 * (K2 - 1) * n; k.a2 = (1 - K / Q + K2) * n; return k;
}
// All-pass with the same poles as bilinearLP/HP(fs, fc, Q)
inline BiquadCoef bilinearAP(double fs, double fc, double Q)
{
    BiquadCoef d = bilinearLP(fs, fc, Q), k;
    k.b0 = d.a2; k.b1 = d.a1; k.b2 = 1.0; k.a1 = d.a1; k.a2 = d.a2; return k;
}

// Butterworth section Qs for order N (N even: N/2 sections; N odd: plus a first-order section)
inline double butterQ(int order, int section)
{
    // pole angle theta_k = pi (2k + 1) / (2N), Q = 1 / (2 cos theta_k)
    const double th = kPi * (2.0 * section + 1.0) / (2.0 * order);
    return 1.0 / (2.0 * std::cos(th));
}

// ---------------------------------------------------------------------------
// Linkwitz-Riley 4th-order crossover (one channel). lp + hp == allpass(x) exactly.
// ---------------------------------------------------------------------------
struct LR4
{
    Biquad lp1, lp2, hp1, hp2;
    void set(double fs, double fc)
    {
        const double Q = 0.70710678118654752;
        lp1.k = lp2.k = bilinearLP(fs, fc, Q);
        hp1.k = hp2.k = bilinearHP(fs, fc, Q);
    }
    inline void process(double x, double& lo, double& hi)
    {
        lo = lp2.process(lp1.process(x));
        hi = hp2.process(hp1.process(x));
    }
    void reset() { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
};

struct LRAllpass   // the all-pass an LR4 split sums to (one 2nd-order section)
{
    Biquad ap;
    void set(double fs, double fc) { ap.k = bilinearAP(fs, fc, 0.70710678118654752); }
    inline double process(double x) { return ap.process(x); }
    void reset() { ap.reset(); }
};

// Kaiser window helpers
inline double besselI0(double x)
{
    double sum = 1.0, term = 1.0, q = x * x * 0.25;
    for (int k = 1; k < 64; ++k) { term *= q / (double)(k * k); sum += term; if (term < 1e-17 * sum) break; }
    return sum;
}
inline double kaiser(double n, double N, double beta)   // n in [0, N-1]
{
    const double r = 2.0 * n / (N - 1.0) - 1.0;
    return besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / besselI0(beta);
}

// Dot product with 8 independent accumulators: lets the compiler use NEON/SSE without -ffast-math.
// n must be a multiple of 8 (callers pad their tap arrays with zeros).
inline float dot8(const float* a, const float* b, int n)
{
    float s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0, s5 = 0, s6 = 0, s7 = 0;
    for (int k = 0; k < n; k += 8)
    {
        s0 += a[k] * b[k];         s1 += a[k + 1] * b[k + 1]; s2 += a[k + 2] * b[k + 2]; s3 += a[k + 3] * b[k + 3];
        s4 += a[k + 4] * b[k + 4]; s5 += a[k + 5] * b[k + 5]; s6 += a[k + 6] * b[k + 6]; s7 += a[k + 7] * b[k + 7];
    }
    return ((s0 + s4) + (s1 + s5)) + ((s2 + s6) + (s3 + s7));
}

// Peak refinement for 4x true-peak detection. p[0..4] are the values at mu = 0, .25, .5, .75, 1 of one
// sample interval, prev is the value at mu = -0.25. Returns the peak magnitude in [0, 1), refined with a
// parabola through the largest 4x point and its neighbours. Plain 4x sampling can under-read a crest by
// up to ~0.17 dB near 20 kHz; the parabola removes that error to within ~0.005 dB.
inline float refinedPeak(const float p[5], float prev)
{
    int j = 0; float best = std::fabs(p[0]);
    for (int i = 1; i < 4; ++i) { const float a = std::fabs(p[i]); if (a > best) { best = a; j = i; } }
    const float sg = p[j] >= 0 ? 1.0f : -1.0f;
    const float ym = sg * (j == 0 ? prev : p[j - 1]), y0 = sg * p[j], yp = sg * p[j + 1];
    const float den = ym - 2.0f * y0 + yp;
    if (den >= -1e-12f) return best;                // not a crest (flat or a trough): keep the sample value
    const float d = clampv(0.5f * (ym - yp) / den, -0.5f, 0.5f);
    return std::max(best, y0 - 0.25f * (ym - yp) * d);
}

// A simple fixed-capacity delay line (allocated once).
struct DelayBuf
{
    float* buf = nullptr; int size = 0, w = 0, delay = 0;
    ~DelayBuf() { delete[] buf; }
    void allocate(int maxDelay) { delete[] buf; size = maxDelay + 1; buf = new float[(size_t)size]; clear(); }
    void clear() { if (buf) std::memset(buf, 0, sizeof(float) * (size_t)size); w = 0; }
    void setDelay(int d) { delay = clampv(d, 0, size - 1); }
    inline float process(float x)
    {
        buf[w] = x;
        int r = w - delay; if (r < 0) r += size;
        const float y = buf[r];
        if (++w >= size) w = 0;
        return y;
    }
};

} // namespace ms
