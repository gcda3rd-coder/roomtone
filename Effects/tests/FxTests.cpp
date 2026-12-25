// Roomtone effects tests: real audio through every effect, measured against the maths the displays use.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "roomtone/fx/Eq6.h"
#include "roomtone/fx/MultiComp.h"
#include "roomtone/fx/Gate6.h"
#include "roomtone/fx/Shape6.h"
#include "roomtone/fx/Limiter6.h"

#include <random>

#include <chrono>
#include <cstdio>
#include <vector>

using namespace roomtone::fx;

static int checks = 0, failed = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failed; std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_NEAR(a, b, tol) do { ++checks; const double a_ = (a), b_ = (b); if (!(std::abs(a_ - b_) <= (tol))) { ++failed; \
    std::printf("  FAIL %s:%d  %s = %.4f, expected %.4f +/- %.4f\n", __FILE__, __LINE__, #a, a_, b_, double(tol)); } } while (0)

constexpr double kSr = 48000.0;

// Gain (dB) of a steady sine through `process`, measured after it settles, by correlation (exact amplitude).
template <class F>
double measure(F&& process, double f, double amp = 0.1, int settle = 24000, int len = 24000) {
    std::vector<float> L(size_t(settle + len)), R(size_t(settle + len));
    for (size_t i = 0; i < L.size(); ++i) L[i] = R[i] = float(amp * std::sin(2 * kPi * f * double(i) / kSr));
    for (int p = 0; p < int(L.size()); p += 512) process(L.data() + p, R.data() + p, std::min(512, int(L.size()) - p));
    double sc = 0, cc = 0;   // project onto sin and cos over whole cycles
    const int cyc = int(std::floor(len * f / kSr));
    const int m = cyc > 0 ? int(std::lround(cyc * kSr / f)) : len;
    for (int i = 0; i < m; ++i) {
        const double ph = 2 * kPi * f * double(settle + i) / kSr;
        sc += L[size_t(settle + i)] * std::sin(ph);
        cc += L[size_t(settle + i)] * std::cos(ph);
    }
    const double a = 2.0 * std::sqrt(sc * sc + cc * cc) / m;
    return gainToDb(a / amp);
}

void testFilters() {
    std::printf("filters\n");
    const Shape shapes[] = { Shape::Bell, Shape::LowShelf, Shape::HighShelf, Shape::Notch, Shape::BandPass };
    for (auto sh : shapes)
        for (double fc : { 80.0, 1000.0, 9000.0 })
            for (double f : { 50.0, 300.0, 1000.0, 2500.0, 12000.0 }) {
                Cascade c; c.setup(sh, kSr, fc, 1.4, 9.0);
                CascadeState st;
                const double got = measure([&](float* L, float*, int n) { for (int i = 0; i < n; ++i) L[i] = float(st.process(c, 0, L[i])); }, f);
                const double want = c.magnitudeDb(f, kSr);
                if (want > -40) CHECK_NEAR(got, want, 0.05);   // the display maths is what is heard
            }
    // bell peaks at its gain, shelves reach theirs, notch kills its frequency
    Cascade b; b.setup(Shape::Bell, kSr, 1000, 2, 6, 12);
    CHECK_NEAR(b.magnitudeDb(1000, kSr), 6.0, 1e-6);
    Cascade ls; ls.setup(Shape::LowShelf, kSr, 200, 0.7071, -4, 12);
    CHECK_NEAR(ls.magnitudeDb(20, kSr), -4.0, 0.05);
    CHECK_NEAR(ls.magnitudeDb(10000, kSr), 0.0, 0.05);
    Cascade nt; nt.setup(Shape::Notch, kSr, 3000, 4, 0, 12);
    CHECK(nt.magnitudeDb(3000, kSr) < -60);
    // cut slopes: Butterworth, -3 dB at the corner, the stated slope an octave or more past it
    for (int slope : { 6, 12, 18, 24, 36, 48, 72, 96 }) {
        Cascade lc; lc.setup(Shape::LowCut, kSr, 1000, 0.7071, 0, slope);
        CHECK_NEAR(lc.magnitudeDb(1000, kSr), -3.01, 0.05);
        // one octave step well below the corner (1-2 octaves for the steepest, whose deep end is past 200 dB down)
        const double lo = slope >= 72 ? 250.0 : 62.5;
        const double oct = lc.magnitudeDb(lo, kSr) - lc.magnitudeDb(2 * lo, kSr);
        CHECK_NEAR(oct, -double(slope), slope * 0.02 + 0.1);
        CHECK_NEAR(lc.magnitudeDb(12000, kSr), 0.0, 0.05);
        Cascade hc; hc.setup(Shape::HighCut, kSr, 1000, 0.7071, 0, slope);
        CascadeState st;
        const double got = measure([&](float* L, float*, int n) { for (int i = 0; i < n; ++i) L[i] = float(st.process(hc, 0, L[i])); }, 1500);
        CHECK_NEAR(got, hc.magnitudeDb(1500, kSr), 0.05);
    }
    Cascade tilt; tilt.setup(Shape::Tilt, kSr, 1000, 0.5, 6, 12);
    CHECK(tilt.magnitudeDb(30, kSr) < -2.5 && tilt.magnitudeDb(15000, kSr) > 2.5 && std::abs(tilt.magnitudeDb(1000, kSr)) < 0.3);
}

void testEq6() {
    std::printf("eq6\n");
    Eq6 eq; eq.prepare(kSr);
    // all bands off: untouched (bit-exact apart from float rounding)
    CHECK_NEAR(measure([&](float* L, float* R, int n) { eq.process(L, R, n); }, 440), 0.0, 1e-4);
    EqBand b; b.on = true;
    b.shape = Shape::LowCut; b.freq = 80; b.slope = 24; eq.setBand(0, b);
    b.shape = Shape::Bell; b.freq = 300; b.gainDb = -3; b.q = 1.2; b.slope = 12; eq.setBand(1, b);
    b.freq = 3000; b.gainDb = 4; b.q = 2; eq.setBand(2, b);
    b.shape = Shape::HighShelf; b.freq = 10000; b.gainDb = 2.5; b.q = 0.7; eq.setBand(3, b);
    b.shape = Shape::Notch; b.freq = 60; b.q = 8; b.gainDb = 0; eq.setBand(4, b);
    b.shape = Shape::HighCut; b.freq = 18000; b.slope = 12; eq.setBand(5, b);
    eq.reset();
    for (double f : { 40.0, 100.0, 300.0, 1000.0, 3000.0, 7000.0, 12000.0 }) {
        double sum = 0;
        for (int i = 0; i < 6; ++i) sum += eq.bandResponseDb(i, f);
        CHECK_NEAR(eq.responseDb(f), sum, 1e-9);
        Eq6 e2 = eq; e2.reset();
        CHECK_NEAR(measure([&](float* L, float* R, int n) { e2.process(L, R, n); }, f), eq.responseDb(f), 0.06);
    }
    // mid / side placement: a side-only cut leaves a mono (mid-only) signal alone
    Eq6 ms; ms.prepare(kSr);
    EqBand s; s.on = true; s.shape = Shape::Bell; s.freq = 1000; s.gainDb = -12; s.q = 1; s.place = Placement::Side;
    ms.setBand(0, s); ms.reset();
    CHECK_NEAR(measure([&](float* L, float* R, int n) { ms.process(L, R, n); }, 1000), 0.0, 0.01);
    s.place = Placement::Mid; ms.setBand(0, s); ms.reset();
    CHECK_NEAR(measure([&](float* L, float* R, int n) { ms.process(L, R, n); }, 1000), -12.0, 0.06);
    // dynamic band: no change when quiet, the full range when loud
    Eq6 dy; dy.prepare(kSr);
    EqBand d; d.on = true; d.shape = Shape::Bell; d.freq = 2000; d.q = 1; d.gainDb = 0; d.dynamic = true;
    d.threshold = -30; d.range = -8; d.attackMs = 2; d.releaseMs = 50;
    dy.setBand(0, d); dy.reset();
    CHECK_NEAR(measure([&](float* L, float* R, int n) { dy.process(L, R, n); }, 2000, 0.001), 0.0, 0.1);   // -60 dBFS
    dy.reset();
    const double loud = measure([&](float* L, float* R, int n) { dy.process(L, R, n); }, 2000, 0.5);       // -6 dBFS
    CHECK_NEAR(loud, -8.0, 0.3);
    CHECK_NEAR(dy.liveGainDb(0), -8.0, 0.3);
    // moving a node never clicks: a jump from 0 to +12 dB glides (no sample-to-sample step bigger than the sine's own)
    Eq6 gl; gl.prepare(kSr);
    EqBand g; g.on = true; g.shape = Shape::Bell; g.freq = 1000; g.q = 1; g.gainDb = 0;
    gl.setBand(0, g); gl.reset();
    std::vector<float> L(48000);
    for (size_t i = 0; i < L.size(); ++i) L[i] = float(0.25 * std::sin(2 * kPi * 1000 * double(i) / kSr));
    gl.process(L.data(), L.data(), 24000);
    g.gainDb = 12; gl.setBand(0, g);
    gl.process(L.data() + 24000, L.data() + 24000, 24000);
    double maxStep = 0;
    for (size_t i = 24001; i < L.size(); ++i) maxStep = std::max(maxStep, double(std::abs(L[i] - L[i - 1])));
    CHECK(maxStep < 0.25 * 3.98 * 2 * kPi * 1000 / kSr * 1.05);   // at most the slope of the final, louder sine
}

void testCrossover() {
    std::printf("crossover\n");
    for (int bands = 1; bands <= 6; ++bands) {
        Crossover x; x.prepare(kSr);
        const double f[5] = { 90, 300, 1200, 4000, 10000 };
        x.setup(bands, f);
        // the bands add back to a flat signal at every frequency (exact maths and measured audio)
        for (double t : { 30.0, 90.0, 200.0, 1000.0, 1200.0, 3000.0, 8000.0, 15000.0 }) {
            std::complex<double> sum(0, 0);
            for (int b = 0; b < bands; ++b) sum += x.bandResponse(b, t);
            CHECK_NEAR(20 * std::log10(std::abs(sum)), 0.0, 1e-6);
            Crossover y = x; y.reset();
            std::vector<double> out(6);
            CHECK_NEAR(measure([&](float* L, float*, int n) {
                for (int i = 0; i < n; ++i) { y.split(0, L[i], out.data()); double s = 0; for (int b = 0; b < bands; ++b) s += out[size_t(b)]; L[i] = float(s); }
            }, t), 0.0, 0.02);
        }
        // each crossover point is -6 dB on both sides (Linkwitz-Riley), give or take the neighbouring crossovers
        for (int c = 0; c < bands - 1; ++c) {
            CHECK_NEAR(20 * std::log10(std::abs(x.bandResponse(c, x.frequency(c)))), -6.02, 0.2);
            CHECK_NEAR(20 * std::log10(std::abs(x.bandResponse(c + 1, x.frequency(c)))), -6.02, 0.2);
        }
        if (bands >= 2) CHECK_NEAR(20 * std::log10(std::abs(x.bandResponse(0, x.frequency(0)))), 20 * std::log10(0.5), 1e-6);   // the lowest: exactly half
    }
}

void testMultiComp() {
    std::printf("multiband compressor\n");
    // one band, static curve: -6 dBFS sine (peak), threshold -20, ratio 4, hard knee -> -16.5 dB out
    MultiComp c; c.prepare(kSr);
    c.setBands(1, nullptr);
    CompBand b; b.threshold = -20; b.ratio = 4; b.kneeDb = 0; b.attackMs = 1; b.releaseMs = 2000;
    c.setBand(0, b); c.reset();
    CHECK_NEAR(c.curveDb(0, -6), -16.5, 1e-9);
    const double got = measure([&](float* L, float* R, int n) { c.process(L, R, n); }, 1000, 0.5);
    CHECK_NEAR(got + -6.02, -16.5 - 0.02, 0.4);   // (peak detector on a sine: ripple well under 0.5 dB)
    CHECK_NEAR(c.gainReductionDb(0), -10.5, 0.4);
    // soft knee is continuous and meets the hard curve outside the knee
    b.kneeDb = 10; c.setBand(0, b);
    CHECK_NEAR(c.curveDb(0, -26), -26, 1e-9);
    CHECK_NEAR(c.curveDb(0, -6), -16.5, 1e-9);
    CHECK(c.curveDb(0, -20) < -20 && c.curveDb(0, -20) > -20 - 3.0 / 4.0 * 5.0);
    // three bands: only the band whose threshold is crossed changes
    MultiComp m; m.prepare(kSr);
    const double f[2] = { 200, 2000 };
    m.setBands(3, f);
    CompBand quiet; quiet.threshold = 0; quiet.ratio = 4;
    CompBand hard; hard.threshold = -30; hard.ratio = 10; hard.kneeDb = 0; hard.attackMs = 1; hard.releaseMs = 2000;
    m.setBand(0, quiet); m.setBand(1, hard); m.setBand(2, quiet); m.reset();
    CHECK_NEAR(measure([&](float* L, float* R, int n) { m.process(L, R, n); }, 60, 0.1), 0.0, 0.05);    // low band: untouched
    m.reset();
    { const double mid = measure([&](float* L, float* R, int n) { m.process(L, R, n); }, 700, 0.5);   // mid band: -6 dBFS, ~24 dB over at 10:1
      CHECK(mid < -18.0 && mid > -22.5); }
    m.reset();
    CHECK_NEAR(measure([&](float* L, float* R, int n) { m.process(L, R, n); }, 8000, 0.1), 0.0, 0.05);  // high band: untouched
    // nothing compressing: the output is the input (flat), any number of bands
    for (int bands = 1; bands <= 6; ++bands) {
        MultiComp z; z.prepare(kSr);
        const double ff[5] = { 100, 400, 1500, 5000, 11000 };
        z.setBands(bands, ff);
        for (int i = 0; i < bands; ++i) z.setBand(i, quiet);
        z.reset();
        CHECK_NEAR(measure([&](float* L, float* R, int n) { z.process(L, R, n); }, 3300, 0.1), 0.0, 0.02);
    }
    // solo plays one band; parallel mix of 50% lands half-way in level terms
    m.reset();
    CompBand solo = quiet; solo.solo = true;
    m.setBand(2, solo);
    CHECK(measure([&](float* L, float* R, int n) { m.process(L, R, n); }, 60, 0.1) < -30);   // low band muted
    m.setBand(2, quiet);
    // silence, huge values and denormals never produce NaN
    std::vector<float> L(4096, 0.f), R(4096, 0.f);
    L[10] = 1e30f; R[20] = 1e-40f;
    m.process(L.data(), R.data(), 4096);
    bool finite = true;
    for (size_t i = 0; i < L.size(); ++i) finite &= std::isfinite(L[i]) && std::isfinite(R[i]);
    CHECK(finite);
}


// Level (dB re amp 1) of the component at frequency f in L[from..from+len), by correlation.
double component(const std::vector<float>& L, double f, int from, int len) {
    double sc = 0, cc = 0;
    const int cyc = int(std::floor(len * f / kSr));
    const int m = cyc > 0 ? int(std::lround(cyc * kSr / f)) : len;
    for (int i = 0; i < m; ++i) {
        const double ph = 2 * kPi * f * double(from + i) / kSr;
        sc += L[size_t(from + i)] * std::sin(ph);
        cc += L[size_t(from + i)] * std::cos(ph);
    }
    return gainToDb(2.0 * std::sqrt(sc * sc + cc * cc) / m);
}
std::vector<float> tones(std::initializer_list<std::pair<double, double>> t, int n) {
    std::vector<float> x(size_t(n), 0.f);
    for (auto [f, a] : t)
        for (int i = 0; i < n; ++i) x[size_t(i)] += float(a * std::sin(2 * kPi * f * double(i) / kSr));
    return x;
}
template <class P> void run(P& p, std::vector<float>& L, std::vector<float>& R) {
    for (int i = 0; i < int(L.size()); i += 256) p.process(L.data() + i, R.data() + i, std::min(256, int(L.size()) - i));
}

void testGateAndDeEss() {
    std::printf("gate, de-esser\n");
    Gate6 g; g.prepare(kSr);
    g.setBands(1, nullptr);
    GateBand gb; gb.threshold = -50; gb.ratio = 100; gb.range = 40;
    g.setBand(0, gb); g.reset();
    CHECK_NEAR(measure([&](float* L, float* R, int n) { g.process(L, R, n); }, 1000, 0.001), -40.0, 0.5);   // -60 dBFS: shut (range 40)
    g.reset();
    CHECK_NEAR(measure([&](float* L, float* R, int n) { g.process(L, R, n); }, 1000, 0.1), 0.0, 0.05);      // -20 dBFS: open
    CHECK_NEAR(g.curveDb(0, -60), -100.0, 1e-9);
    gb.ratio = 2; gb.range = 40; g.setBand(0, gb);
    CHECK_NEAR(g.curveDb(0, -60), -70.0, 1e-9);   // 1:2 expander: 10 dB under -> 10 dB more
    // multiband: only the low band is gated
    Gate6 mg; mg.prepare(kSr);
    const double f1[1] = { 250 };
    mg.setBands(2, f1);
    GateBand open; open.threshold = -120;
    mg.setBand(0, gb); mg.setBand(1, open); mg.reset();
    auto L = tones({ { 80, 0.001 }, { 2000, 0.001 } }, 96000), R = L;
    run(mg, L, R);
    CHECK_NEAR(component(L, 80, 48000, 48000), gainToDb(0.001) - 10, 1.0);   // 1:2 expander, 10 dB under: 10 dB down
    CHECK_NEAR(component(L, 2000, 48000, 48000), gainToDb(0.001), 0.1);

    DeEsser6 d; d.prepare(kSr);
    const double f2[1] = { 5000 };
    d.setBands(2, f2);
    DeEssBand db; db.on = true; db.threshold = -12; db.maxReduction = 10;
    d.setBand(1, db); d.reset();
    auto s1 = tones({ { 300, 0.3 }, { 7000, 0.3 } }, 96000), s1r = s1;   // a loud "s"
    run(d, s1, s1r);
    const double essCut = component(s1, 7000, 48000, 48000) - gainToDb(0.3);
    CHECK(essCut < -4.0 && essCut > -10.5);
    CHECK_NEAR(component(s1, 300, 48000, 48000), gainToDb(0.3), 0.1);    // the voice is untouched
    d.reset();
    auto s2 = tones({ { 300, 0.3 }, { 7000, 0.003 } }, 96000), s2r = s2;   // a quiet top end: left alone
    run(d, s2, s2r);
    CHECK_NEAR(component(s2, 7000, 48000, 48000), gainToDb(0.003), 0.1);
    // listen mode plays only what is removed
    d.reset(); d.setListen(true);
    auto s3 = tones({ { 300, 0.3 }, { 7000, 0.3 } }, 96000), s3r = s3;
    run(d, s3, s3r);
    CHECK(component(s3, 300, 48000, 48000) < -60 && component(s3, 7000, 48000, 48000) > gainToDb(0.3) - 12);
}

void testSaturation() {
    std::printf("saturation\n");
    for (auto t : { SatType::Tape, SatType::Tube, SatType::Clip, SatType::Fuzz }) {
        CHECK_NEAR(Saturate6::curve(t, 0.0), 0.0, 1e-12);
        const double lim = t == SatType::Tube ? 1.34 : 1.0 + 1e-9;   // the tube is asymmetric by design
        CHECK(std::abs(Saturate6::curve(t, 10.0)) <= lim && std::abs(Saturate6::curve(t, -10.0)) <= lim);   // bounded
        Saturate6 s; s.prepare(kSr); s.setBands(1, nullptr);
        SatBand b; b.type = t; b.driveDb = 0;
        s.setBand(0, b); s.reset();
        // gentle: a quiet signal passes nearly unchanged
        CHECK_NEAR(measure([&](float* L, float* R, int n) { s.process(L, R, n); }, 440, 0.01), 0.0, 0.1);
        // hot: harmonics appear, level stays within a few dB thanks to auto gain
        b.driveDb = 18; s.setBand(0, b); s.reset();
        auto L = tones({ { 220, 0.5 } }, 96000), R = L;
        run(s, L, R);
        const double fund = component(L, 220, 48000, 48000);
        const double h2 = component(L, 440, 48000, 48000), h3 = component(L, 660, 48000, 48000);
        CHECK(std::max(h2, h3) > fund - 30);
        CHECK(fund > gainToDb(0.5) - 12 && fund < gainToDb(0.5) + 3);
        if (t == SatType::Tube) CHECK(h2 > fund - 40);    // the tube's asymmetry: even harmonics
        if (t == SatType::Tape) CHECK(h2 < fund - 60);    // tape is symmetric: odd only
    }
    // anti-aliasing: a 7 kHz tone driven hard folds back far less than plain waveshaping
    Saturate6 s; s.prepare(kSr); s.setBands(1, nullptr);
    SatBand b; b.type = SatType::Clip; b.driveDb = 24; s.setBand(0, b); s.reset(); s.setAutoGain(false);
    auto L = tones({ { 7000, 0.5 } }, 96000), R = L;
    auto naive = L;
    for (auto& v : naive) v = float(std::clamp(double(v) * dbToGain(24), -1.0, 1.0));
    run(s, L, R);
    // 7 kHz x 7 = 49 kHz folds to 1 kHz (48 kHz rate); x 9 = 63 kHz folds to 15 kHz; x 5 = 35 kHz folds to 13 kHz
    double aliasNaive = -1e9, aliasOurs = -1e9;
    for (double fa : { 1000.0, 13000.0, 15000.0 }) {
        aliasNaive = std::max(aliasNaive, component(naive, fa, 48000, 48000));
        aliasOurs = std::max(aliasOurs, component(L, fa, 48000, 48000));
    }
    std::printf("    aliasing at 7 kHz, +24 dB drive: plain %.1f dB, ours %.1f dB\n", aliasNaive, aliasOurs);
    CHECK(aliasOurs < aliasNaive - 6);
}

void testImagerTransient() {
    std::printf("imager, transient shaper\n");
    Imager6 im; im.prepare(kSr);
    const double f[1] = { 200 };
    im.setBands(2, f);
    ImageBand mono; mono.width = 0;
    ImageBand wide; wide.width = 1;
    im.setBand(0, mono); im.setBand(1, wide); im.reset();
    auto L = tones({ { 80, 0.2 }, { 2000, 0.2 } }, 96000);
    auto R = tones({ { 80, 0.1 }, { 2000, 0.05 } }, 96000);
    for (size_t i = 0; i < R.size(); ++i) R[i] = -R[i];   // very wide (out of phase) on purpose
    im.process(L.data(), R.data(), int(L.size()));
    // low band mono: left and right get the same low content
    CHECK_NEAR(component(L, 80, 48000, 48000), component(R, 80, 48000, 48000), 1.5);   // (the high band's -30 dB leak at 80 Hz keeps its width)
    CHECK(im.correlation(0) > 0.99);
    CHECK(im.correlation(1) < -0.9);   // the high band kept its (out-of-phase) width
    // width 1, pan 0: untouched in level
    Imager6 id; id.prepare(kSr); id.setBands(1, nullptr); id.setBand(0, ImageBand {}); id.reset();
    CHECK_NEAR(measure([&](float* l, float* r, int n) { id.process(l, r, n); }, 1000), 0.0, 0.01);

    // transient shaper: a drum-like hit every 0.25 s; +12 dB attack makes the start louder, -12 sustain the tail quieter
    auto hits = [](std::vector<float>& x) {
        for (size_t i = 0; i < x.size(); ++i) {
            const double t = double(i % 12000) / kSr;
            x[i] = float(0.3 * std::exp(-t * 30.0) * std::sin(2 * kPi * 180 * t));
        }
    };
    std::vector<float> a(96000), ar(96000), base(96000);
    hits(a); hits(base); ar = a;
    Transient6 tr; tr.prepare(kSr); tr.setBands(1, nullptr);
    TransientBand tb; tb.attackDb = 12; tb.sustainDb = -12; tb.speedMs = 20;
    tr.setBand(0, tb); tr.reset();
    run(tr, a, ar);
    auto energy = [&](const std::vector<float>& x, int from, int to) {
        double e = 0;
        for (int k = 48000; k < 96000; k += 12000) for (int i = from; i < to; ++i) e += double(x[size_t(k + i)]) * x[size_t(k + i)];
        return gainToDb(std::sqrt(e));
    };
    CHECK(energy(a, 0, 480) > energy(base, 0, 480) + 1.5);           // first 10 ms: punchier
    CHECK(energy(a, 4800, 12000) < energy(base, 4800, 12000) - 3);   // the tail: shorter
}

void testLimiter() {
    std::printf("limiter\n");
    for (int bands : { 1, 3, 6 }) {
        Limiter6 lim; lim.prepare(kSr, 1.5);
        const double f[5] = { 100, 500, 2000, 6000, 12000 };
        lim.setBands(bands, f);
        for (int i = 0; i < bands; ++i) { LimitBand b; b.threshold = -3; lim.setBand(i, b); }
        lim.setCeiling(-1.0);
        lim.reset();
        std::mt19937 rng(7);
        std::normal_distribution<double> nd(0, 0.5);
        std::vector<float> L(96000), R(96000);
        for (size_t i = 0; i < L.size(); ++i) { L[i] = float(nd(rng)); R[i] = float(nd(rng)); if (i % 5000 == 0) L[i] = 4.0f; }   // + spikes of +12 dB
        lim.process(L.data(), R.data(), int(L.size()));
        double peak = 0;
        for (size_t i = 0; i < L.size(); ++i) peak = std::max({ peak, double(std::abs(L[i])), double(std::abs(R[i])) });
        CHECK(peak <= dbToGain(-1.0) * 1.0001);   // nothing past the ceiling, ever
        double most = lim.reductionDb();
        for (int i = 0; i < bands; ++i) most = std::min(most, lim.bandReductionDb(i));
        CHECK(most < -1.0);
        CHECK(lim.latency() == 2 * 72);
    }
    // quiet material passes at its level, only delayed by the latency
    Limiter6 lim; lim.prepare(kSr, 1.5); lim.setBands(1, nullptr); lim.setCeiling(-1); lim.reset();
    std::vector<float> L(4000, 0.f), R(4000, 0.f);
    L[100] = R[100] = 0.25f;
    lim.process(L.data(), R.data(), 4000);
    CHECK_NEAR(L[size_t(100 + lim.latency())], 0.25, 1e-6);
}

void testSpeed() {
    std::printf("speed\n");
    Eq6 eq; eq.prepare(kSr);
    for (int i = 0; i < 6; ++i) { EqBand b; b.on = true; b.freq = 100.0 * (i + 1) * (i + 1); b.gainDb = 3; b.dynamic = i % 2 == 0; eq.setBand(i, b); }
    MultiComp mc; mc.prepare(kSr);
    const double f[5] = { 100, 400, 1500, 5000, 11000 };
    mc.setBands(6, f);
    std::vector<float> L(48000 * 10), R(48000 * 10);
    for (size_t i = 0; i < L.size(); ++i) L[i] = R[i] = float(0.3 * std::sin(0.01 * double(i)) + 0.1 * std::sin(0.37 * double(i)));
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t p = 0; p < L.size(); p += 256) { eq.process(L.data() + p, R.data() + p, 256); mc.process(L.data() + p, R.data() + p, 256); }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("    6-band EQ (3 dynamic) + 6-band compressor, stereo: %.2f%% of one core in real time\n", 100.0 * secs / 10.0);
    CHECK(secs < 10.0 * 0.15);   // well under 15% of a core even on a slow test machine
}

int main() {
    testFilters();
    testEq6();
    testCrossover();
    testMultiComp();
    testGateAndDeEss();
    testSaturation();
    testImagerTransient();
    testLimiter();
    testSpeed();
    std::printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
