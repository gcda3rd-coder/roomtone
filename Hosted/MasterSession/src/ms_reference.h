// Master Session - reference tracks and whole-track analysis.
//
//   decodeAudioFile : WAV / AIFF (dr_wav), MP3 (dr_mp3), FLAC (dr_flac) -> float stereo at the file's rate
//   resampleStereo  : windowed-sinc (Kaiser, 64 taps at unity ratio, 1024 interpolated phases) to the session rate
//   analyseAudio    : integrated loudness + LRA (BS.1770-4 / EBU Tech 3342), true peak (4x), long-term 1/3-octave
//                     and 1/24-octave spectra with the same calibration as the live analyser, side spectrum,
//                     L/R correlation in three regions, and RMS in four multiband regions
//   RefTrack        : a decoded, resampled reference (16-bit PCM + scale: half the memory of float) and its stats
//
// Everything here runs on background threads (loader / Auto Master), never on the audio thread.
#pragma once

#include "ms_core.h"
#include "ms_fft.h"
#include "ms_meters.h"

#include <string>
#include <vector>
#include <cstdio>
#include <cstdint>
#include <algorithm>

#ifndef MS_DR_LIBS_INCLUDED
#define MS_DR_LIBS_INCLUDED
#define DR_WAV_IMPLEMENTATION
#define DR_MP3_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#define DRWAV_API static
#define DRWAV_PRIVATE static
#define DRMP3_API static
#define DRMP3_PRIVATE static
#define DRFLAC_API static
#define DRFLAC_PRIVATE static
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include "third_party/dr_wav.h"
#include "third_party/dr_mp3.h"
#include "third_party/dr_flac.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
#endif

#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#endif

namespace ms {

// ---------------------------------------------------------------------------------------------------------
// file reading (UTF-8 paths everywhere; wide-char open on Windows)
inline bool readWholeFile(const std::string& path, std::vector<uint8_t>& out)
{
    FILE* f = nullptr;
#if defined(_WIN32)
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w((size_t)std::max(0, n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    f = _wfopen(w.c_str(), L"rb");
#else
    f = std::fopen(path.c_str(), "rb");
#endif
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long sz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 1500L * 1024 * 1024) { std::fclose(f); return false; }
    out.resize((size_t)sz);
    const size_t got = std::fread(out.data(), 1, (size_t)sz, f);
    std::fclose(f);
    return got == (size_t)sz;
}

inline std::string fileExt(const std::string& p)
{
    const size_t d = p.find_last_of('.');
    if (d == std::string::npos) return "";
    std::string e = p.substr(d + 1);
    for (auto& c : e) c = (char)std::tolower((unsigned char)c);
    return e;
}
inline std::string fileStem(const std::string& p)
{
    size_t s = p.find_last_of("/\\");
    std::string n = s == std::string::npos ? p : p.substr(s + 1);
    const size_t d = n.find_last_of('.');
    return d == std::string::npos ? n : n.substr(0, d);
}
inline bool isAudioFileName(const std::string& p)
{
    const std::string e = fileExt(p);
    return e == "wav" || e == "wave" || e == "aif" || e == "aiff" || e == "aifc" || e == "mp3" || e == "flac";
}

// Decodes to interleaved stereo float. maxSeconds caps memory (the rest of a longer file is ignored).
inline bool decodeAudioFile(const std::string& path, std::vector<float>& lr, double& fs, size_t& frames, std::string& err,
                            double maxSeconds)
{
    std::vector<uint8_t> bytes;
    if (!readWholeFile(path, bytes)) { err = "Can't open the file"; return false; }
    const std::string ext = fileExt(path);
    unsigned ch = 0, rate = 0;
    float* pcm = nullptr;
    drwav_uint64 n = 0;
    if (ext == "mp3")
    {
        drmp3_config cfg{};
        drmp3_uint64 nn = 0;
        pcm = drmp3_open_memory_and_read_pcm_frames_f32(bytes.data(), bytes.size(), &cfg, &nn, nullptr);
        ch = cfg.channels; rate = cfg.sampleRate; n = nn;
    }
    else if (ext == "flac")
    {
        unsigned int c = 0, r = 0; drflac_uint64 nn = 0;
        pcm = drflac_open_memory_and_read_pcm_frames_f32(bytes.data(), bytes.size(), &c, &r, &nn, nullptr);
        ch = c; rate = r; n = nn;
    }
    else
    {
        unsigned int c = 0, r = 0;
        pcm = drwav_open_memory_and_read_pcm_frames_f32(bytes.data(), bytes.size(), &c, &r, &n, nullptr);
        ch = c; rate = r;
    }
    if (!pcm || ch == 0 || rate < 8000 || n == 0)
    {
        if (pcm) { drwav_free(pcm, nullptr); }
        err = ext == "m4a" || ext == "aac" || ext == "ogg" ? "Use WAV, AIFF, MP3 or FLAC" : "Can't read this audio file";
        return false;
    }
    const size_t cap = (size_t)(maxSeconds * rate);
    frames = std::min((size_t)n, cap);
    lr.resize(frames * 2);
    for (size_t i = 0; i < frames; ++i)
    {
        const float l = pcm[i * ch], r = ch > 1 ? pcm[i * ch + 1] : l;
        lr[2 * i] = l; lr[2 * i + 1] = r;
    }
    drwav_free(pcm, nullptr);     // all three libraries allocate with the default malloc
    fs = rate;
    return true;
}

// ---------------------------------------------------------------------------------------------------------
// Windowed-sinc resampler (offline). Kernel: 32 zero crossings each side at the narrower of the two Nyquists,
// Kaiser beta 9 (~90 dB stop band), tabulated at 1024 phases with linear interpolation between them.
inline void resampleStereo(const std::vector<float>& in, size_t inFrames, double fsIn, double fsOut,
                           std::vector<float>& out, size_t& outFrames)
{
    if (std::fabs(fsIn - fsOut) < 0.5) { out = in; outFrames = inFrames; return; }
    const double ratio = fsOut / fsIn;
    const double cut = std::min(1.0, ratio) * 0.97;          // cutoff relative to the input Nyquist
    const int Z = 32;                                         // zero crossings per side (at the cutoff)
    const int P = 1024;                                       // table phases per zero crossing
    const double halfW = Z / cut;                             // kernel half-width in input samples
    std::vector<float> tab((size_t)(Z * P + 2));
    for (int i = 0; i <= Z * P + 1; ++i)
    {
        const double x = (double)i / P;                       // in zero crossings
        const double s = x < 1e-12 ? 1.0 : std::sin(kPi * x) / (kPi * x);
        const double u = x / Z;
        const double w = u >= 1.0 ? 0.0 : besselI0(9.0 * std::sqrt(1.0 - u * u)) / besselI0(9.0);
        tab[(size_t)i] = (float)(s * w);
    }
    outFrames = (size_t)std::floor((double)inFrames * ratio);
    out.assign(outFrames * 2, 0.0f);
    const int span = (int)std::ceil(halfW);
    for (size_t j = 0; j < outFrames; ++j)
    {
        const double t = (double)j / ratio;
        const long i0 = (long)std::floor(t);
        double aL = 0, aR = 0, norm = 0;
        for (long i = i0 - span + 1; i <= i0 + span; ++i)
        {
            const double d = std::fabs((double)i - t) * cut;  // in zero crossings
            if (d >= Z) continue;
            const double pos = d * P;
            const int k = (int)pos;
            const double fr = pos - k;
            const double h = tab[(size_t)k] + fr * (tab[(size_t)k + 1] - tab[(size_t)k]);
            norm += h;
            if (i < 0 || i >= (long)inFrames) continue;
            aL += h * in[(size_t)i * 2]; aR += h * in[(size_t)i * 2 + 1];
        }
        const double g = norm != 0.0 ? 1.0 / norm : 0.0;      // unity DC gain at every phase
        out[j * 2] = (float)(aL * g); out[j * 2 + 1] = (float)(aR * g);
    }
}

// ---------------------------------------------------------------------------------------------------------
struct AudioStats
{
    bool valid = false;
    double seconds = 0;
    double lufsI = -70, lra = 0, tpDb = -120, plr = 0;
    double bandDb[31] = {};       // long-term mid (L+R)/2 power per 1/3 octave, live-analyser calibration (untilted)
    double sideDb[31] = {};       // the same for the side signal
    float  hiDb[256] = {};        // 1/24-octave curve, 20 Hz .. 20 kHz, log-spaced (untilted)
    double corr[3] = {1, 1, 1};   // L/R correlation: below 150 Hz, 150 Hz - 5 kHz, above 5 kHz
    double regionRmsDb[4] = {-120, -120, -120, -120};   // RMS (dBFS, sine-referenced) below x1, x1-x2, x2-x3, above x3
};

inline double bandCentre(int b) { return 1000.0 * std::pow(2.0, (b - 17) / 3.0); }

// L, R: frames samples each. mbX: multiband crossovers (Hz) for regionRmsDb.
inline void analyseAudio(const float* L, const float* R, size_t frames, double fs, AudioStats& st,
                         const double mbX[3] = nullptr)
{
    st = AudioStats();
    if (frames < (size_t)(fs * 0.5)) return;
    st.seconds = frames / fs;

    // loudness, LRA, true peak
    {
        LoudnessFrontEnd lf; lf.prepare(fs);
        GatedStats gs; gs.init();
        TruePeakMeter tpm; tpm.prepare(64);
        float tpMax = 0;
        for (size_t i = 0; i < frames; ++i)
        {
            tpm.process(L[i], R[i]);
            if (lf.process(L[i], R[i]))
            {
                if (lf.haveBlock()) gs.addBlock(lf.blockPower());
                if (lf.haveShortTerm()) gs.addShortTerm(lf.shortTermPower());
                tpMax = std::max(tpMax, tpm.takeHopMax());
            }
        }
        tpMax = std::max(tpMax, tpm.takeHopMax());
        st.lufsI = gs.integrated();
        st.lra = gs.lra();
        st.tpDb = 20.0 * std::log10(std::max(1e-9f, tpMax));
        st.plr = st.lufsI > -69 ? st.tpDb - st.lufsI : 0.0;
    }

    // long-term spectra (Welch: Hann, 16384 points, at most ~600 frames spread over the track)
    const int N = SpectrumAnalyser::kN, H = N / 2 + 1;
    RealFFT<float> fft; fft.init(N);
    std::vector<float> win((size_t)N), bl((size_t)N), br((size_t)N), sl((size_t)N + 2), sr((size_t)N + 2);
    double s2 = 0;
    for (int i = 0; i < N; ++i) { const double w = 0.5 - 0.5 * std::cos(kTwoPi * i / N); win[(size_t)i] = (float)w; s2 += w * w; }
    const double norm = 4.0 / (s2 * (double)N);
    std::vector<double> pM((size_t)H, 0.0), pS((size_t)H, 0.0), pL((size_t)H, 0.0), pR((size_t)H, 0.0), cLR((size_t)H, 0.0);
    int nFrames = 0;
    if (frames >= (size_t)N)
    {
        const size_t avail = frames - (size_t)N;
        const size_t hop = std::max((size_t)(N / 2), avail / 600 + 1);
        for (size_t start = 0; start <= avail; start += hop)
        {
            for (int i = 0; i < N; ++i) { bl[(size_t)i] = L[start + (size_t)i] * win[(size_t)i]; br[(size_t)i] = R[start + (size_t)i] * win[(size_t)i]; }
            fft.forward(bl.data(), sl.data()); fft.forward(br.data(), sr.data());
            for (int k = 0; k < H; ++k)
            {
                const double a = sl[(size_t)(2 * k)], b = sl[(size_t)(2 * k + 1)], c = sr[(size_t)(2 * k)], d = sr[(size_t)(2 * k + 1)];
                const double mr = 0.5 * (a + c), mi = 0.5 * (b + d), xr = 0.5 * (a - c), xi = 0.5 * (b - d);
                pM[(size_t)k] += mr * mr + mi * mi; pS[(size_t)k] += xr * xr + xi * xi;
                pL[(size_t)k] += a * a + b * b; pR[(size_t)k] += c * c + d * d; cLR[(size_t)k] += a * c + b * d;
            }
            ++nFrames;
        }
    }
    if (nFrames == 0) return;
    const double binHz = fs / N, inv = norm / nFrames;
    auto sumRange = [&](const std::vector<double>& p, double f0, double f1) {
        const double k0 = f0 / binHz, k1 = f1 / binHz; double s = 0;
        for (int k = std::max(0, (int)std::floor(k0)); k <= (int)std::ceil(k1) && k < H; ++k)
        {
            const double ov = std::min(k1, k + 0.5) - std::max(k0, k - 0.5);
            if (ov > 0) s += ov * p[(size_t)k];
        }
        return s * inv;
    };
    for (int b = 0; b < 31; ++b)
    {
        const double fc = bandCentre(b), lo = fc * std::pow(2.0, -1.0 / 6.0), hi = fc * std::pow(2.0, 1.0 / 6.0);
        st.bandDb[b] = 10.0 * std::log10(std::max(1e-20, sumRange(pM, lo, hi)));
        st.sideDb[b] = 10.0 * std::log10(std::max(1e-20, sumRange(pS, lo, hi)));
    }
    for (int i = 0; i < 256; ++i)
    {
        const double f = 20.0 * std::pow(1000.0, i / 255.0);
        st.hiDb[i] = (float)(10.0 * std::log10(std::max(1e-20, sumRange(pM, f * std::pow(2.0, -1.0 / 48.0), f * std::pow(2.0, 1.0 / 48.0)))));
    }
    const double reg[4] = {20.0, 150.0, 5000.0, 20000.0};
    for (int r = 0; r < 3; ++r)
    {
        const double l = sumRange(pL, reg[r], reg[r + 1]), rr = sumRange(pR, reg[r], reg[r + 1]), c = sumRange(cLR, reg[r], reg[r + 1]);
        st.corr[r] = (l > 1e-20 && rr > 1e-20) ? clampv(c / std::sqrt(l * rr), -1.0, 1.0) : 1.0;
    }
    if (mbX)
    {
        const double e[5] = {20.0, mbX[0], mbX[1], mbX[2], 20000.0};
        for (int r = 0; r < 4; ++r)
        {
            // stereo power per region -> RMS of the average channel, referenced so a full-scale sine reads 0 dB
            const double p = 0.5 * (sumRange(pL, e[r], e[r + 1]) + sumRange(pR, e[r], e[r + 1]));
            st.regionRmsDb[r] = 10.0 * std::log10(std::max(1e-20, p));
        }
    }
    st.valid = true;
}

// ---------------------------------------------------------------------------------------------------------
struct RefTrack
{
    std::string name, path;
    double fs = 0;
    size_t frames = 0;
    float scale = 1.0f / 32767.0f;      // pcm -> float
    std::vector<int16_t> pcm;           // interleaved stereo
    AudioStats st;
};

#if !defined(MS_REF_MAX_SECONDS)
  #if defined(__linux__) && (defined(__arm__) || defined(__aarch64__))
    #define MS_REF_MAX_SECONDS 360.0       // MPC hardware: 6 minutes per reference
  #else
    #define MS_REF_MAX_SECONDS 600.0       // computers: 10 minutes
  #endif
#endif

inline bool loadRefTrack(const std::string& path, double fs, RefTrack& out, std::string& err)
{
    std::vector<float> src, dst;
    double fsIn = 0; size_t n = 0, m = 0;
    if (!decodeAudioFile(path, src, fsIn, n, err, MS_REF_MAX_SECONDS)) return false;
    resampleStereo(src, n, fsIn, fs, dst, m);
    std::vector<float>().swap(src);
    if (m < (size_t)(fs * 1.0)) { err = "File is too short"; return false; }
    float peak = 0;
    for (float v : dst) peak = std::max(peak, std::fabs(v));
    const float full = std::max(1.0f, peak);              // keep float files that go over 0 dBFS intact
    out.scale = full / 32767.0f;
    out.pcm.resize(m * 2);
    const float k = 32767.0f / full;
    for (size_t i = 0; i < m * 2; ++i) out.pcm[i] = (int16_t)std::lround(clampv(dst[i] * k, -32767.0f, 32767.0f));
    // analyse from the de-interleaved float copy
    std::vector<float> l(m), r(m);
    for (size_t i = 0; i < m; ++i) { l[i] = dst[2 * i]; r[i] = dst[2 * i + 1]; }
    std::vector<float>().swap(dst);
    analyseAudio(l.data(), r.data(), m, fs, out.st);
    out.fs = fs; out.frames = m; out.path = path; out.name = fileStem(path);
    return true;
}

} // namespace ms
