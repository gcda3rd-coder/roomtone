// Master Session - a mastering chain for the Akai MPC, by GC Master Session
//
// SIGNAL FLOW (stereo, 44.1 kHz)
//
//   in -> Input trim
//      -> [Linear-phase EQ, M/S, FIR 16384/4096 taps]           (only in Linear phase mode)
//      -> 2x oversampled block: [Natural-phase EQ, M/S] -> [Analog character]
//      -> Glue compressor (stereo bus)
//      -> Multiband dynamics (4 bands, LR4)
//      -> Stereo imager (3 bands, mono bass, phase-safe)
//      -> 4x oversampled block: [Saturation] -> [Harmonic exciter] -> [Soft/Hard clipper]
//      -> True-peak brick-wall limiter (4x ISP detection, 5 ms look-ahead, program-dependent release)
//      -> [Precise, True Peak on] 20.75 kHz linear-phase band limit + 1 ms true-peak safety stage (exact ceiling)
//      -> Output trim (attenuation only, so the limiter ceiling always holds)
//      -> meters (LUFS M/S/I, LRA, true peak, PLR, PSR, correlation, GR, 1/3-octave spectrum)
//      -> Compare (off / bypass / loudness-matched bypass) and Monitor (stereo / mono / side / delta)
//
// Precision features are documented at the top of every ms_*.h file.
//
// THREADS
//   Audio thread : all processing; never allocates, locks, or calls the host.
//   Worker thread: designs linear-phase FIRs, runs the 16384-point spectrum FFT, integrates the gated
//                  loudness statistics, and publishes meter values to their read-only parameters
//                  (about 10 times a second), which is what drives the MPC's on-screen meters.
//
// LATENCY (reported to the host, constant unless EQ Phase or Quality changes)
//   Natural / Precise: 69 (2x) + 76 (4x) + 285 (limiter) + 79 (band limit) + 109 (safety) = 618 (14.0 ms)
//   Linear  / Precise: + 8192 + 128 = 8938 samples (203 ms) - use Natural while playing pads live
//   Light: 55 + 62 + 285 + 188 = 590 (+ 2048 + 128 in Linear). The band-limit/safety delay is kept
//   even when it is not engaged, so switching True Peak or the limiter never moves the audio in time.

#include "mpc_plugin.h"

#include "ms_core.h"
#include "ms_fft.h"
#include "ms_eq.h"
#include "ms_oversample.h"
#include "ms_dynamics.h"
#include "ms_color.h"
#include "ms_imager.h"
#include "ms_limiter.h"
#include "ms_meters.h"
#include "ms_reference.h"
#include "ms_detect.h"

#include <atomic>
#include <mutex>
#if defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
  #include <xmmintrin.h>
#endif
#include <memory>
#include <deque>
#if !defined(_WIN32)
  #include <dlfcn.h>
  #include <dirent.h>
  #include <sys/stat.h>
#endif
#if defined(__linux__)
  #include <sys/resource.h>
  #include <sys/syscall.h>
  #include <unistd.h>
#endif
#include <thread>
#include <chrono>
#include <cstdio>

namespace {

// ---------------------------------------------------------------------------
// Parameters. Index order and id strings are permanent once released; append new ones at the END.
// The MPC Sample's Knob FX mapping in plugin.json refers to these indices.
// ---------------------------------------------------------------------------
enum ParamIndex
{
    // global
    kOutput = 0,   // dB, post-limiter trim (attenuation only; harmless when the MPC nudges parameter 0)
    kInput,        // dB, input trim
    kQuality,      // Light / Precise: oversampling factor, filter lengths
    kMonitor,      // Stereo / Mono / Side / Delta (listening only; meters always read the real output)
    kCompare,      // Off / Bypass / Matched (loudness-matched bypass)
    kTarget,       // loudness target for the "To Target" readout
    // EQ
    kEqOn, kEqPhase,
    kHpSlope, kHpFreq, kHpCh,
    kLpSlope, kLpFreq, kLpCh,
    kB1Freq, kB1Gain, kB1Q, kB1Ch,
    kB2Freq, kB2Gain, kB2Q, kB2Ch,
    kB3Freq, kB3Gain, kB3Q, kB3Ch,
    kB4Freq, kB4Gain, kB4Q, kB4Ch,
    kBassFreq, kBassGain, kTilt, kTiltPivot, kAirFreq, kAirGain, kTonalCh,
    // analog
    kAnOn, kAnModel, kAnDrive, kAnColor,
    // glue
    kGlueOn, kGlueThr, kGlueRatio, kGlueAtt, kGlueRel, kGlueMakeup, kGlueSc, kGlueMix,
    // multiband
    kMbOn, kMbX1, kMbX2, kMbX3,
    kMbLowThr, kMbLowRatio, kMbLowGain,
    kMbLmThr, kMbLmRatio, kMbLmGain,
    kMbHmThr, kMbHmRatio, kMbHmGain,
    kMbHighThr, kMbHighRatio, kMbHighGain,
    kMbAttack, kMbRelease,
    // imager
    kImgOn, kWidthLow, kWidthMid, kWidthHigh, kImgX1, kImgX2, kMonoBass, kPhaseSafe,
    // saturation / exciter / clipper
    kSatOn, kSatType, kSatDrive, kSatMix,
    kExcAmount, kExcFreq, kExcColor,
    kClipOn, kClipMode, kClipDrive, kClipCeil,
    // limiter
    kLimOn, kLimGain, kCeiling, kLimStyle, kLimRelease, kLimLink, kTruePeak,
    // analyser / meters control
    kAnaSpeed, kAnaTilt, kMeterReset,
    kNumControls,
    // read-only meter readouts (written by the plugin)
    kMLufsM = kNumControls, kMLufsS, kMLufsI, kMLra, kMTpMax, kMPlr, kMPsr, kMCorr, kMToTarget,
    kMGlueGr, kMLowGr, kMLmGr, kMHmGr, kMHighGr, kMClipGr, kMLimGr,
    kMOutL, kMOutR, kMOutLRms, kMOutRRms,
    kMSpec0,                         // 31 bands follow
    // ---- added in 1.1 (appended: ids and order above are unchanged) ----
    kTips = kMSpec0 + ms::SpectrumAnalyser::kBands,   // control descriptions on/off (on by default)
    kHelp,          // read-only: 1 + index of the control moved last (0 = none); the skins show its description
    kSplash,        // read-only: 1 for the first 2 s after loading (the loading page), then 0
    kPresetEq, kPresetTonal, kPresetColor, kPresetGlue, kPresetMb, kPresetImg, kPresetLim,   // per-tool presets
    // ---- added in 1.2: EQ bands 5 and 6 ----
    kB5Freq, kB5Gain, kB5Q, kB5Ch,
    kB6Freq, kB6Gain, kB6Q, kB6Ch,
    kMCurve0,       // 60 read-only points of the EQ curve (dB), log-spaced 20 Hz .. 20 kHz, for the MPC's EQ display
    // ---- added in 1.3: Auto Master, reference tracks, delivery targets, tempo / key ----
    kAutoGo = kMCurve0 + 60,   // press: listen, analyse, test-master, apply (resets itself)
    kAutoGenre,                // style the Auto Master aims for
    kAutoAmount,               // how far it moves things (loudness always meets the target)
    kAutoUndo,                 // press: back to the settings before the last Auto Master
    kAutoState,                // read-only status (formatValue gives the text)
    kRefListen,                // A/B: hear the reference instead of the master
    kRefSlot,                  // which reference (0 = none, 1..8)
    kRefMatch,                 // play the reference at the master's loudness
    kRefStart,                 // where in the reference playback starts (%)
    kRefStatus, kRefLufs, kRefPlr, kRefGain,   // read-only reference readouts
    kDelivery,                 // platform finishing target (Spotify, Apple Music, ...); 0 = use Target
    kDetect,                   // press: listen and detect tempo and key (changes nothing)
    kDetBpm, kDetKey,          // read-only results
    kUserSlot,                 // user preset slot 1..8 (MPC: files in "User Presets" next to the plugin)
    kUserSave, kUserLoad,      // press: save the current settings to the slot / load the slot
    kUserStatus,               // read-only
    kNumParams
};
constexpr int kFirstPreset = kPresetEq, kNumPresetParams = 7;

const char* kSpecNames[31] = {
    "Spec 20", "Spec 25", "Spec 31", "Spec 40", "Spec 50", "Spec 63", "Spec 80", "Spec 100", "Spec 125", "Spec 160",
    "Spec 200", "Spec 250", "Spec 315", "Spec 400", "Spec 500", "Spec 630", "Spec 800", "Spec 1k", "Spec 1.25k", "Spec 1.6k",
    "Spec 2k", "Spec 2.5k", "Spec 3.15k", "Spec 4k", "Spec 5k", "Spec 6.3k", "Spec 8k", "Spec 10k", "Spec 12.5k", "Spec 16k", "Spec 20k" };
const char* kSpecIds[31] = {
    "m_spec_20", "m_spec_25", "m_spec_31", "m_spec_40", "m_spec_50", "m_spec_63", "m_spec_80", "m_spec_100", "m_spec_125", "m_spec_160",
    "m_spec_200", "m_spec_250", "m_spec_315", "m_spec_400", "m_spec_500", "m_spec_630", "m_spec_800", "m_spec_1k", "m_spec_1k25", "m_spec_1k6",
    "m_spec_2k", "m_spec_2k5", "m_spec_3k15", "m_spec_4k", "m_spec_5k", "m_spec_6k3", "m_spec_8k", "m_spec_10k", "m_spec_12k5", "m_spec_16k", "m_spec_20k" };

const float kTargets[6] = {-14.0f, -16.0f, -11.0f, -9.0f, -23.0f, -24.0f};

// Platform finishing targets: integrated loudness (LUFS) and true-peak ceiling (dBTP) each platform recommends or
// normalises to. Index 0 = use the Target menu instead.
struct Delivery { const char* name; float lufs; float ceiling; };
const Delivery kDeliveries[] = {
    {"Use Target", 0, 0},
    {"Spotify", -14.0f, -1.0f},          // Spotify for Artists: -14 LUFS, below -1 dBTP (-2 if louder than -14)
    {"Apple Music", -16.0f, -1.0f},      // Sound Check plays at -16
    {"YouTube", -14.0f, -1.0f},
    {"Amazon Music", -14.0f, -1.0f},
    {"Tidal", -14.0f, -1.0f},
    {"Deezer", -15.0f, -1.0f},
    {"SoundCloud", -14.0f, -1.0f},
    {"TikTok / Reels", -14.0f, -1.0f},   // no published spec: -14 / -1 plays safely everywhere
    {"CD / Download", -9.0f, -0.3f},     // no normalisation: as loud as the music wants
    {"Club / DJ", -8.0f, -0.3f},
    {"Podcast", -16.0f, -1.0f},          // Apple Podcasts -16 LUFS
    {"Broadcast EBU", -23.0f, -1.0f},    // EBU R128
    {"US TV ATSC", -24.0f, -2.0f},       // ATSC A/85
};
constexpr int kNumDeliveries = (int)(sizeof(kDeliveries) / sizeof(kDeliveries[0]));

const char* kAutoGenres[] = {"Balanced", "Hip-Hop", "Trap", "Pop", "R&B", "EDM", "House", "Rock", "Acoustic", "Lo-Fi",
                             "Podcast", "Match Ref"};
constexpr int kNumAutoGenres = 12, kGenreMatchRef = 11;
constexpr int kRefSlots = 8;
constexpr double kCaptureSeconds = 15.0;

// What the Auto Master aims for in each style. Tonal targets are offsets (dB) from a balanced master at kCurveHz,
// seen with the analyser's 4.5 dB/oct tilt (where a balanced master reads flat). Dynamics, width and colour are
// starting points; the gain-reduction targets are met by test-mastering the audio it heard.
const double kCurveHz[11] = {30, 60, 120, 250, 500, 1000, 2000, 4000, 8000, 12000, 16000};
struct AutoRecipe
{
    double curve[11];
    int ratio, attack, release; float glueGr;
    bool mb; float mbGr[4]; float mbRatio[4];
    int monoBass; float widthMid, widthHigh;
    bool an; int anModel; float anDrive, anColor;
    bool sat; int satType; float satDrive, satMix;
    float exc, excFreq;
    bool clip; float clipDrive;
    int limStyle; float limRelease;
    float hpFreq; int hpSlope;
    float corr;          // share of the tonal difference the EQ corrects (at 100 % amount)
};
const AutoRecipe kRecipes[kNumAutoGenres] = {
    // Balanced
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1}, 1, 5, 4, 1.5f, false, {0, 0, 0, 0}, {2, 2, 2, 2}, 2, 100, 105,
     true, 1, 25, 30, false, 0, 0, 0, 0, 6000, false, 0, 0, 100, 25, 3, 0.7f},
    // Hip-Hop
    {{1, 2.5, 1.5, 0, -0.5, 0, 0, 0.5, 0.5, 0, -1}, 2, 5, 4, 2.0f, true, {1.5f, 0.8f, 0.5f, 0.5f}, {2, 2, 2, 2}, 4, 100, 110,
     true, 1, 30, 40, true, 0, 4, 25, 8, 6000, true, 2.0f, 1, 80, 20, 3, 0.7f},
    // Trap
    {{2.5, 3.5, 1.5, -0.5, -1, 0, 0, 0.5, 1, 1, 0}, 2, 5, 4, 1.5f, true, {2.0f, 0.8f, 0.5f, 0.5f}, {2.5f, 2, 2, 2}, 4, 100, 115,
     true, 0, 20, 20, true, 0, 3, 20, 10, 7000, true, 3.0f, 1, 60, 18, 3, 0.7f},
    // Pop
    {{-1, 1, 0.5, 0, -0.5, 0, 0.5, 1, 1.5, 1.5, 0.5}, 1, 4, 4, 2.0f, true, {1, 0.8f, 0.8f, 0.5f}, {2, 2, 2, 2}, 3, 105, 115,
     true, 0, 20, 30, false, 0, 0, 0, 12, 7000, true, 1.5f, 2, 100, 25, 3, 0.7f},
    // R&B
    {{0, 1.5, 1, 0.5, 0, 0, 0, 0, 0.5, 1, 0}, 1, 5, 4, 1.5f, true, {1, 0.5f, 0.5f, 0.5f}, {2, 2, 2, 2}, 3, 105, 110,
     true, 1, 35, 50, true, 0, 3, 20, 6, 6000, false, 0, 2, 120, 22, 3, 0.7f},
    // EDM
    {{1, 2.5, 1, -0.5, -1, -0.5, 0, 0.5, 1.5, 2, 1}, 2, 4, 4, 2.0f, true, {1.5f, 1, 1, 0.8f}, {2, 2, 2, 2}, 4, 105, 120,
     false, 0, 0, 0, false, 0, 0, 0, 10, 8000, true, 3.0f, 3, 50, 25, 3, 0.7f},
    // House
    {{0, 2, 1, 0, -0.5, 0, 0, 0.5, 1, 1.5, 0.5}, 1, 5, 4, 1.8f, true, {1.2f, 0.8f, 0.8f, 0.5f}, {2, 2, 2, 2}, 3, 105, 115,
     true, 0, 20, 20, false, 0, 0, 0, 8, 7000, true, 2.0f, 2, 70, 25, 3, 0.7f},
    // Rock
    {{-1.5, 0.5, 1, 0.5, 0.5, 0.5, 1, 1, 0.5, 0, -1}, 2, 4, 4, 2.5f, true, {1, 1, 1, 0.5f}, {2, 2, 2, 2}, 2, 100, 105,
     true, 3, 30, 40, true, 1, 4, 25, 0, 6000, true, 1.5f, 1, 100, 28, 3, 0.7f},
    // Acoustic
    {{-3, -1, 0, 0.5, 0, 0, 0, 0.5, 0.5, 0.5, 0}, 0, 5, 4, 1.0f, false, {0, 0, 0, 0}, {2, 2, 2, 2}, 1, 100, 100,
     true, 2, 15, 20, false, 0, 0, 0, 0, 6000, false, 0, 0, 150, 22, 3, 0.6f},
    // Lo-Fi
    {{-2, 1, 1.5, 1, 0.5, 0, -0.5, -1.5, -3, -5, -8}, 1, 5, 4, 2.0f, false, {0, 0, 0, 0}, {2, 2, 2, 2}, 3, 90, 90,
     true, 1, 60, 70, true, 0, 8, 45, 0, 6000, true, 1.0f, 1, 120, 30, 3, 0.8f},
    // Podcast
    {{-10, -4, -1, 0, 0.5, 1, 1.5, 1, 0, -1, -3}, 2, 4, 4, 3.0f, true, {1, 1, 1.5f, 1}, {2, 2, 3, 3}, 6, 90, 90,
     false, 0, 0, 0, false, 0, 0, 0, 0, 6000, false, 0, 0, 150, 70, 3, 0.8f},
    // Match Ref (tonal target and dynamics come from the reference)
    {{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, 1, 5, 4, 1.5f, true, {1, 0.6f, 0.6f, 0.5f}, {2, 2, 2, 2}, 2, 100, 100,
     true, 1, 20, 25, false, 0, 0, 0, 0, 6000, false, 0, 0, 100, 25, 3, 0.85f},
};

// Flush denormals to zero while processing (restored afterwards): filter tails decaying into the denormal range
// cost many times the CPU on x86 and some ARM cores.
struct DenormalGuard
{
#if defined(__SSE__) || defined(_M_X64) || defined(__x86_64__)
    unsigned int old = _mm_getcsr();
    DenormalGuard() { _mm_setcsr(old | 0x8040u); }      // FTZ | DAZ
    ~DenormalGuard() { _mm_setcsr(old); }
#elif defined(__aarch64__)
    uint64_t old = 0;
    DenormalGuard() { __asm__ __volatile__("mrs %0, fpcr" : "=r"(old)); const uint64_t n = old | (1ull << 24); __asm__ __volatile__("msr fpcr, %0" :: "r"(n)); }
    ~DenormalGuard() { __asm__ __volatile__("msr fpcr, %0" :: "r"(old)); }
#elif defined(__arm__) && (defined(__VFP_FP__) && !defined(__SOFTFP__))
    uint32_t old = 0;
    DenormalGuard() { __asm__ __volatile__("vmrs %0, fpscr" : "=r"(old)); const uint32_t n = old | (1u << 24); __asm__ __volatile__("vmsr fpscr, %0" :: "r"(n)); }
    ~DenormalGuard() { __asm__ __volatile__("vmsr fpscr, %0" :: "r"(old)); }
#endif
};

inline void lowerThreadPriority()
{
#if defined(__linux__)
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);     // background work never competes with audio
#endif
}

inline bool writeWholeFile(const std::string& path, const std::string& data)
{
    FILE* f = nullptr;
#if defined(_WIN32)
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w((size_t)std::max(0, n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    f = _wfopen(w.c_str(), L"wb");
#else
    f = std::fopen(path.c_str(), "wb");
#endif
    if (!f) return false;
    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    return std::fclose(f) == 0 && ok;
}

// Folder that holds this plugin's binary (Linux / MPC: read from /proc/self/maps, no libdl needed).
inline std::string ownBinaryFolder()
{
#if defined(__linux__)
    const unsigned long me = (unsigned long)(uintptr_t)&ownBinaryFolder;
    FILE* f = std::fopen("/proc/self/maps", "r");
    if (!f) return std::string();
    char line[4096];
    std::string found;
    while (std::fgets(line, sizeof line, f))
    {
        unsigned long a = 0, b = 0;
        if (std::sscanf(line, "%lx-%lx", &a, &b) != 2 || me < a || me >= b) continue;
        const char* slash = std::strchr(line, '/');
        if (slash) { found = slash; while (!found.empty() && (found.back() == '\n' || found.back() == ' ')) found.pop_back(); }
        break;
    }
    std::fclose(f);
    const size_t k = found.find_last_of('/');
    return k == std::string::npos ? std::string() : found.substr(0, k);
#else
    return std::string();
#endif
}

// ---------------------------------------------------------------------------
// Per-tool presets. Choosing one sets every parameter of that tool: the listed values, and the
// parameter's default for anything not listed, so a preset always sounds the same. Choice 0 ("Custom")
// does nothing. Presets are applied on the worker thread and reported to the host, so the screen follows.
// ---------------------------------------------------------------------------
struct PV { int p; float v; };
struct ToolPreset { const char* name; std::vector<PV> values; };
struct Tool { int first, last; std::vector<ToolPreset> presets; int first2 = -1, last2 = -2; };   // ranges [first, last] (+ [first2, last2])

const std::vector<Tool>& tools()
{
    static const std::vector<Tool> t = {
        // EQ: surgical bands + HP/LP
        { kHpSlope, kB4Ch, {
            {"Flat", {}},
            {"Clean Lows", {{kHpSlope, 3}, {kHpFreq, 28}}},
            {"Mud Cut", {{kHpSlope, 3}, {kHpFreq, 25}, {kB2Freq, 300}, {kB2Gain, -2.5f}, {kB2Q, 1.0f}}},
            {"Tame Harsh", {{kB3Freq, 3200}, {kB3Gain, -2.0f}, {kB3Q, 2.0f}}},
            {"De-Box", {{kB2Freq, 500}, {kB2Gain, -2.0f}, {kB2Q, 1.4f}}},
            {"Vocal Focus", {{kB3Freq, 3000}, {kB3Gain, 1.5f}, {kB3Q, 0.8f}, {kB3Ch, 1}}},
            {"Tight Sides", {{kHpSlope, 2}, {kHpFreq, 120}, {kHpCh, 2}}},
            {"Notch 60 Hz", {{kB1Freq, 60}, {kB1Gain, -18.0f}, {kB1Q, 30.0f}}} }, kB5Freq, kB6Ch },
        // Tonal balance
        { kBassFreq, kTonalCh, {
            {"Neutral", {}},
            {"Warm", {{kBassGain, 1.5f}, {kBassFreq, 90}, {kTilt, -0.5f}}},
            {"Bright", {{kAirGain, 2.0f}, {kAirFreq, 12000}, {kTilt, 0.5f}}},
            {"Smile", {{kBassGain, 1.5f}, {kBassFreq, 80}, {kAirGain, 1.5f}, {kAirFreq, 12000}}},
            {"Vintage Dark", {{kTilt, -1.0f}, {kAirGain, -1.0f}, {kAirFreq, 10000}}},
            {"Modern Air", {{kAirGain, 2.5f}, {kAirFreq, 16000}}},
            {"Big Low End", {{kBassGain, 2.5f}, {kBassFreq, 60}}} } },
        // Color: analog + saturation + exciter + clipper
        { kAnOn, kClipCeil, {
            {"Clean", {}},
            {"Subtle Console", {{kAnOn, 1}, {kAnModel, 0}, {kAnDrive, 35}, {kAnColor, 40}}},
            {"Warm Tape", {{kAnOn, 1}, {kAnModel, 1}, {kAnDrive, 55}, {kAnColor, 60}, {kSatOn, 1}, {kSatType, 0}, {kSatDrive, 4}, {kSatMix, 40}}},
            {"Tube Glow", {{kAnOn, 1}, {kAnModel, 2}, {kAnDrive, 50}, {kAnColor, 40}, {kSatOn, 1}, {kSatType, 1}, {kSatDrive, 5}, {kSatMix, 35}}},
            {"Iron Weight", {{kAnOn, 1}, {kAnModel, 3}, {kAnDrive, 60}, {kAnColor, 50}}},
            {"Air Sparkle", {{kExcAmount, 30}, {kExcFreq, 7000}, {kExcColor, 0}}},
            {"Loud Clip", {{kClipOn, 1}, {kClipMode, 0}, {kClipDrive, 3}, {kClipCeil, -0.5f}}},
            {"Full Analog", {{kAnOn, 1}, {kAnModel, 1}, {kAnDrive, 45}, {kAnColor, 50}, {kSatOn, 1}, {kSatType, 0}, {kSatDrive, 6}, {kSatMix, 30},
                             {kExcAmount, 15}, {kExcFreq, 6000}, {kClipOn, 1}, {kClipDrive, 1.5f}, {kClipCeil, -0.5f}}} } },
        // Glue compressor
        { kGlueOn, kGlueMix, {
            {"Off", {{kGlueOn, 0}}},
            {"Gentle 1.5:1", {{kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 0}, {kGlueAtt, 5}, {kGlueRel, 4}, {kGlueMakeup, 1}}},
            {"Bus Glue 2:1", {{kGlueOn, 1}, {kGlueThr, -14}, {kGlueRatio, 1}, {kGlueAtt, 4}, {kGlueRel, 4}, {kGlueMakeup, 1.5f}}},
            {"Punchy 4:1", {{kGlueOn, 1}, {kGlueThr, -12}, {kGlueRatio, 3}, {kGlueAtt, 5}, {kGlueRel, 1}, {kGlueMakeup, 2}}},
            {"Dense", {{kGlueOn, 1}, {kGlueThr, -18}, {kGlueRatio, 3}, {kGlueAtt, 2}, {kGlueRel, 4}, {kGlueMakeup, 3}}},
            {"Parallel", {{kGlueOn, 1}, {kGlueThr, -24}, {kGlueRatio, 4}, {kGlueAtt, 3}, {kGlueRel, 1}, {kGlueMakeup, 6}, {kGlueMix, 40}}},
            {"Transparent", {{kGlueOn, 1}, {kGlueThr, -10}, {kGlueRatio, 0}, {kGlueAtt, 5}, {kGlueRel, 4}, {kGlueSc, 3}}} } },
        // Multiband
        { kMbOn, kMbRelease, {
            {"Off", {{kMbOn, 0}}},
            {"Gentle Control", {{kMbOn, 1}, {kMbLowThr, -20}, {kMbLowRatio, 1.5f}, {kMbLmThr, -22}, {kMbLmRatio, 1.5f}, {kMbHmThr, -24}, {kMbHmRatio, 1.5f}, {kMbHighThr, -26}, {kMbHighRatio, 1.5f}}},
            {"Tame Low End", {{kMbOn, 1}, {kMbLowThr, -18}, {kMbLowRatio, 3}, {kMbAttack, 20}, {kMbRelease, 200}}},
            {"De-Harsh", {{kMbOn, 1}, {kMbHmThr, -26}, {kMbHmRatio, 3}, {kMbX2, 2000}, {kMbX3, 6000}, {kMbAttack, 5}, {kMbRelease, 80}}},
            {"De-Ess Top", {{kMbOn, 1}, {kMbHighThr, -28}, {kMbHighRatio, 4}, {kMbX3, 7000}, {kMbAttack, 2}, {kMbRelease, 60}}},
            {"Broadcast", {{kMbOn, 1}, {kMbLowThr, -24}, {kMbLowRatio, 3}, {kMbLmThr, -24}, {kMbLmRatio, 3}, {kMbHmThr, -24}, {kMbHmRatio, 3}, {kMbHighThr, -24}, {kMbHighRatio, 3},
                           {kMbLowGain, 2}, {kMbLmGain, 2}, {kMbHmGain, 2}, {kMbHighGain, 2}, {kMbAttack, 5}, {kMbRelease, 120}}} } },
        // Imager
        { kImgOn, kPhaseSafe, {
            {"Neutral", {{kImgOn, 1}}},
            {"Mono Bass", {{kImgOn, 1}, {kMonoBass, 4}}},
            {"Wide Top", {{kImgOn, 1}, {kWidthHigh, 130}, {kMonoBass, 3}}},
            {"Big Stereo", {{kImgOn, 1}, {kWidthLow, 90}, {kWidthMid, 120}, {kWidthHigh, 140}, {kMonoBass, 4}}},
            {"Focused", {{kImgOn, 1}, {kWidthMid, 85}, {kWidthHigh, 90}, {kMonoBass, 5}}},
            {"Mono Check", {{kImgOn, 1}, {kWidthLow, 0}, {kWidthMid, 0}, {kWidthHigh, 0}}} } },
        // Limiter
        { kLimOn, kTruePeak, {
            {"Transparent", {{kLimOn, 1}, {kLimGain, 2}, {kCeiling, -1.0f}, {kLimStyle, 0}, {kLimRelease, 150}}},
            {"Streaming", {{kLimOn, 1}, {kLimGain, 4}, {kCeiling, -1.0f}, {kLimStyle, 0}, {kLimRelease, 120}}},
            {"Punchy", {{kLimOn, 1}, {kLimGain, 5}, {kCeiling, -0.8f}, {kLimStyle, 1}, {kLimRelease, 80}}},
            {"Loud & Dense", {{kLimOn, 1}, {kLimGain, 8}, {kCeiling, -0.5f}, {kLimStyle, 2}, {kLimRelease, 60}}},
            {"Club Hot", {{kLimOn, 1}, {kLimGain, 10}, {kCeiling, -0.3f}, {kLimStyle, 3}, {kLimRelease, 40}}},
            {"Broadcast", {{kLimOn, 1}, {kLimGain, 0}, {kCeiling, -2.0f}, {kLimStyle, 0}, {kLimRelease, 200}}} } },
    };
    return t;
}

#if defined(__arm__) && !defined(__aarch64__)
constexpr int kDefaultQuality = 0;     // 32-bit MPCs (X, Live, Live II, One, Key): Light by default
#else
constexpr int kDefaultQuality = 1;     // 64-bit MPCs and desktop: Precise
#endif

constexpr int kSub = 32;               // internal sub-block (parameter smoothing granularity)
constexpr int kLinTapsPrecise = 16384, kLinTapsLight = 4096;
constexpr int kSlots = 4;              // linear filter slots (worker <-> audio)


} // namespace

class MasterSession : public mpc::Plugin
{
public:
    explicit MasterSession(bool simulation = false) : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        const std::vector<std::string> chs = {"Stereo", "Mid", "Side"};
        const std::vector<std::string> slopes = {"Off", "6 dB", "12 dB", "24 dB", "36 dB", "48 dB"};

        addParam(floatParam("output", "Output", -24.0f, 0.0f, 0.0f, "dB", 1));
        addParam(floatParam("input", "Input", -24.0f, 24.0f, 0.0f, "dB", 1));
        addParam(choiceParam("quality", "Quality", {"Light", "Precise"}, kDefaultQuality));
        addParam(choiceParam("monitor", "Monitor", {"Stereo", "Mono", "Side", "Delta"}, 0));
        addParam(choiceParam("compare", "Compare", {"Off", "Bypass", "Matched"}, 0));
        addParam(choiceParam("target", "Target", {"-14 LUFS", "-16 LUFS", "-11 LUFS", "-9 LUFS", "-23 LUFS", "-24 LUFS"}, 0));

        addParam(boolParam("eq_on", "EQ", true));
        addParam(choiceParam("eq_phase", "EQ Phase", {"Natural", "Linear"}, 0));
        addParam(choiceParam("hp_slope", "HP Slope", slopes, 0));
        addParam(logParam("hp_freq", "HP Freq", 10.0f, 1000.0f, 25.0f, "Hz", 1));
        addParam(choiceParam("hp_ch", "HP M/S", chs, 0));
        addParam(choiceParam("lp_slope", "LP Slope", slopes, 0));
        addParam(logParam("lp_freq", "LP Freq", 1000.0f, 22000.0f, 20000.0f, "Hz", 0));
        addParam(choiceParam("lp_ch", "LP M/S", chs, 0));
        const float bf[4] = {80.0f, 400.0f, 2500.0f, 8000.0f};
        for (int b = 0; b < 4; ++b)
        {
            char id[32], nm[32];
            std::snprintf(id, sizeof id, "b%d_freq", b + 1); std::snprintf(nm, sizeof nm, "B%d Freq", b + 1);
            addParam(logParam(strdup_(id), strdup_(nm), 20.0f, 20000.0f, bf[b], "Hz", 0));
            std::snprintf(id, sizeof id, "b%d_gain", b + 1); std::snprintf(nm, sizeof nm, "B%d Gain", b + 1);
            addParam(floatParam(strdup_(id), strdup_(nm), -18.0f, 18.0f, 0.0f, "dB", 1));
            std::snprintf(id, sizeof id, "b%d_q", b + 1); std::snprintf(nm, sizeof nm, "B%d Q", b + 1);
            addParam(logParam(strdup_(id), strdup_(nm), 0.1f, 40.0f, 0.7f, "", 2));
            std::snprintf(id, sizeof id, "b%d_ch", b + 1); std::snprintf(nm, sizeof nm, "B%d M/S", b + 1);
            addParam(choiceParam(strdup_(id), strdup_(nm), chs, 0));
        }
        addParam(logParam("bass_freq", "Bass Freq", 20.0f, 500.0f, 90.0f, "Hz", 0));
        addParam(floatParam("bass_gain", "Bass", -12.0f, 12.0f, 0.0f, "dB", 1));
        addParam(floatParam("tilt", "Tilt", -6.0f, 6.0f, 0.0f, "dB", 1));
        addParam(logParam("tilt_pivot", "Tilt Pivot", 200.0f, 5000.0f, 1000.0f, "Hz", 0));
        addParam(logParam("air_freq", "Air Freq", 2000.0f, 20000.0f, 12000.0f, "Hz", 0));
        addParam(floatParam("air_gain", "Air", -12.0f, 12.0f, 0.0f, "dB", 1));
        addParam(choiceParam("tonal_ch", "Tonal M/S", chs, 0));

        addParam(boolParam("an_on", "Analog", false));
        addParam(choiceParam("an_model", "Model", {"Console", "Tape", "Tube", "Iron"}, 1));
        addParam(floatParam("an_drive", "An Drive", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(floatParam("an_color", "An Color", 0.0f, 100.0f, 0.0f, "%", 0));

        addParam(boolParam("glue_on", "Glue", false));
        addParam(floatParam("glue_thr", "Glue Thresh", -40.0f, 0.0f, 0.0f, "dB", 1));
        addParam(choiceParam("glue_ratio", "Glue Ratio", {"1.5:1", "2:1", "3:1", "4:1", "10:1"}, 1));
        addParam(choiceParam("glue_att", "Glue Attack", {"0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms"}, 4));
        addParam(choiceParam("glue_rel", "Glue Rel", {"0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto"}, 4));
        addParam(floatParam("glue_makeup", "Glue Makeup", 0.0f, 18.0f, 0.0f, "dB", 1));
        addParam(choiceParam("glue_sc", "Glue SC HPF", {"Off", "60 Hz", "90 Hz", "150 Hz", "250 Hz"}, 2));
        addParam(floatParam("glue_mix", "Glue Mix", 0.0f, 100.0f, 100.0f, "%", 0));

        addParam(boolParam("mb_on", "Multiband", false));
        addParam(logParam("mb_x1", "MB X1", 40.0f, 400.0f, 120.0f, "Hz", 0));
        addParam(logParam("mb_x2", "MB X2", 300.0f, 3000.0f, 1000.0f, "Hz", 0));
        addParam(logParam("mb_x3", "MB X3", 2000.0f, 12000.0f, 5000.0f, "Hz", 0));
        const char* bn[4] = {"Low", "LM", "HM", "High"};
        const char* bi[4] = {"low", "lm", "hm", "high"};
        for (int b = 0; b < 4; ++b)
        {
            char id[32], nm[32];
            std::snprintf(id, sizeof id, "mb_%s_thr", bi[b]); std::snprintf(nm, sizeof nm, "%s Thresh", bn[b]);
            addParam(floatParam(strdup_(id), strdup_(nm), -48.0f, 0.0f, 0.0f, "dB", 1));
            std::snprintf(id, sizeof id, "mb_%s_ratio", bi[b]); std::snprintf(nm, sizeof nm, "%s Ratio", bn[b]);
            addParam(floatParam(strdup_(id), strdup_(nm), 1.0f, 10.0f, 2.0f, ":1", 1, 0.5f));
            std::snprintf(id, sizeof id, "mb_%s_gain", bi[b]); std::snprintf(nm, sizeof nm, "%s Gain", bn[b]);
            addParam(floatParam(strdup_(id), strdup_(nm), -12.0f, 12.0f, 0.0f, "dB", 1));
        }
        addParam(logParam("mb_attack", "MB Attack", 0.5f, 100.0f, 10.0f, "ms", 1));
        addParam(logParam("mb_release", "MB Release", 10.0f, 1000.0f, 150.0f, "ms", 0));

        addParam(boolParam("img_on", "Imager", false));
        addParam(floatParam("width_low", "Width Low", 0.0f, 200.0f, 100.0f, "%", 0));
        addParam(floatParam("width_mid", "Width Mid", 0.0f, 200.0f, 100.0f, "%", 0));
        addParam(floatParam("width_high", "Width High", 0.0f, 200.0f, 100.0f, "%", 0));
        addParam(logParam("img_x1", "Img X1", 60.0f, 1000.0f, 250.0f, "Hz", 0));
        addParam(logParam("img_x2", "Img X2", 1000.0f, 10000.0f, 4000.0f, "Hz", 0));
        addParam(choiceParam("mono_bass", "Mono Bass", {"Off", "60 Hz", "80 Hz", "100 Hz", "120 Hz", "150 Hz", "200 Hz", "250 Hz"}, 0));
        addParam(boolParam("phase_safe", "Phase Safe", true));

        addParam(boolParam("sat_on", "Saturate", false));
        addParam(choiceParam("sat_type", "Sat Type", {"Tape", "Tube", "Transistor"}, 0));
        addParam(floatParam("sat_drive", "Sat Drive", 0.0f, 24.0f, 6.0f, "dB", 1));
        addParam(floatParam("sat_mix", "Sat Mix", 0.0f, 100.0f, 100.0f, "%", 0));
        addParam(floatParam("exc_amount", "Excite", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(logParam("exc_freq", "Excite Freq", 1000.0f, 16000.0f, 5000.0f, "Hz", 0));
        addParam(choiceParam("exc_color", "Exc Color", {"Even", "Blend", "Odd"}, 0));
        addParam(boolParam("clip_on", "Clipper", false));
        addParam(choiceParam("clip_mode", "Clip Mode", {"Soft", "Hard"}, 0));
        addParam(floatParam("clip_drive", "Clip Drive", 0.0f, 12.0f, 0.0f, "dB", 1));
        addParam(floatParam("clip_ceil", "Clip Ceil", -12.0f, 0.0f, -0.5f, "dB", 1));

        addParam(boolParam("lim_on", "Limiter", true));
        addParam(floatParam("lim_gain", "Lim Gain", 0.0f, 24.0f, 0.0f, "dB", 1));
        addParam(floatParam("ceiling", "Ceiling", -12.0f, 0.0f, -1.0f, "dBTP", 1));
        addParam(choiceParam("lim_style", "Lim Style", {"Clean", "Punchy", "Dense", "Loud"}, 0));
        addParam(logParam("lim_release", "Lim Release", 1.0f, 1000.0f, 100.0f, "ms", 0));
        addParam(floatParam("lim_link", "Lim Link", 0.0f, 100.0f, 100.0f, "%", 0));
        addParam(boolParam("true_peak", "True Peak", true));

        addParam(choiceParam("ana_speed", "Ana Speed", {"Fast", "Medium", "Slow"}, 1));
        addParam(choiceParam("ana_tilt", "Ana Tilt", {"0 dB/oct", "3 dB/oct", "4.5 dB/oct"}, 2));
        addParam(boolParam("meter_reset", "Meter Reset", false));

        // ---- read-only meters (not automatable) ----
        meter("m_lufs_m", "LUFS M", -60.0f, 0.0f, "LUFS");
        meter("m_lufs_s", "LUFS S", -60.0f, 0.0f, "LUFS");
        meter("m_lufs_i", "LUFS I", -60.0f, 0.0f, "LUFS");
        meter("m_lra", "LRA", 0.0f, 30.0f, "LU");
        meter("m_tp", "TP Max", -60.0f, 6.0f, "dBTP");
        meter("m_plr", "PLR", 0.0f, 30.0f, "dB");
        meter("m_psr", "PSR", 0.0f, 30.0f, "dB");
        meter("m_corr", "Correlation", -1.0f, 1.0f, "");
        meter("m_to_target", "To Target", -30.0f, 30.0f, "LU");
        meter("m_glue_gr", "Glue GR", 0.0f, 20.0f, "dB");
        meter("m_low_gr", "Low GR", 0.0f, 20.0f, "dB");
        meter("m_lm_gr", "LM GR", 0.0f, 20.0f, "dB");
        meter("m_hm_gr", "HM GR", 0.0f, 20.0f, "dB");
        meter("m_high_gr", "High GR", 0.0f, 20.0f, "dB");
        meter("m_clip_gr", "Clip GR", 0.0f, 12.0f, "dB");
        meter("m_lim_gr", "Lim GR", 0.0f, 24.0f, "dB");
        meter("m_out_l", "Out L", -60.0f, 6.0f, "dB");
        meter("m_out_r", "Out R", -60.0f, 6.0f, "dB");
        meter("m_out_l_rms", "Out L RMS", -60.0f, 6.0f, "dB");
        meter("m_out_r_rms", "Out R RMS", -60.0f, 6.0f, "dB");
        for (int b = 0; b < ms::SpectrumAnalyser::kBands; ++b) meter(kSpecIds[b], kSpecNames[b], -90.0f, 6.0f, "dB");

        // ---- 1.1 additions ----
        addParam(boolParam("tips", "Tips", true));
        {
            std::vector<std::string> idx;
            for (int i = 0; i <= kNumParams; ++i) idx.push_back(std::to_string(i));
            mpc::Param h = choiceParam("help", "Help", idx, 0); h.automatable = false; addParam(h);
            mpc::Param sp = boolParam("splash", "Splash", true); sp.automatable = false; addParam(sp);
        }
        const char* toolIds[kNumPresetParams]   = {"preset_eq", "preset_tonal", "preset_color", "preset_glue", "preset_mb", "preset_img", "preset_lim"};
        const char* toolNames[kNumPresetParams] = {"EQ Preset", "Tone Preset", "Color Preset", "Glue Preset", "MB Preset", "Img Preset", "Lim Preset"};
        for (int t = 0; t < kNumPresetParams; ++t)
        {
            std::vector<std::string> ch = {"Custom"};
            for (const ToolPreset& pr : tools()[(size_t)t].presets) ch.push_back(pr.name);
            mpc::Param pp = choiceParam(toolIds[t], toolNames[t], ch, 0); pp.automatable = false; addParam(pp);
        }
        // ---- 1.2 additions: EQ bands 5 and 6, EQ curve display points ----
        {
            const float bf2[2] = {1000.0f, 12000.0f};
            for (int b = 4; b < 6; ++b)
            {
                char id[32], nm[32];
                std::snprintf(id, sizeof id, "b%d_freq", b + 1); std::snprintf(nm, sizeof nm, "B%d Freq", b + 1);
                addParam(logParam(id, nm, 20.0f, 20000.0f, bf2[b - 4], "Hz", 0));
                std::snprintf(id, sizeof id, "b%d_gain", b + 1); std::snprintf(nm, sizeof nm, "B%d Gain", b + 1);
                addParam(floatParam(id, nm, -18.0f, 18.0f, 0.0f, "dB", 1));
                std::snprintf(id, sizeof id, "b%d_q", b + 1); std::snprintf(nm, sizeof nm, "B%d Q", b + 1);
                addParam(logParam(id, nm, 0.1f, 40.0f, 0.7f, "", 2));
                std::snprintf(id, sizeof id, "b%d_ch", b + 1); std::snprintf(nm, sizeof nm, "B%d M/S", b + 1);
                addParam(choiceParam(id, nm, chs, 0));
            }
            for (int k = 0; k < 60; ++k)
            {
                char id[32], nm[32];
                std::snprintf(id, sizeof id, "m_curve_%d", k); std::snprintf(nm, sizeof nm, "Curve %d", k + 1);
                mpc::Param c = mpc::floatParam(id, nm, -24.0f, 24.0f, 0.0f, "dB", 1); c.automatable = false; addParam(c);
            }
        }

        // ---- 1.3 additions ----
        {
            mpc::Param a = boolParam("auto_go", "Auto Master", false); a.automatable = false; addParam(a);
            std::vector<std::string> g(kAutoGenres, kAutoGenres + kNumAutoGenres);
            addParam(choiceParam("auto_genre", "Auto Style", g, 0));
            addParam(floatParam("auto_amount", "Auto Amount", 0.0f, 100.0f, 70.0f, "%", 0));
            mpc::Param u = boolParam("auto_undo", "Auto Undo", false); u.automatable = false; addParam(u);
            mpc::Param st = mpc::floatParam("auto_state", "Auto Status", 0.0f, 120.0f, 0.0f, "", 0); st.automatable = false; addParam(st);
            addParam(boolParam("ref_listen", "Ref Listen", false));
            std::vector<std::string> sl = {"None"};
            for (int i = 1; i <= kRefSlots; ++i) sl.push_back(std::to_string(i));
            mpc::Param rs = choiceParam("ref_slot", "Ref Track", sl, 0); rs.automatable = false; addParam(rs);
            addParam(boolParam("ref_match", "Ref Match", true));
            addParam(floatParam("ref_start", "Ref Start", 0.0f, 100.0f, 0.0f, "%", 0));
            mpc::Param rst = mpc::floatParam("ref_status", "Ref Status", 0.0f, 10.0f, 0.0f, "", 0); rst.automatable = false; addParam(rst);
            meter("ref_lufs", "Ref LUFS", -60.0f, 0.0f, "LUFS");
            meter("ref_plr", "Ref PLR", 0.0f, 30.0f, "dB");
            { mpc::Param gp = mpc::floatParam("ref_gain", "Ref Gain", -24.0f, 24.0f, 0.0f, "dB", 1); gp.automatable = false; addParam(gp); }
            std::vector<std::string> dl;
            for (int i = 0; i < kNumDeliveries; ++i) dl.push_back(kDeliveries[i].name);
            addParam(choiceParam("delivery", "Delivery", dl, 0));
            mpc::Param dt = boolParam("detect", "Detect BPM/Key", false); dt.automatable = false; addParam(dt);
            { mpc::Param b = mpc::floatParam("det_bpm", "BPM", 0.0f, 300.0f, 0.0f, "", 1); b.automatable = false; addParam(b); }
            { mpc::Param k = mpc::floatParam("det_key", "Key", 0.0f, 24.0f, 0.0f, "", 0); k.automatable = false; addParam(k); }
            std::vector<std::string> us;
            for (int i = 1; i <= 8; ++i) us.push_back("User " + std::to_string(i));
            mpc::Param uslot = choiceParam("user_slot", "User Slot", us, 0); uslot.automatable = false; addParam(uslot);
            mpc::Param usv = boolParam("user_save", "Save User", false); usv.automatable = false; addParam(usv);
            mpc::Param uld = boolParam("user_load", "Load User", false); uld.automatable = false; addParam(uld);
            mpc::Param ust = mpc::floatParam("user_status", "User Status", 0.0f, 10.0f, 0.0f, "", 0); ust.automatable = false; addParam(ust);
        }
        for (auto& t : refTrk_) t.store(nullptr);

        if (numParams() != kNumParams) mpc::log("Master Session: parameter count mismatch (%d vs %d)", numParams(), (int)kNumParams);

        addPrograms();

        sim_ = simulation;
        if (!sim_)
        {
            scanReferenceFolder();
            worker_ = std::thread([this] { workerLoop(); });
        }
    }

    // Host bypass (VST3): plays the latency-aligned dry signal, with a 10 ms fade (no click, no timing jump).
    void setHostBypass(bool b) { hostBypass_.store(b); }
    // Live data for the VST3 editor's displays.
    std::atomic<float> glueInDb{-120.0f};
    const float* hiResSpectrum() const { return spec_.hiDb; }
    ms::EqSettings eqSettingsNow() const { return readEq(); }
    float paramDefault(int i) const { return param(i).def; }
    int latencyNow() const { return latency_ < 0 ? computeLatency() : latency_; }

    // Read-only displays (meters, status, readouts): hosts should show them but not let users edit them.
    static bool isDisplayOnly(int i)
    {
        return (i >= kMLufsM && i < kTips) || i == kHelp || i == kSplash || (i >= kMCurve0 && i < kMCurve0 + 60)
            || i == kAutoState || (i >= kRefStatus && i <= kRefGain) || i == kDetBpm || i == kDetKey || i == kUserStatus;
    }
    // Effective loudness target: the Delivery platform's, or the Target menu's.
    float targetLufs() const
    {
        const int d = ms::clampv(getInt(kDelivery), 0, kNumDeliveries - 1);
        return d > 0 ? kDeliveries[d].lufs : kTargets[ms::clampv(getInt(kTarget), 0, 5)];
    }

    // ---- reference tracks (any thread except audio) ----
    struct RefInfo { std::string name, path, err; int state = 0; ms::AudioStats st; ms::TempoKey tk; };   // state: 0 empty 1 loading 2 ready 3 error
    static constexpr int numRefSlots() { return kRefSlots; }
    void refLoad(int slot, const std::string& path)
    {
        if (slot < 0 || slot >= kRefSlots) return;
        {
            std::lock_guard<std::mutex> lk(refMutex_);
            refPath_[slot] = path; refState_[slot] = path.empty() ? 0 : 1; refErr_[slot].clear();
            refName_[slot] = path.empty() ? std::string() : ms::fileStem(path);
            refWanted_[slot] = !path.empty();
            if (path.empty()) retireRef(slot);
            else refJobs_.push_back({slot, path});
        }
        startRefLoader();
    }
    void refClear(int slot) { refLoad(slot, std::string()); }
    RefInfo refInfo(int slot) const
    {
        RefInfo r;
        if (slot < 0 || slot >= kRefSlots) return r;
        std::lock_guard<std::mutex> lk(refMutex_);
        r.name = refName_[slot]; r.path = refPath_[slot]; r.err = refErr_[slot]; r.state = refState_[slot];
        if (const ms::RefTrack* t = refTrk_[slot].load()) { r.st = t->st; r.tk = refTk_[slot]; }
        return r;
    }
    std::vector<std::string> refPaths() const
    {
        std::lock_guard<std::mutex> lk(refMutex_);
        return std::vector<std::string>(refPath_, refPath_ + kRefSlots);
    }
    void refSetPaths(const std::vector<std::string>& paths)
    {
        for (int i = 0; i < kRefSlots; ++i)
        {
            const std::string pth = i < (int)paths.size() ? paths[(size_t)i] : std::string();
            if (pth != refInfo(i).path) refLoad(i, pth);
        }
    }
    bool refFolderMode() const { return refFolderMode_; }
    std::string refFolder() const { return refFolder_; }

    // ---- Auto Master / detection (for the VST3 editor) ----
    std::string autoSummary() const { std::lock_guard<std::mutex> lk(textMutex_); return autoSummary_; }
    int autoGeneration() const { return autoGen_.load(); }      // changes whenever Auto Master/Undo/Delivery set parameters
    ms::TempoKey detected() const { std::lock_guard<std::mutex> lk(textMutex_); return detTk_; }
    ms::AudioStats lastAnalysis() const { std::lock_guard<std::mutex> lk(textMutex_); return lastStats_; }

    // ---- release recorder (VST3): records the master output to a 24-bit WAV on a background thread ----
    bool recStart(const std::string& path)
    {
        if (recState_.load() != 0) return false;
        if (recThread_.joinable()) recThread_.join();
        recPath_ = path; recFrames_.store(0); recErr_.clear();
        recRing_.assign((size_t)kRecRing * 2, 0.0f);
        recW_.store(0); recR_.store(0); recOverflow_.store(false);
        recState_.store(1);                                 // armed: waits for sound, then records
        recThread_ = std::thread([this] { recWriterLoop(); });
        return true;
    }
    void recStop() { if (recState_.load() == 1 || recState_.load() == 2) recState_.store(3); }
    int recStatus() const { return recState_.load(); }      // 0 idle 1 waiting for sound 2 recording 3 finishing 4 done 5 error
    double recSeconds() const { return fs_ > 0 ? recFrames_.load() / fs_ : 0.0; }
    std::string recFile() const { std::lock_guard<std::mutex> lk(textMutex_); return recDone_; }
    std::string recError() const { std::lock_guard<std::mutex> lk(textMutex_); return recErr_; }
    double sampleRate() const { return fs_; }

    // ---- user presets: text files of "id=value" lines, keyed by the permanent parameter ids ----
    static bool isPresetParam(int i)
    {
        if (i < kNumControls) return i != kMonitor && i != kCompare && i != kMeterReset && i != kAnaSpeed && i != kAnaTilt;
        return (i >= kB5Freq && i <= kB6Ch) || i == kDelivery;
    }
    std::string presetText(const std::string& name) const
    {
        std::string t = "# Master Session preset\nformat=1\nname=" + name + "\n";
        char b[64];
        for (int i = 0; i < kNumParams; ++i)
            if (isPresetParam(i)) { std::snprintf(b, sizeof b, "=%.7g\n", get(i)); t += param(i).id + b; }
        return t;
    }
    bool savePresetFile(const std::string& path, const std::string& name) const { return writeWholeFile(path, presetText(name)); }
    // Applies a preset (call from any thread but audio). Parameters missing from the file go to their defaults.
    bool loadPresetFile(const std::string& path, std::string* nameOut = nullptr)
    {
        std::vector<uint8_t> bytes;
        if (!ms::readWholeFile(path, bytes)) return false;
        const std::string txt(bytes.begin(), bytes.end());
        if (txt.find("# Master Session preset") != 0) return false;
        std::vector<float> v((size_t)kNumParams);
        for (int i = 0; i < kNumParams; ++i) v[(size_t)i] = param(i).def;
        size_t pos = 0;
        while (pos < txt.size())
        {
            size_t e = txt.find('\n', pos); if (e == std::string::npos) e = txt.size();
            std::string line = txt.substr(pos, e - pos); pos = e + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t q = line.find('=');
            if (line.empty() || line[0] == '#' || q == std::string::npos) continue;
            const std::string id = line.substr(0, q), val = line.substr(q + 1);
            if (id == "name") { if (nameOut) *nameOut = val; continue; }
            for (int i = 0; i < kNumParams; ++i)
                if (isPresetParam(i) && param(i).id == id) { v[(size_t)i] = (float)std::atof(val.c_str()); break; }
        }
        const bool was = tWorker; tWorker = true;
        for (int i = 0; i < kNumParams; ++i) if (isPresetParam(i)) setNotify(i, v[(size_t)i]);
        for (int t = 0; t < kNumPresetParams; ++t) setNotify(kFirstPreset + t, 0.0f);
        tWorker = was;
        seenDelivery_ = getInt(kDelivery);
        autoGen_.fetch_add(1);
        return true;
    }
    void setUserPresetFolder(const std::string& f) { std::lock_guard<std::mutex> lk(textMutex_); userFolder_ = f; }
    std::string userPresetFolder() const { std::lock_guard<std::mutex> lk(textMutex_); return userFolder_; }

    ~MasterSession() override
    {
        stop_.store(true);
        if (worker_.joinable()) worker_.join();
        if (autoThread_.joinable()) autoThread_.join();
        refStop_.store(true);
        if (refThread_.joinable()) refThread_.join();
        if (recState_.load() == 1 || recState_.load() == 2) recState_.store(3);
        if (recThread_.joinable()) recThread_.join();
        for (auto& t : refTrk_) delete t.exchange(nullptr);
        for (auto& g : refGrave_) delete g.first;
    }

    // -----------------------------------------------------------------------
    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        if (!sim_) pauseWorker();
        capState_.store(0);
        fs_ = sampleRate;

        eqNat_.prepare(2.0 * fs_);
        designer_.init(kLinTapsPrecise, ms::PartitionedConvolver::B);
        conv_.prepare(kLinTapsPrecise / ms::PartitionedConvolver::B);
        for (auto& s : slots_) s.allocate(kLinTapsPrecise / ms::PartitionedConvolver::B, ms::PartitionedConvolver::B);
        // initial linear filter, designed synchronously so Linear mode is ready from the first sample
        lastLinTaps_ = currentLinTaps();
        lastDesigned_ = readEq();
        designer_.design(lastDesigned_, fs_, lastLinTaps_, slots_[0]);
        conv_.setFilter(&slots_[0]);
        convCur_ = 0; convNext_ = -1; lastPublished_ = 0;
        pending_.store(-1); busyMask_.store(1);

        anOs_[0].prepare(2, false, kSub); anOs_[1].prepare(2, true, kSub);
        colOs_[0].prepare(4, false, kSub); colOs_[1].prepare(4, true, kSub);   // 4x in both: 2x lets a driven
                                                                                // 14 kHz tone alias its 5th harmonic to 18 kHz
        analog_.prepare(2.0 * fs_);
        glue_.prepare(fs_);
        mb_.prepare(fs_);
        img_.prepare(fs_);
        sat_[0].prepare(4.0 * fs_); sat_[1].prepare(4.0 * fs_);
        exc_[0].prepare(4.0 * fs_); exc_[1].prepare(4.0 * fs_);
        lim_.prepare(fs_);
        band_.prepare(fs_);
        safe_.prepare(fs_, 1.0);
        safe_.setDetection(64, 1.0);      // input is band-limited to 20.5 kHz: 64 taps read it within 0.006 dB

        const int maxLat = kLinTapsPrecise / 2 + ms::PartitionedConvolver::B + 200 + 200 + lim_.latency()
                         + ms::BandLimit::kTaps + 256;
        for (int c = 0; c < 2; ++c)
        {
            anDelay_[c].allocate(256); colDelay_[c].allocate(256); dry_[c].allocate(maxLat);
            tpDelay_[c].allocate(512); tpDelay_[c].setDelay(band_.latency() + safe_.latency());
        }

        outLoud_.prepare(fs_); inLoud_.prepare(fs_);
        tpm_.prepare();
        blockQ_.allocate(4096); stQ_.allocate(4096); tpQ_.allocate(4096);
        stats_.init();
        spec_.init(fs_);
        specRing_.assign(kSpecRing, 0.0f); specWrite_.store(0);
        corrC_ = std::exp(-1.0 / (0.3 * fs_));
        rmsC_ = std::exp(-1.0 / (0.3 * fs_));
        tpHist_.assign(30, 0.0f);

        updateLatency(true);
        prepared_.store(true);
        resumeWorker();
    }

    void reset() override
    {
        eqNat_.reset(); conv_.reset();
        for (auto& o : anOs_) o.reset();
        for (auto& o : colOs_) o.reset();
        analog_.reset(); glue_.reset(); mb_.reset(); img_.reset();
        for (auto& s : sat_) s.reset();
        for (auto& e : exc_) e.reset();
        lim_.reset(); band_.reset(); safe_.reset();
        for (int c = 0; c < 2; ++c) { anDelay_[c].clear(); colDelay_[c].clear(); dry_[c].clear(); tpDelay_[c].clear(); }
        tpMix_.snap(tpStageTarget() ? 1.0 : 0.0);
        outLoud_.reset(); inLoud_.reset(); tpm_.reset();
        sLR_ = sLL_ = sRR_ = 0; rmsL_ = rmsR_ = 0; pkL_ = pkR_ = 0;
        inGain_.snap(ms::dbToGain(get(kInput))); outGain_.snap(ms::dbToGain(get(kOutput)));
        anMix_.snap(anActiveTarget() ? 1.0 : 0.0);
        colMix_.snap(colActiveTarget() ? 1.0 : 0.0);
        eqMix_.snap(1.0);
        matchGain_.snap(1.0);
        firstBlock_ = true;
    }

    void parameterChanged(int index, float plainValue) override
    {
        (void)plainValue;
        // Remember what was moved (cheap atomics only: this can run on the audio thread). The worker turns it
        // into the help text and applies per-tool presets. Changes the worker makes itself are not counted.
        if (!tWorker && (index < kNumControls || index == kTips || (index >= kFirstPreset && index < kFirstPreset + kNumPresetParams)
                         || (index >= kB5Freq && index < kMCurve0)
                         || index == kAutoGenre || index == kAutoAmount || (index >= kRefListen && index <= kRefStart)
                         || index == kDelivery || index == kUserSlot))
        {
            lastMoved_.store(index);
            moves_.fetch_add(1);
            int lo = loMoved_.load();
            while (index < lo && !loMoved_.compare_exchange_weak(lo, index)) {}
            int hi = hiMoved_.load();
            while (index > hi && !hiMoved_.compare_exchange_weak(hi, index)) {}
        }
        // EQ Phase and Quality change the latency: tell the host (it re-reads it and re-aligns the track)
        if ((index == kEqPhase || index == kQuality) && prepared_.load()) updateLatency(false);
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        char b[32];
        if (index >= kMLufsM && index <= kMLufsI) { if (v <= -59.95f) out = "-inf"; else { std::snprintf(b, sizeof b, "%.1f", v); out = b; } return true; }
        if (index == kMTpMax || (index >= kMOutL && index <= kMOutRRms)) { if (v <= -59.95f) out = "-inf"; else { std::snprintf(b, sizeof b, "%.1f", v); out = b; } return true; }
        if (index == kMCorr) { std::snprintf(b, sizeof b, "%+.2f", v); out = b; return true; }
        if (index == kMToTarget) { std::snprintf(b, sizeof b, "%+.1f", v); out = b; return true; }
        if (index == kAutoState) { out = autoStateText((int)std::lround(v)); return true; }
        if (index == kRefSlot)
        {
            const int i = (int)std::lround(v);
            if (i <= 0) { out = "None"; return true; }
            std::lock_guard<std::mutex> lk(refMutex_);
            const std::string& n = refName_[ms::clampv(i - 1, 0, kRefSlots - 1)];
            out = n.empty() ? std::to_string(i) + ": empty" : std::to_string(i) + ": " + n;
            if (out.size() > 31) out = out.substr(0, 30) + ".";
            return true;
        }
        if (index == kRefStatus)
        {
            static const char* t[6] = {"No reference", "Loading...", "Ready", "Can't read file", "Slot is empty", "Reloading (new rate)"};
            out = t[ms::clampv((int)std::lround(v), 0, 5)]; return true;
        }
        if (index == kRefLufs) { if (v <= -59.95f) out = "--"; else { std::snprintf(b, sizeof b, "%.1f", v); out = b; } return true; }
        if (index == kRefGain) { std::snprintf(b, sizeof b, "%+.1f", v); out = b; return true; }
        if (index == kUserSlot)
        {
            const int i = ms::clampv((int)std::lround(v), 0, 7);
            out = "User " + std::to_string(i + 1) + (userExists_[i].load() ? "" : " (empty)");
            return true;
        }
        if (index == kUserStatus)
        {
            static const char* t[6] = {"", "Saved", "Loaded", "Slot is empty", "Can't save here", "Can't read preset"};
            out = t[ms::clampv((int)std::lround(v), 0, 5)]; return true;
        }
        if (index == kDetBpm) { if (v < 1.0f) out = "--"; else { std::snprintf(b, sizeof b, "%.1f", v); out = b; } return true; }
        if (index == kDetKey)
        {
            const int k = (int)std::lround(v);
            out = k <= 0 ? std::string("--") : std::string(ms::keyName(k)) + " (" + ms::camelot(k) + ")";
            return true;
        }
        if (index == kHpFreq || index == kLpFreq || index == kB1Freq || index == kB2Freq || index == kB3Freq || index == kB4Freq
            || index == kB5Freq || index == kB6Freq
            || index == kBassFreq || index == kTiltPivot || index == kAirFreq || index == kMbX1 || index == kMbX2 || index == kMbX3
            || index == kImgX1 || index == kImgX2 || index == kExcFreq)
        {
            if (v >= 1000.0f) std::snprintf(b, sizeof b, v >= 9995.0f ? "%.1fk" : "%.2fk", v / 1000.0f);
            else std::snprintf(b, sizeof b, v < 100.0f ? "%.1f" : "%.0f", v);
            out = b; return true;
        }
        return false;
    }

    // -----------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 2) return;
        const float* inL = (ctx.inputs && ctx.numInputs > 0) ? ctx.inputs[0] : nullptr;
        const float* inR = (ctx.inputs && ctx.numInputs > 1) ? ctx.inputs[1] : inL;

        DenormalGuard ftz;
        readBlockSettings();
        syncLinearFilters();
        beginRefBlock();
        const bool capturing = capState_.load(std::memory_order_acquire) == 1;
        const bool recording = recState_.load(std::memory_order_acquire) == 1 || recState_.load(std::memory_order_acquire) == 2;

        for (int off = 0; off < n; off += kSub)
        {
            const int m = std::min(kSub, n - off);
            float rawL[kSub], rawR[kSub], L[kSub], R[kSub];
            for (int i = 0; i < m; ++i)          // read ALL inputs of the sub-block before writing outputs (in place)
            {
                rawL[i] = inL ? inL[off + i] : 0.0f;
                rawR[i] = inR ? inR[off + i] : 0.0f;
            }
            if (capturing) captureAuto(rawL, rawR, m);
            processSub(rawL, rawR, L, R, m);
            if (recording) recordOut(L, R, m);       // the master, before any reference A/B
            mixReference(L, R, m);
            for (int i = 0; i < m; ++i)
            {
                // filter tails dying away in double precision: anything below -500 dBFS is silence
                ctx.outputs[0][off + i] = std::fabs(L[i]) < 1e-25f ? 0.0f : L[i];
                ctx.outputs[1][off + i] = std::fabs(R[i]) < 1e-25f ? 0.0f : R[i];
            }
        }
        firstBlock_ = false;
    }

private:
    // ---- Auto Master capture (audio thread): appends input blocks that carry sound ----
    void captureAuto(const float* l, const float* r, int m)
    {
        float pk = 0;
        for (int i = 0; i < m; ++i) pk = std::max(pk, std::max(std::fabs(l[i]), std::fabs(r[i])));
        if (pk < 1e-3f) return;                               // below -60 dBFS: pauses and silence are skipped
        const size_t pos = capPos_.load(std::memory_order_relaxed);
        const size_t k = std::min((size_t)m, capFrames_ - pos);
        for (size_t i = 0; i < k; ++i) { capL_[pos + i] = l[i]; capR_[pos + i] = r[i]; }
        capPos_.store(pos + k, std::memory_order_release);
        if (pos + k >= capFrames_) capState_.store(2, std::memory_order_release);
    }

    // ---- reference playback (audio thread) ----
    void beginRefBlock()
    {
        const int slot = getInt(kRefSlot);
        ms::RefTrack* t = slot > 0 ? refTrk_[ms::clampv(slot - 1, 0, kRefSlots - 1)].load(std::memory_order_acquire) : nullptr;
        if (t && std::fabs(t->fs - fs_) > 0.5) t = nullptr;
        if (t != refCur_) { refCur_ = t; refStartSeen_ = -1.0f; }
        if (t)
        {
            const float st = get(kRefStart);
            if (st != refStartSeen_)
            {
                refStartSeen_ = st;
                refStartFrame_ = (size_t)(ms::clampv(st, 0.0f, 100.0f) * 0.01 * (double)(t->frames - 1));
                refPos_ = refStartFrame_;
            }
        }
        refListenT_ = (getBool(kRefListen) && t) ? 1.0 : 0.0;
        refGainT_ = ms::dbToGain(getBool(kRefMatch) ? refGainDb_.load() : 0.0f) * (t ? t->scale : 0.0f);
    }
    void mixReference(float* L, float* R, int m)
    {
        if (!refCur_ && refX_.y < 1e-6) return;
        const int mon = bs_.monitor;
        for (int i = 0; i < m; ++i)
        {
            const double x = refX_.next(refListenT_);
            const double g = refG_.next(refGainT_);
            float rl = 0, rr = 0;
            if (refCur_)
            {
                const int16_t* p = &refCur_->pcm[refPos_ * 2];
                rl = (float)(p[0] * g); rr = (float)(p[1] * g);
                if (++refPos_ >= refCur_->frames) refPos_ = refStartFrame_ < refCur_->frames ? refStartFrame_ : 0;
                if (mon == 1) { const float mm = 0.5f * (rl + rr); rl = rr = mm; }
                else if (mon == 2) { const float ss = 0.5f * (rl - rr); rl = ss; rr = -ss; }
            }
            if (x > 1e-6) { L[i] += (float)x * (rl - L[i]); R[i] += (float)x * (rr - R[i]); }
        }
    }

    // ---- release recorder (audio thread side): lock-free ring, the writer thread drains it ----
    void recordOut(const float* L, const float* R, int m)
    {
        size_t w = recW_.load(std::memory_order_relaxed);
        const size_t r = recR_.load(std::memory_order_acquire);
        for (int i = 0; i < m; ++i)
        {
            if (w - r >= (size_t)kRecRing) { recOverflow_.store(true); break; }
            const size_t k = (w % (size_t)kRecRing) * 2;
            recRing_[k] = L[i]; recRing_[k + 1] = R[i]; ++w;
        }
        recW_.store(w, std::memory_order_release);
    }

    // ---- settings snapshot (audio thread, once per host block) ----
    struct Block
    {
        int quality, monitor, compare, phase;
        bool anOn, glueOn, mbOn, imgOn, satOn, clipOn, limOn;
        float excAmt;
        double inGain, outGain;
        bool tpStage;
    } bs_{};

    void readBlockSettings()
    {
        bs_.quality = getInt(kQuality); bs_.monitor = getInt(kMonitor); bs_.compare = getInt(kCompare);
        bs_.phase = getInt(kEqPhase);
        bs_.anOn = getBool(kAnOn); bs_.glueOn = getBool(kGlueOn); bs_.mbOn = getBool(kMbOn); bs_.imgOn = getBool(kImgOn);
        bs_.satOn = getBool(kSatOn); bs_.clipOn = getBool(kClipOn); bs_.limOn = getBool(kLimOn);
        bs_.excAmt = get(kExcAmount) * 0.01f;
        bs_.inGain = ms::dbToGain(get(kInput)); bs_.outGain = ms::dbToGain(get(kOutput));
        if (bs_.phase != lastPhase_)
        {
            conv_.reset();        // start the convolver from silence: no stale history after a mode change
            lastPhase_ = bs_.phase;
        }
        const int q = bs_.quality;
        if (q != lastQuality_)
        {
            // switching oversamplers: start the new ones from rest
            anOs_[q].reset(); colOs_[q].reset(); sat_[q].reset(); exc_[q].reset();
            lastQuality_ = q;
        }

        eqTarget_ = readEq();
        // analog
        analog_.set(getInt(kAnModel), get(kAnDrive) * 0.01f, get(kAnColor) * 0.01f);
        // glue
        static const float ratios[5] = {1.5f, 2.0f, 3.0f, 4.0f, 10.0f};
        static const float atts[6] = {0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f};
        static const float rels[5] = {100.0f, 300.0f, 600.0f, 1200.0f, -1.0f};
        static const float scs[5] = {0.0f, 60.0f, 90.0f, 150.0f, 250.0f};
        glue_.set(get(kGlueThr), ratios[ms::clampv(getInt(kGlueRatio), 0, 4)], atts[ms::clampv(getInt(kGlueAtt), 0, 5)],
                  rels[ms::clampv(getInt(kGlueRel), 0, 4)], get(kGlueMakeup), scs[ms::clampv(getInt(kGlueSc), 0, 4)], get(kGlueMix) * 0.01f);
        // multiband
        mb_.setCrossovers(get(kMbX1), get(kMbX2), get(kMbX3));
        for (int b = 0; b < 4; ++b)
            mb_.setBand(b, get(kMbLowThr + 3 * b), get(kMbLowRatio + 3 * b), get(kMbLowGain + 3 * b), get(kMbAttack), get(kMbRelease));
        // imager
        static const float monoHz[8] = {0, 60, 80, 100, 120, 150, 200, 250};
        img_.setFreqs(get(kImgX1), get(kImgX2), monoHz[ms::clampv(getInt(kMonoBass), 0, 7)]);
        img_.setWidths(get(kWidthLow) * 0.01f, get(kWidthMid) * 0.01f, get(kWidthHigh) * 0.01f, getBool(kPhaseSafe));
        // colour
        sat_[q].set(getInt(kSatType), get(kSatDrive), bs_.satOn ? get(kSatMix) * 0.01f : 0.0f);
        exc_[q].set(bs_.excAmt, get(kExcFreq), getInt(kExcColor));
        clip_.set(getInt(kClipMode) == 0, get(kClipDrive), get(kClipCeil));
        // limiter
        lim_.set(getInt(kLimStyle), get(kCeiling), get(kLimRelease), get(kLimLink) * 0.01f, getBool(kTruePeak),
                 bs_.limOn ? get(kLimGain) : 0.0f);
        lim_.setEnabled(bs_.limOn);
        lim_.setDetection(48, 1.0);       // the safety stage after the band limit enforces the exact ceiling
        tpm_.setTaps(q ? 64 : 48);
        // true-peak safety stage: ceiling with a 0.02 dB internal margin, slow release (barely moves)
        safe_.set(ms::TruePeakLimiter::Safety, get(kCeiling) - 0.02f, 200.0f, 1.0f, true, 0.0f);
        bs_.tpStage = tpStageTarget();
        // smoothers
        const double sr = fs_;
        refX_.setTime(15, sr); refG_.setTime(60, sr);
        inGain_.setTime(20, sr); outGain_.setTime(20, sr); anMix_.setTime(12, sr); colMix_.setTime(12, sr);
        eqMix_.setTime(15, sr); matchGain_.setTime(50, sr); tpMix_.setTime(10, sr); byp_.setTime(10, sr);
    }

    ms::EqSettings readEq() const
    {
        ms::EqSettings s;
        s.on = getBool(kEqOn);
        s.hpSlope = getInt(kHpSlope); s.hpFreq = get(kHpFreq); s.hpCh = getInt(kHpCh);
        s.lpSlope = getInt(kLpSlope); s.lpFreq = get(kLpFreq); s.lpCh = getInt(kLpCh);
        for (int b = 0; b < ms::EqSettings::kBands; ++b)
        {
            const int base = b < 4 ? kB1Freq + 4 * b : kB5Freq + 4 * (b - 4);
            s.bFreq[b] = get(base); s.bGain[b] = get(base + 1); s.bQ[b] = get(base + 2); s.bCh[b] = getInt(base + 3);
        }
        s.bassFreq = get(kBassFreq); s.bassGain = get(kBassGain); s.tilt = get(kTilt); s.tiltPivot = get(kTiltPivot);
        s.airFreq = get(kAirFreq); s.airGain = get(kAirGain); s.tonalCh = getInt(kTonalCh);
        return s;
    }
    static bool eqHasSections(const ms::EqSettings& s)
    {
        if (s.hpSlope || s.lpSlope) return true;
        for (double g : s.bGain) if (std::fabs(g) > 1e-4) return true;   // all 6 bands
        return std::fabs(s.bassGain) > 1e-4 || std::fabs(s.tilt) > 1e-4 || std::fabs(s.airGain) > 1e-4;
    }
    bool anActiveTarget() const
    {
        const ms::EqSettings s = readEq();
        return getBool(kAnOn) || (getInt(kEqPhase) == 0 && s.on && eqHasSections(s));
    }
    bool colActiveTarget() const { return getBool(kSatOn) || get(kExcAmount) > 0.5f || getBool(kClipOn); }
    // Band limit + safety stage (exact true-peak ceiling) run in Precise with the limiter and True Peak on.
    // Light keeps single-stage 4x true-peak limiting (BS.1770 grade) to save CPU on 32-bit MPCs.
    bool tpStageTarget() const { return getInt(kQuality) == 1 && getBool(kLimOn) && getBool(kTruePeak); }

    // ---- linear filter hand-over (lock-free) ----
    void syncLinearFilters()
    {
        if (convNext_ >= 0 && !conv_.busyFading()) { convCur_ = convNext_; convNext_ = -1; }
        if (convNext_ < 0)
        {
            const int p = pending_.exchange(-1);
            if (p >= 0 && p != convCur_)
            {
                busyMask_.store((1 << convCur_) | (1 << p));
                conv_.beginFade(&slots_[p]);
                convNext_ = p;
            }
        }
        busyMask_.store((1 << convCur_) | (convNext_ >= 0 ? (1 << convNext_) : 0));
    }

    int currentLinTaps() const { return getInt(kQuality) ? kLinTapsPrecise : kLinTapsLight; }

    int computeLatency() const
    {
        const int q = getInt(kQuality);
        const int lin = getInt(kEqPhase) == 1 ? (currentLinTaps() / 2 + ms::PartitionedConvolver::B) : 0;
        return lin + anOs_[q].latency() + colOs_[q].latency() + lim_.latency() + band_.latency() + safe_.latency();
    }
    void updateLatency(bool force)
    {
        const int l = computeLatency();
        if (force || l != latency_) { latency_ = l; setLatency(l); }
    }

    // ---- the chain, one sub-block ----
    void processSub(const float* rawL, const float* rawR, float* L, float* R, int n)
    {
        const int q = bs_.quality;
        const bool linear = bs_.phase == 1;
        const int dryLat = computeLatency();
        for (int c = 0; c < 2; ++c) dry_[c].setDelay(dryLat);

        // input trim
        for (int i = 0; i < n; ++i) { const float g = (float)inGain_.next(bs_.inGain); L[i] = rawL[i] * g; R[i] = rawR[i] * g; }

        // M/S
        float M[kSub], S[kSub];
        for (int i = 0; i < n; ++i) { M[i] = 0.5f * (L[i] + R[i]); S[i] = 0.5f * (L[i] - R[i]); }

        // EQ (linear phase part at base rate)
        if (linear) for (int i = 0; i < n; ++i) conv_.process(M[i], S[i]);

        // 2x block: natural EQ + analog character
        const bool anTarget = bs_.anOn || (!linear && eqTarget_.on && eqHasSections(eqTarget_));
        eqNat_.update(eqTarget_, (double)n / fs_);
        const bool eqNatOn = !linear && eqTarget_.on;
        {
            float dL[kSub], dR[kSub];
            anDelay_[0].setDelay(anOs_[q].latency()); anDelay_[1].setDelay(anOs_[q].latency());
            for (int i = 0; i < n; ++i) { dL[i] = anDelay_[0].process(M[i] + S[i]); dR[i] = anDelay_[1].process(M[i] - S[i]); }
            const double mixT = anTarget ? 1.0 : 0.0;
            if (anTarget || anMix_.y > 1e-6)
            {
                float* hm = anOs_[q].up(0, M, n);
                float* hs = anOs_[q].up(1, S, n);
                const bool anOn = bs_.anOn;
                for (int i = 0; i < 2 * n; ++i)
                {
                    double mm = hm[i], ss = hs[i];
                    if (!linear)
                    {
                        const double em = eqMix_.next(eqNatOn ? 1.0 : 0.0);
                        double em2 = mm, es2 = ss;
                        eqNat_.process(em2, es2);
                        mm += em * (em2 - mm); ss += em * (es2 - ss);
                    }
                    double l = mm + ss, r = mm - ss;
                    if (anOn) { l = analog_.process(0, l); r = analog_.process(1, r); }
                    hm[i] = (float)l; hs[i] = (float)r;            // reuse buffers as L/R
                }
                float oL[kSub], oR[kSub];
                anOs_[q].down(0, oL, n); anOs_[q].down(1, oR, n);
                for (int i = 0; i < n; ++i)
                {
                    const float a = (float)anMix_.next(mixT);
                    L[i] = dL[i] + a * (oL[i] - dL[i]); R[i] = dR[i] + a * (oR[i] - dR[i]);
                }
            }
            else
            {
                for (int i = 0; i < n; ++i) { L[i] = dL[i]; R[i] = dR[i]; anMix_.next(0.0); }
                eqMix_.snap(eqNatOn ? 1.0 : 0.0);
            }
        }

        // glue
        float glueGr = 0;
        if (bs_.glueOn) { glueGr = glue_.process(L, R, n); glueInDb.store(glue_.lastInDb); }
        // multiband
        float mbGr[4] = {0, 0, 0, 0};
        if (bs_.mbOn) mb_.process(L, R, n, mbGr);
        // imager
        if (bs_.imgOn) img_.process(L, R, n);

        // oversampled colour block
        float clipOver = 0.0f;
        {
            const bool colTarget = bs_.satOn || bs_.excAmt > 0.005f || bs_.clipOn;
            float dL[kSub], dR[kSub];
            colDelay_[0].setDelay(colOs_[q].latency()); colDelay_[1].setDelay(colOs_[q].latency());
            for (int i = 0; i < n; ++i) { dL[i] = colDelay_[0].process(L[i]); dR[i] = colDelay_[1].process(R[i]); }
            if (colTarget || colMix_.y > 1e-6)
            {
                const int F = colOs_[q].factor();
                float* hl = colOs_[q].up(0, L, n);
                float* hr = colOs_[q].up(1, R, n);
                const bool clipOn = bs_.clipOn;
                for (int i = 0; i < F * n; ++i)
                {
                    float l = hl[i], r = hr[i];
                    l = sat_[q].process(0, l); r = sat_[q].process(1, r);
                    l = exc_[q].process(0, l); r = exc_[q].process(1, r);
                    if (clipOn) { l = clip_.process(l, clipOver); r = clip_.process(r, clipOver); }
                    hl[i] = l; hr[i] = r;
                }
                float oL[kSub], oR[kSub];
                colOs_[q].down(0, oL, n); colOs_[q].down(1, oR, n);
                const double mixT = colTarget ? 1.0 : 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const float a = (float)colMix_.next(mixT);
                    L[i] = dL[i] + a * (oL[i] - dL[i]); R[i] = dR[i] + a * (oR[i] - dR[i]);
                }
            }
            else for (int i = 0; i < n; ++i) { L[i] = dL[i]; R[i] = dR[i]; colMix_.next(0.0); }
        }

        // limiter (always runs: it carries the constant look-ahead delay; Off = unity gain)
        const float limGr = lim_.process(L, R, n);
        const double byT = hostBypass_.load() ? 1.0 : 0.0;

        // true-peak band limit + safety stage (constant latency: a matching delay when not engaged)
        {
            float dL[kSub], dR[kSub];
            for (int i = 0; i < n; ++i) { dL[i] = tpDelay_[0].process(L[i]); dR[i] = tpDelay_[1].process(R[i]); }
            if (bs_.tpStage || tpMix_.y > 1e-6)
            {
                float bL[kSub], bR[kSub];
                for (int i = 0; i < n; ++i) { bL[i] = L[i]; bR[i] = R[i]; band_.process(bL[i], bR[i]); }
                safe_.process(bL, bR, n);
                const double t = bs_.tpStage ? 1.0 : 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const float a = (float)tpMix_.next(t);
                    L[i] = dL[i] + a * (bL[i] - dL[i]); R[i] = dR[i] + a * (bR[i] - dR[i]);
                }
            }
            else
            {
                for (int i = 0; i < n; ++i) { L[i] = dL[i]; R[i] = dR[i]; }
                tpMix_.snap(0.0);
            }
        }

        // output trim + meters
        for (int i = 0; i < n; ++i)
        {
            const float g = (float)outGain_.next(bs_.outGain);
            L[i] *= g; R[i] *= g;
            meterSample(L[i], R[i], rawL[i], rawR[i]);
        }

        // gain-reduction readouts (max over the hop, published by the worker)
        hopGlueGr_ = std::max(hopGlueGr_, glueGr);
        for (int b = 0; b < 4; ++b) hopMbGr_[b] = std::max(hopMbGr_[b], mbGr[b]);
        if (clipOver > 1.0f) hopClipGr_ = std::max(hopClipGr_, ms::fastGainToDb(clipOver));
        hopLimGr_ = std::max(hopLimGr_, bs_.limOn ? limGr : 0.0f);

        // compare / monitor
        for (int i = 0; i < n; ++i)
        {
            const float dl = dry_[0].process(rawL[i]), dr = dry_[1].process(rawR[i]);
            const float mg = (float)matchGain_.next(matchTarget_);
            float ol = L[i], orr = R[i];
            if (bs_.compare == 1) { ol = dl; orr = dr; }
            else if (bs_.compare == 2) { ol = dl * mg; orr = dr * mg; }
            const float by = (float)byp_.next(byT);
            if (by > 0.0f) { ol += by * (dl - ol); orr += by * (dr - orr); }
            switch (bs_.monitor)
            {
                case 1: { const float mm = 0.5f * (ol + orr); ol = orr = mm; break; }
                case 2: { const float ss = 0.5f * (ol - orr); ol = ss; orr = -ss; break; }
                case 3: { if (bs_.compare == 0) { ol = L[i] - dl; orr = R[i] - dr; } break; }
                default: break;
            }
            L[i] = ol; R[i] = orr;
        }
    }

    // ---- per-sample metering (audio thread) ----
    inline void meterSample(float l, float r, float rawL, float rawR)
    {
        tpm_.process(l, r);
        sLR_ = l * r + corrC_ * (sLR_ - (double)l * r);
        sLL_ = l * l + corrC_ * (sLL_ - (double)l * l);
        sRR_ = r * r + corrC_ * (sRR_ - (double)r * r);
        rmsL_ = l * l + rmsC_ * (rmsL_ - (double)l * l);
        rmsR_ = r * r + rmsC_ * (rmsR_ - (double)r * r);
        pkL_ = std::max(pkL_, std::fabs(l)); pkR_ = std::max(pkR_, std::fabs(r));
        int w = specWrite_.load(std::memory_order_relaxed);
        specRing_[(size_t)w] = 0.5f * (l + r);
        specWrite_.store((w + 1) & (kSpecRing - 1), std::memory_order_release);

        inLoud_.process(rawL, rawR);
        if (outLoud_.process(l, r))
        {
            // a 100 ms hop completed
            if (outLoud_.haveBlock()) blockQ_.push(outLoud_.blockPower());
            if (outLoud_.haveShortTerm()) stQ_.push(outLoud_.shortTermPower());
            tpQ_.push(tpm_.takeHopMax());
            aMom_.store((float)outLoud_.momentary()); aSt_.store((float)outLoud_.shortTerm());
            const double den = std::sqrt(sLL_ * sRR_);
            aCorr_.store(den > 1e-12 ? (float)(sLR_ / den) : 0.0f);
            aOutL_.store(ms::fastGainToDb(pkL_ + 1e-9f)); aOutR_.store(ms::fastGainToDb(pkR_ + 1e-9f));
            aRmsL_.store(ms::fastGainToDb((float)std::sqrt(rmsL_) * 1.41421356f + 1e-9f));   // sine-referenced RMS
            aRmsR_.store(ms::fastGainToDb((float)std::sqrt(rmsR_) * 1.41421356f + 1e-9f));
            pkL_ = pkR_ = 0;
            aGlueGr_.store(hopGlueGr_); aClipGr_.store(hopClipGr_); aLimGr_.store(hopLimGr_);
            for (int b = 0; b < 4; ++b) { aMbGr_[b].store(hopMbGr_[b]); hopMbGr_[b] = 0; }
            hopGlueGr_ = hopClipGr_ = hopLimGr_ = 0;
            // loudness-matched compare: follow (out - in) short-term loudness slowly
            const double li = inLoud_.shortTerm(), lo = outLoud_.shortTerm();
            if (li > -60.0 && lo > -60.0)
            {
                matchDb_ += 0.05 * ((lo - li) - matchDb_);      // ~2 s time constant at 10 updates/s
                matchTarget_ = std::pow(10.0, ms::clampv(matchDb_, -30.0, 30.0) / 20.0);
            }
        }
    }

    // ---- worker thread ----
    void pauseWorker()
    {
        pauseReq_.store(true);
        for (int i = 0; i < 500 && !paused_.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    void resumeWorker() { pauseReq_.store(false); }

    // Help text, loading page and per-tool presets (worker thread).
    void workerHelpAndPresets()
    {
        tWorker = true;
        const double age = std::chrono::duration<double>(std::chrono::steady_clock::now() - born_).count();
        publish(kSplash, age < 2.0 ? 1.0f : 0.0f);

        const long moves = moves_.load();
        const long delta = moves - lastMoves_;
        lastMoves_ = moves;
        const int moved = lastMoved_.load();
        const int lo = loMoved_.exchange(1 << 30), hi = hiMoved_.exchange(-1);
        // Many different parameters changing at once is a program, project or preset load, not a hand on a
        // control (dragging one knob changes one parameter many times, which is fine).
        const bool bulk = (delta > 4 && hi - lo > 6) || age < 1.5;
        if (bulk)
        {
            for (int t = 0; t < kNumPresetParams; ++t) seenPreset_[t] = getInt(kFirstPreset + t);
            seenDelivery_ = getInt(kDelivery);
            publish(kHelp, 0.0f);
        }
        else if (delta > 0)
        {
            if (getBool(kTips)) publish(kHelp, (float)(moved + 1));
            for (int t = 0; t < kNumPresetParams; ++t)
            {
                const int c = getInt(kFirstPreset + t);
                if (c != seenPreset_[t]) { seenPreset_[t] = c; if (c > 0) applyToolPreset(t, c - 1); }
            }
            const int d = getInt(kDelivery);
            if (d != seenDelivery_)
            {
                seenDelivery_ = d;
                if (d > 0 && d < kNumDeliveries)
                {
                    setNotify(kCeiling, kDeliveries[d].ceiling);
                    setNotify(kTruePeak, 1.0f);
                    setNotify(kLimOn, 1.0f);
                    autoGen_.fetch_add(1);
                }
            }
        }
        if (!getBool(kTips) && getInt(kHelp) != 0) publish(kHelp, 0.0f);
        tWorker = false;
    }

    void applyToolPreset(int tool, int which)
    {
        const Tool& tl = tools()[(size_t)tool];
        if (which < 0 || which >= (int)tl.presets.size()) return;
        for (int r = 0; r < 2; ++r)
        {
            const int a = r ? tl.first2 : tl.first, b = r ? tl.last2 : tl.last;
            for (int i = a; i <= b; ++i)
            {
                float val = param(i).def;
                for (const PV& pv : tl.presets[(size_t)which].values) if (pv.p == i) val = pv.v;
                if (get(i) != val) { set(i, val); notifyHostParameterChanged(i); }
            }
        }
    }

    void workerLoop()
    {
        using clock = std::chrono::steady_clock;
        auto lastMeters = clock::now(), lastSpec = clock::now();
        while (!stop_.load())
        {
            if (pauseReq_.load()) { paused_.store(true); std::this_thread::sleep_for(std::chrono::milliseconds(2)); continue; }
            paused_.store(false);
            if (!prepared_.load()) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); continue; }

            workerDesign();
            workerStats();
            workerHelpAndPresets();
            workerAuto();
            workerRefs();
            const auto now = clock::now();
            const double sinceSpec = std::chrono::duration<double>(now - lastSpec).count();
            if (sinceSpec >= 0.066) { workerSpectrum(sinceSpec); lastSpec = now; }
            if (std::chrono::duration<double>(now - lastMeters).count() >= 0.1) { workerPublish(); lastMeters = now; }
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
    }

    void workerDesign()
    {
        const ms::EqSettings s = readEq();
        const int taps = currentLinTaps();
        if (s == lastDesigned_ && taps == lastLinTaps_) return;
        const int busy = busyMask_.load();
        int slot = -1;
        for (int i = 0; i < kSlots; ++i) if (!(busy & (1 << i)) && i != lastPublished_) { slot = i; break; }
        if (slot < 0) return;                                   // try again next tick
        designer_.design(s, fs_, taps, slots_[slot]);
        lastDesigned_ = s; lastLinTaps_ = taps; lastPublished_ = slot;
        pending_.store(slot);
    }

    void workerStats()
    {
        double v;
        const bool reset = getBool(kMeterReset);
        if (reset != lastReset_) { lastReset_ = reset; stats_.reset(); tpMax_ = 0; }
        while (blockQ_.pop(v)) stats_.addBlock(v);
        while (stQ_.pop(v)) stats_.addShortTerm(v);
        while (tpQ_.pop(v))
        {
            tpHist_[(size_t)tpHead_] = (float)v; tpHead_ = (tpHead_ + 1) % 30;
            tpMax_ = std::max(tpMax_, (float)v);
        }
    }

    void workerSpectrum(double dt)
    {
        const int w = specWrite_.load(std::memory_order_acquire);
        // copy the newest kN samples, oldest first
        static thread_local std::vector<float> buf;
        if ((int)buf.size() != ms::SpectrumAnalyser::kN) buf.assign(ms::SpectrumAnalyser::kN, 0.0f);
        for (int i = 0; i < ms::SpectrumAnalyser::kN; ++i)
            buf[(size_t)i] = specRing_[(size_t)((w - ms::SpectrumAnalyser::kN + i) & (kSpecRing - 1))];
        static const double taus[3] = {0.25, 0.8, 2.5};
        spec_.analyse(buf.data(), dt, taus[ms::clampv(getInt(kAnaSpeed), 0, 2)]);
        static const double tiltsHi[3] = {0.0, 3.0, 4.5};
        spec_.updateHiRes(spec_.lastAvgCoef, tiltsHi[ms::clampv(getInt(kAnaTilt), 0, 2)]);
    }

    void publish(int idx, float v)
    {
        const mpc::Param& p = param(idx);
        v = ms::clampv(v, p.min, p.max);
        // publish when the displayed value (1 decimal; 2 for correlation) would change
        const float step = idx == kMCorr ? 0.005f : 0.05f;
        if (std::fabs(v - get(idx)) < step && !forcePublish_) return;
        set(idx, v);
        notifyHostParameterChanged(idx);
    }

    void workerPublish()
    {
        const float mom = aMom_.load(), st = aSt_.load();
        const double I = stats_.integrated();
        const double tpDb = 20.0 * std::log10(std::max(1e-9f, tpMax_));
        float tp3 = 0; for (float t : tpHist_) tp3 = std::max(tp3, t);
        const double tp3Db = 20.0 * std::log10(std::max(1e-9f, tp3));
        publish(kMLufsM, mom);
        publish(kMLufsS, st);
        publish(kMLufsI, (float)I);
        publish(kMLra, (float)stats_.lra());
        publish(kMTpMax, (float)tpDb);
        publish(kMPlr, I > -70 ? (float)(tpDb - I) : 0.0f);
        publish(kMPsr, st > -70 ? (float)(tp3Db - st) : 0.0f);
        publish(kMCorr, aCorr_.load());
        const float tgt = targetLufs();
        publish(kMToTarget, I > -70 ? (float)(I - tgt) : 0.0f);
        publish(kMGlueGr, aGlueGr_.load());
        for (int b = 0; b < 4; ++b) publish(kMLowGr + b, aMbGr_[b].load());
        publish(kMClipGr, aClipGr_.load());
        publish(kMLimGr, aLimGr_.load());
        publish(kMOutL, aOutL_.load()); publish(kMOutR, aOutR_.load());
        publish(kMOutLRms, aRmsL_.load()); publish(kMOutRRms, aRmsR_.load());
        static const double tilts[3] = {0.0, 3.0, 4.5};
        const double tilt = tilts[ms::clampv(getInt(kAnaTilt), 0, 2)];
        for (int b = 0; b < ms::SpectrumAnalyser::kBands; ++b) publish(kMSpec0 + b, (float)spec_.bandDb(b, tilt));
        // EQ curve (exact analog response of the current settings, Mid channel: what a Stereo band does)
        {
            const ms::EqSettings es = readEq();
            ms::EqSection sec[ms::kEqSlots];
            ms::buildSections(es, sec);
            for (int k = 0; k < 60; ++k)
            {
                const double f = 20.0 * std::pow(1000.0, (k + 0.5) / 60.0);
                const double db = es.on ? 20.0 * std::log10(std::max(1e-6, ms::eqAnalogMag(sec, 1, f))) : 0.0;
                publish(kMCurve0 + k, (float)db);
            }
        }
        forcePublish_ = false;
    }

    void setNotify(int i, float v) { if (get(i) != v) { set(i, v); notifyHostParameterChanged(i); } }

    static std::string autoStateText(int v)
    {
        char b[48];
        if (v <= 0) return "Press Auto Master and play";
        if (v == 1) return "Listening - play the song";
        if (v <= 100) { std::snprintf(b, sizeof b, "Listening... %d%%", v); return b; }
        switch (v)
        {
            case 101: return "Working it out...";
            case 102: return "Done - tweak anything";
            case 103: return "Undone - back to before";
            case 104: return "Load a reference first";
            case 105: return "Too quiet - play the song";
            case 106: return "Tempo and key detected";
            default: return "";
        }
    }

    // MPC: reference tracks and user presets live in folders next to the plugin.
    void scanReferenceFolder()
    {
#if !defined(MS_NO_REF_FOLDER) && defined(__linux__)
        const std::string bin = ownBinaryFolder();                 // .../GC Master Session - VST - Master Session/VST
        if (bin.empty()) return;
        const size_t k = bin.find_last_of('/');
        pluginDir_ = k == std::string::npos ? bin : bin.substr(0, k);
        refFolder_ = pluginDir_ + "/References";
        ::mkdir(refFolder_.c_str(), 0755);
        userFolder_ = pluginDir_ + "/User Presets";
        ::mkdir(userFolder_.c_str(), 0755);
        std::vector<std::string> names;
        if (DIR* d = ::opendir(refFolder_.c_str()))
        {
            while (dirent* e = ::readdir(d))
            {
                const std::string n = e->d_name;
                if (!n.empty() && n[0] != '.' && ms::isAudioFileName(n)) names.push_back(n);
            }
            ::closedir(d);
        }
        std::sort(names.begin(), names.end());
        refFolderMode_ = true;
        for (int i = 0; i < kRefSlots && i < (int)names.size(); ++i)
        {
            refPath_[i] = refFolder_ + "/" + names[(size_t)i];
            refName_[i] = ms::fileStem(names[(size_t)i]);
            refWanted_[i] = true;
        }
        if (!names.empty()) set(kRefSlot, 1.0f);
#endif
    }

    // caller holds refMutex_
    void retireRef(int slot)
    {
        if (ms::RefTrack* old = refTrk_[slot].exchange(nullptr)) refGrave_.push_back({old, std::chrono::steady_clock::now()});
    }
    void startRefLoader()
    {
        {
            std::lock_guard<std::mutex> lk(refMutex_);
            if (refLoaderRunning_ || refJobs_.empty()) return;
            refLoaderRunning_ = true;
        }
        if (refThread_.joinable()) refThread_.join();
        refThread_ = std::thread([this] { refLoaderLoop(); });
    }
    void refLoaderLoop()
    {
        lowerThreadPriority();
        while (!refStop_.load())
        {
            std::pair<int, std::string> job;
            double fs;
            {
                std::lock_guard<std::mutex> lk(refMutex_);
                if (refJobs_.empty()) { refLoaderRunning_ = false; return; }
                job = refJobs_.front(); refJobs_.pop_front();
                fs = fs_;
            }
            ms::RefTrack* t = new ms::RefTrack();
            std::string err;
            const bool ok = ms::loadRefTrack(job.second, fs, *t, err);
            ms::TempoKey tk;
            if (ok)
            {
                // tempo / key from up to 60 s in the middle of the track
                const size_t len = std::min(t->frames, (size_t)(60.0 * fs)), a = (t->frames - len) / 2;
                std::vector<float> l(len), r(len);
                for (size_t i = 0; i < len; ++i) { l[i] = t->pcm[(a + i) * 2] * t->scale; r[i] = t->pcm[(a + i) * 2 + 1] * t->scale; }
                tk = ms::detectTempoKey(l.data(), r.data(), len, fs);
            }
            std::lock_guard<std::mutex> lk(refMutex_);
            const int sl = job.first;
            if (refPath_[sl] != job.second) { delete t; continue; }      // replaced while loading
            if (ok) { retireRef(sl); refTrk_[sl].store(t, std::memory_order_release); refState_[sl] = 2; refName_[sl] = t->name; refTk_[sl] = tk; }
            else { delete t; refState_[sl] = 3; refErr_[sl] = err; }
        }
        std::lock_guard<std::mutex> lk(refMutex_);
        refLoaderRunning_ = false;
    }

    void workerRefs()
    {
        tWorker = true;
        const int sel = getInt(kRefSlot);
        bool startLoader = false;
        float refI = -60.0f, refPlr = 0.0f;
        int status = 0;
        {
            std::lock_guard<std::mutex> lk(refMutex_);
            const auto now = std::chrono::steady_clock::now();
            for (size_t i = 0; i < refGrave_.size();)
            {
                if (std::chrono::duration<double>(now - refGrave_[i].second).count() > 1.5)
                { delete refGrave_[i].first; refGrave_[i] = refGrave_.back(); refGrave_.pop_back(); }
                else ++i;
            }
            for (int sl = 0; sl < kRefSlots; ++sl)
            {
                if (refPath_[sl].empty() || refState_[sl] == 1 || refState_[sl] == 3) continue;
                // on the MPC only the selected reference is kept in memory
                const bool wanted = refFolderMode_ ? (sl == sel - 1) : refWanted_[sl];
                const ms::RefTrack* t = refTrk_[sl].load();
                if (!wanted) { if (t && refFolderMode_) { retireRef(sl); refState_[sl] = 0; } continue; }
                if (!t || std::fabs(t->fs - fs_) > 0.5)
                {
                    bool queued = false;
                    for (auto& j : refJobs_) if (j.first == sl) queued = true;
                    if (!queued) { refJobs_.push_back({sl, refPath_[sl]}); refState_[sl] = 1; startLoader = true; }
                }
            }
            if (sel > 0)
            {
                const int sl = sel - 1;
                const ms::RefTrack* t = refTrk_[sl].load();
                if (refPath_[sl].empty()) status = 4;
                else if (refState_[sl] == 1) status = t ? 5 : 1;
                else if (refState_[sl] == 3) status = 3;
                else if (t) status = 2;
                if (t && std::fabs(t->fs - fs_) < 0.5)
                {
                    refI = (float)t->st.lufsI; refPlr = (float)t->st.plr;
                    const double I = stats_.integrated(), st = aSt_.load();
                    const double m = I > -70.0 ? I : (st > -60.0 ? st : -999.0);
                    if (m > -900.0 && t->st.lufsI > -69.0) refGainDb_.store((float)ms::clampv(m - t->st.lufsI, -24.0, 24.0));
                }
            }
        }
        if (startLoader) startRefLoader();
        publish(kRefStatus, (float)status);
        publish(kRefLufs, refI);
        publish(kRefPlr, refPlr);
        publish(kRefGain, getBool(kRefMatch) ? refGainDb_.load() : 0.0f);
        workerUserPresets();
        tWorker = false;
    }

    void workerUserPresets()
    {
        const std::string folder = userPresetFolder();
        auto slotPath = [&](int i) { return folder + "/User " + std::to_string(i + 1) + ".mspreset"; };
        if (!folder.empty() && (userScanTick_++ % 60) == 0)        // about twice a second
            for (int i = 0; i < 8; ++i)
            {
                std::vector<uint8_t> b;
                userExists_[i].store(ms::readWholeFile(slotPath(i), b));
            }
        const int slot = ms::clampv(getInt(kUserSlot), 0, 7);
        if (getBool(kUserSave))
        {
            const bool ok = !folder.empty() && savePresetFile(slotPath(slot), "User " + std::to_string(slot + 1));
            if (ok) userExists_[slot].store(true);
            setNotify(kUserSave, 0.0f);
            publish(kUserStatus, ok ? 1.0f : 4.0f);
            requestDisplayUpdate();
        }
        if (getBool(kUserLoad))
        {
            setNotify(kUserLoad, 0.0f);
            if (!userExists_[slot].load()) publish(kUserStatus, 3.0f);
            else publish(kUserStatus, loadPresetFile(slotPath(slot)) ? 2.0f : 5.0f);
        }
    }

    // ---- Auto Master and tempo/key detection (worker side) ----
    struct AutoJob
    {
        int mode = 0, genre = 0, quality = 0, delivery = 0;
        float amount = 0.7f, target = -14.0f;
        double fs = 48000;
        size_t frames = 0;
        std::vector<float> current;      // all parameter values when Auto Master was pressed
        bool haveRef = false;
        ms::AudioStats ref;
    };
    struct AutoOut
    {
        int status = 102;
        std::vector<std::pair<int, float>> values;
        std::string summary;
        ms::TempoKey tk;
        ms::AudioStats in;
    };
    AutoJob autoJob_;
    AutoOut autoOut_;

    bool activeRefStats(ms::AudioStats& st)
    {
        const int sel = getInt(kRefSlot);
        if (sel <= 0) return false;
        std::lock_guard<std::mutex> lk(refMutex_);
        const ms::RefTrack* t = refTrk_[sel - 1].load();
        if (!t || !t->st.valid) return false;
        st = t->st;
        return true;
    }

    void workerAuto()
    {
        tWorker = true;
        const bool go = getBool(kAutoGo), det = getBool(kDetect);
        if (autoPhase_ == 0 && (go || det))
        {
            autoMode_ = go ? 0 : 1;
            ms::AudioStats rs;
            if (autoMode_ == 0 && getInt(kAutoGenre) == kGenreMatchRef && !activeRefStats(rs))
            {
                publish(kAutoState, 104.0f);
                setNotify(kAutoGo, 0.0f);
            }
            else
            {
                capState_.store(0);
                capFrames_ = (size_t)(kCaptureSeconds * fs_);
                if (capL_.size() < capFrames_) { capL_.assign(capFrames_, 0.0f); capR_.assign(capFrames_, 0.0f); }
                capPos_.store(0);
                capState_.store(1, std::memory_order_release);
                autoPhase_ = 1;
                publish(kAutoState, 1.0f);
            }
        }
        else if (autoPhase_ == 1)
        {
            const bool still = autoMode_ == 0 ? go : det;
            if (!still) { capState_.store(0); autoPhase_ = 0; publish(kAutoState, 0.0f); }
            else if (capState_.load(std::memory_order_acquire) == 2)
            {
                AutoJob j;
                j.mode = autoMode_; j.genre = ms::clampv(getInt(kAutoGenre), 0, kNumAutoGenres - 1);
                j.amount = ms::clampv(get(kAutoAmount) * 0.01f, 0.0f, 1.0f);
                j.delivery = ms::clampv(getInt(kDelivery), 0, kNumDeliveries - 1);
                j.target = targetLufs();
                j.quality = getInt(kQuality);
                j.fs = fs_; j.frames = capFrames_;
                j.current.resize((size_t)kNumParams);
                for (int i = 0; i < kNumParams; ++i) j.current[(size_t)i] = get(i);
                j.haveRef = activeRefStats(j.ref);
                autoJob_ = std::move(j);
                autoReady_.store(false);
                if (autoThread_.joinable()) autoThread_.join();
                autoThread_ = std::thread([this] { lowerThreadPriority(); autoOut_ = autoAnalyse(autoJob_); autoReady_.store(true); });
                autoPhase_ = 2;
                publish(kAutoState, 101.0f);
            }
            else
            {
                const double pr = (double)capPos_.load() / (double)std::max<size_t>(1, capFrames_);
                publish(kAutoState, (float)ms::clampv(1.0 + std::floor(pr * 99.0), 1.0, 99.0));
            }
        }
        else if (autoPhase_ == 2 && autoReady_.load())
        {
            if (autoThread_.joinable()) autoThread_.join();
            const AutoOut& o = autoOut_;
            {
                std::lock_guard<std::mutex> lk(textMutex_);
                detTk_ = o.tk; lastStats_ = o.in;
                if (autoMode_ == 0) autoSummary_ = o.summary;
            }
            forcePublish_ = true;
            publish(kDetBpm, (float)o.tk.bpm);
            publish(kDetKey, (float)o.tk.key);
            if (autoMode_ == 0 && o.status == 102)
            {
                autoUndo_.clear();
                for (int i = 0; i < kNumParams; ++i) if (isAutoManaged(i)) autoUndo_.push_back({i, get(i)});
                for (auto& kv : o.values) setNotify(kv.first, kv.second);
                for (int t = 0; t < kNumPresetParams; ++t) { setNotify(kFirstPreset + t, 0.0f); seenPreset_[t] = 0; }
            }
            setNotify(autoMode_ == 0 ? kAutoGo : kDetect, 0.0f);
            publish(kAutoState, autoMode_ == 0 ? (float)o.status : 106.0f);
            autoGen_.fetch_add(1);
            autoPhase_ = 0;
        }
        if (getBool(kAutoUndo))
        {
            if (!autoUndo_.empty())
            {
                for (auto& kv : autoUndo_) setNotify(kv.first, kv.second);
                autoUndo_.clear();
                publish(kAutoState, 103.0f);
                autoGen_.fetch_add(1);
            }
            setNotify(kAutoUndo, 0.0f);
        }
        tWorker = false;
    }

    // Parameters the Auto Master sets (everything that shapes the sound; not listening/metering choices).
    static bool isAutoManaged(int i)
    {
        if (i < kNumControls)
            return i != kQuality && i != kMonitor && i != kCompare && i != kTarget && i != kEqPhase && i != kAnaSpeed
                && i != kAnaTilt && i != kMeterReset && i != kOutput;
        return i >= kB5Freq && i <= kB6Ch;
    }

    struct SimResult { double outI = -70, glue = 0, lim = 0, limMax = 0, tp = -120; double mb[4] = {0, 0, 0, 0}; };

    AutoOut autoAnalyse(const AutoJob& j)
    {
        AutoOut o;
        const float* L = capL_.data();
        const float* Rr = capR_.data();
        const size_t n = j.frames;
        const double fs = j.fs;
        const double mbX[3] = {120.0, 1000.0, 5000.0};
        ms::analyseAudio(L, Rr, n, fs, o.in, mbX);
        o.tk = ms::detectTempoKey(L, Rr, n, fs);
        if (!o.in.valid || o.in.lufsI < -50.0) { o.status = 105; return o; }
        if (j.mode == 1) { o.status = 106; return o; }

        const AutoRecipe& rc = kRecipes[j.genre];
        const bool matchRef = j.genre == kGenreMatchRef && j.haveRef;
        const double amt = j.amount;

        // ---- start from a clean chain (defaults), keep the user's listening choices ----
        std::vector<float> P = j.current;
        for (int i = 0; i < kNumParams; ++i) if (isAutoManaged(i)) P[(size_t)i] = param(i).def;

        // gain staging: bring the input to about -18 LUFS so every stage works in its sweet spot
        const double trim = std::round(ms::clampv(-18.0 - o.in.lufsI, -18.0, 18.0) * 10.0) / 10.0;
        P[kInput] = (float)trim;

        // loudness target and ceiling
        double T = j.target;
        if (matchRef) T = ms::clampv(j.ref.lufsI, -20.0, -6.0);
        double ceil = j.delivery > 0 ? kDeliveries[j.delivery].ceiling : (T >= -9.5 ? -0.3 : -1.0);
        if (T > -14.0 && (j.delivery == 1 || j.delivery == 7)) ceil = std::min(ceil, -2.0);   // Spotify / SoundCloud: louder than -14 -> -2 dBTP

        // ---- tonal balance ----
        double M[31], G[31], C[31];
        double mMax = -300;
        for (int b = 0; b < 31; ++b) mMax = std::max(mMax, o.in.bandDb[b]);
        for (int b = 0; b < 31; ++b)
        {
            const double f = ms::bandCentre(b), tilt = 4.5 * std::log2(f / 1000.0);
            M[b] = o.in.bandDb[b] + tilt;
            if (matchRef) G[b] = j.ref.bandDb[b] + tilt;
            else
            {
                const double lf = std::log(f);
                double g = rc.curve[0];
                if (f >= kCurveHz[10]) g = rc.curve[10];
                else for (int k = 0; k < 10; ++k)
                    if (f >= kCurveHz[k] && f < kCurveHz[k + 1])
                    {
                        const double u = (lf - std::log(kCurveHz[k])) / (std::log(kCurveHz[k + 1]) - std::log(kCurveHz[k]));
                        g = rc.curve[k] + u * (rc.curve[k + 1] - rc.curve[k]);
                    }
                    else if (f < kCurveHz[0]) g = rc.curve[0];
                G[b] = g;
            }
        }
        auto meanOf = [](const double* a, int b0, int b1) { double s = 0; for (int b = b0; b <= b1; ++b) s += a[b]; return s / (b1 - b0 + 1); };
        const double mM = meanOf(M, 10, 23), mG = meanOf(G, 10, 23);
        double D[31];
        for (int b = 0; b < 31; ++b) D[b] = (b < 2 || b > 29) ? 0.0 : (G[b] - mG) - (M[b] - mM);
        for (int pass = 0; pass < 2; ++pass)
        {
            double t[31];
            for (int b = 0; b < 31; ++b)
                t[b] = 0.25 * D[std::max(0, b - 1)] + 0.5 * D[b] + 0.25 * D[std::min(30, b + 1)];
            for (int b = 0; b < 31; ++b) D[b] = t[b];
        }
        for (int b = 0; b < 31; ++b)
        {
            double c = ms::clampv(D[b], -6.0, 6.0) * amt * rc.corr;
            if (c > 0 && b >= 28) c = std::min(c, 3.0);                   // gentle with boosts above 12 kHz
            if (c > 0 && b <= 3) c = std::min(c, 2.0);                    // ... and below 40 Hz
            if (c > 0 && o.in.bandDb[b] < mMax - 55.0) c = 0.0;           // never boost what isn't there
            C[b] = c;
        }

        // ---- fit the EQ: bass and air shelves, then up to four bells, each where the remaining error is largest ----
        ms::EqSettings eq;
        eq.on = true;
        auto respDb = [](const ms::EqSettings& e, int b) {
            ms::EqSection sec[ms::kEqSlots];
            ms::buildSections(e, sec);
            return 20.0 * std::log10(std::max(1e-9, ms::eqAnalogMag(sec, 1, ms::bandCentre(b))));
        };
        eq.bassFreq = (j.genre == 1 || j.genre == 2) ? 70.0 : 90.0;
        {
            const double g = ms::clampv(meanOf(C, 4, 7) * 0.8, -4.0, 4.0);
            eq.bassGain = std::fabs(g) < 0.4 ? 0.0 : std::round(g * 10) / 10;
        }
        eq.airFreq = 12000.0;
        {
            const double g = ms::clampv(meanOf(C, 27, 29) * 0.8, -3.0, 3.5);
            eq.airGain = std::fabs(g) < 0.4 ? 0.0 : std::round(g * 10) / 10;
        }
        int nb = 0;
        for (; nb < 4; ++nb)
        {
            int best = -1; double bv = 0;
            double res[31];
            for (int b = 3; b <= 29; ++b) res[b] = C[b] - respDb(eq, b);
            for (int b = 3; b <= 29; ++b)
            {
                const double w = b >= 28 ? 0.7 : 1.0;
                if (std::fabs(res[b]) * w > bv) { bv = std::fabs(res[b]) * w; best = b; }
            }
            if (best < 0 || bv < 0.6) break;
            const double peak = res[best];
            int lo = best, hi = best;
            while (lo > 3 && res[lo - 1] * peak > 0 && std::fabs(res[lo - 1]) > 0.5 * std::fabs(peak)) --lo;
            while (hi < 29 && res[hi + 1] * peak > 0 && std::fabs(res[hi + 1]) > 0.5 * std::fabs(peak)) ++hi;
            const double oct = std::max(0.67, (hi - lo + 1) / 3.0);
            const double q = ms::clampv(std::sqrt(std::pow(2.0, oct)) / (std::pow(2.0, oct) - 1.0), 0.5, 2.2);
            eq.bFreq[nb] = std::round(1000.0 * std::pow(2.0, (0.5 * (lo + hi) - 17) / 3.0));
            eq.bQ[nb] = std::round(q * 100) / 100;
            eq.bGain[nb] = std::round(ms::clampv(peak * 0.9, -5.0, 5.0) * 10) / 10;
        }
        // two refinement passes on the bell gains
        for (int it = 0; it < 2; ++it)
            for (int k = 0; k < nb; ++k)
            {
                const int b = ms::clampv((int)std::lround(17 + 3 * std::log2(eq.bFreq[k] / 1000.0)), 3, 29);
                const double r = C[b] - respDb(eq, b);
                eq.bGain[k] = std::round(ms::clampv(eq.bGain[k] + 0.7 * r, -5.0, 5.0) * 10) / 10;
            }
        // order the bells low to high
        for (int a = 0; a < nb; ++a)
            for (int b2 = a + 1; b2 < nb; ++b2)
                if (eq.bFreq[b2] < eq.bFreq[a]) { std::swap(eq.bFreq[a], eq.bFreq[b2]); std::swap(eq.bGain[a], eq.bGain[b2]); std::swap(eq.bQ[a], eq.bQ[b2]); }
        P[kEqOn] = 1;
        P[kHpSlope] = (float)rc.hpSlope; P[kHpFreq] = rc.hpFreq;
        const int bf[4] = {kB1Freq, kB2Freq, kB3Freq, kB4Freq};
        for (int k = 0; k < 4; ++k)
        {
            if (k < nb) { P[(size_t)bf[k]] = (float)eq.bFreq[k]; P[(size_t)bf[k] + 1] = (float)eq.bGain[k]; P[(size_t)bf[k] + 2] = (float)eq.bQ[k]; }
        }
        P[kBassFreq] = (float)eq.bassFreq; P[kBassGain] = (float)eq.bassGain;
        P[kAirFreq] = (float)eq.airFreq; P[kAirGain] = (float)eq.airGain;

        // ---- dynamics ----
        float glueT = rc.glueGr, mbT[4] = {rc.mbGr[0], rc.mbGr[1], rc.mbGr[2], rc.mbGr[3]};
        int limStyle = rc.limStyle; bool clip = rc.clip; float clipDrive = rc.clipDrive;
        if (matchRef)
        {
            if (j.ref.plr < 8.0) { glueT = 2.5f; limStyle = 2; clip = true; clipDrive = 2.0f; }
            else if (j.ref.plr > 11.0) { glueT = 1.0f; limStyle = 0; clip = false; }
        }
        glueT *= (float)amt;
        for (float& m : mbT) m *= (float)amt;
        static const float ratios[5] = {1.5f, 2.0f, 3.0f, 4.0f, 10.0f};
        const bool glueOn = glueT >= 0.3f;
        P[kGlueOn] = glueOn ? 1.0f : 0.0f;
        P[kGlueRatio] = (float)rc.ratio; P[kGlueAtt] = (float)rc.attack; P[kGlueRel] = (float)rc.release;
        P[kGlueSc] = 2; P[kGlueMix] = 100; P[kGlueMakeup] = 0;
        P[kGlueThr] = (float)ms::clampv(o.in.lufsI + trim - 3.0, -40.0, 0.0);
        const bool mbOn = rc.mb && amt > 0.1;
        P[kMbOn] = mbOn ? 1.0f : 0.0f;
        for (int b = 0; b < 4; ++b)
        {
            P[(size_t)(kMbLowThr + 3 * b)] = (float)ms::clampv(o.in.regionRmsDb[b] + trim + 3.0, -48.0, 0.0);
            P[(size_t)(kMbLowRatio + 3 * b)] = rc.mbRatio[b];
            P[(size_t)(kMbLowGain + 3 * b)] = 0.0f;
        }

        // ---- stereo image ----
        double wMid = 100.0 + (rc.widthMid - 100.0) * amt, wHigh = 100.0 + (rc.widthHigh - 100.0) * amt;
        if (o.in.corr[2] > 0.92 && rc.widthHigh >= 100) wHigh += 8.0 * amt;    // a narrow top end opens up
        if (o.in.corr[1] < 0.35) wMid = std::min(wMid, 92.0);                    // already very wide: rein in
        if (o.in.corr[2] < 0.2) wHigh = std::min(wHigh, 95.0);
        if (matchRef)
        {
            // match the reference's side-to-mid balance in the mids and highs
            auto sideRatio = [](const ms::AudioStats& st, int b0, int b1) {
                double s = 0, m = 0;
                for (int b = b0; b <= b1; ++b) { s += std::pow(10.0, st.sideDb[b] / 10.0); m += std::pow(10.0, st.bandDb[b] / 10.0); }
                return 10.0 * std::log10(std::max(1e-12, s) / std::max(1e-12, m));
            };
            const double dMid = sideRatio(j.ref, 13, 23) - sideRatio(o.in, 13, 23);
            const double dHigh = sideRatio(j.ref, 24, 29) - sideRatio(o.in, 24, 29);
            wMid = 100.0 * ms::clampv(std::pow(10.0, dMid / 20.0), 0.75, 1.35);
            wHigh = 100.0 * ms::clampv(std::pow(10.0, dHigh / 20.0), 0.75, 1.35);
        }
        int mono = rc.monoBass;
        if (o.in.corr[0] < 0.7 && mono < 2 && j.genre != 8) mono = 2;
        P[kImgOn] = 1; P[kWidthLow] = 100;
        P[kWidthMid] = (float)std::round(ms::clampv(wMid, 50.0, 150.0)); P[kWidthHigh] = (float)std::round(ms::clampv(wHigh, 50.0, 150.0));
        P[kMonoBass] = (float)mono; P[kPhaseSafe] = 1;

        // ---- colour ----
        P[kAnOn] = (rc.an && amt > 0.05) ? 1.0f : 0.0f;
        P[kAnModel] = (float)rc.anModel; P[kAnDrive] = (float)std::round(rc.anDrive * amt); P[kAnColor] = (float)std::round(rc.anColor * amt);
        P[kSatOn] = (rc.sat && amt > 0.05) ? 1.0f : 0.0f;
        P[kSatType] = (float)rc.satType; P[kSatDrive] = rc.satDrive; P[kSatMix] = (float)std::round(rc.satMix * amt);
        P[kExcAmount] = (float)std::round(rc.exc * amt); P[kExcFreq] = rc.excFreq;
        P[kClipOn] = (clip && amt > 0.05) ? 1.0f : 0.0f;
        P[kClipMode] = 0; P[kClipDrive] = (float)(std::round(clipDrive * amt * 10) / 10); P[kClipCeil] = -0.5f;

        // ---- limiter ----
        P[kLimOn] = 1; P[kLimStyle] = (float)limStyle; P[kLimRelease] = rc.limRelease; P[kLimLink] = 100;
        P[kTruePeak] = 1; P[kCeiling] = (float)ceil; P[kLimGain] = 0;

        // ---- test-master the audio it heard: set compressor thresholds for the intended gain reduction and the
        //      limiter for the exact loudness target ----
        std::unique_ptr<MasterSession> sim(new MasterSession(true));
        sim->prepare(fs, 480);
        auto run = [&](const std::vector<float>& Pv) {
            for (int i = 0; i < kNumParams; ++i) if (isAutoManaged(i) || i == kQuality) sim->set(i, Pv[(size_t)i]);
            sim->set(kEqPhase, 0.0f); sim->set(kMonitor, 0.0f); sim->set(kCompare, 0.0f); sim->set(kOutput, 0.0f);
            sim->reset();
            SimResult r;
            ms::LoudnessFrontEnd lf; lf.prepare(fs);
            ms::GatedStats gs; gs.init();
            ms::TruePeakMeter tp; tp.prepare(64);
            float tpMax = 0;
            std::vector<float> oL(480), oR(480);
            double gSum = 0, mSum[4] = {0, 0, 0, 0}, lSum = 0; int hops = 0;
            size_t sinceHop = 0;
            for (size_t off = 0; off < n; off += 480)
            {
                const int m = (int)std::min<size_t>(480, n - off);
                const float* ins[2] = {L + off, Rr + off};
                float* outs[2] = {oL.data(), oR.data()};
                mpc::ProcessContext ctx;
                ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2; ctx.numFrames = m;
                sim->process(ctx);
                for (int i = 0; i < m; ++i)
                {
                    tp.process(oL[(size_t)i], oR[(size_t)i]);
                    if (lf.process(oL[(size_t)i], oR[(size_t)i]))
                    {
                        if (lf.haveBlock()) gs.addBlock(lf.blockPower());
                        if (lf.haveShortTerm()) gs.addShortTerm(lf.shortTermPower());
                        tpMax = std::max(tpMax, tp.takeHopMax());
                    }
                }
                sinceHop += (size_t)m;
                if (sinceHop >= (size_t)(0.1 * fs))
                {
                    sinceHop = 0;
                    if (off > (size_t)fs)
                    {
                        gSum += sim->aGlueGr_.load(); lSum += sim->aLimGr_.load();
                        r.limMax = std::max(r.limMax, (double)sim->aLimGr_.load());
                        for (int b = 0; b < 4; ++b) mSum[b] += sim->aMbGr_[b].load();
                        ++hops;
                    }
                }
            }
            r.outI = gs.integrated();
            r.tp = 20.0 * std::log10(std::max(1e-9f, std::max(tpMax, tp.takeHopMax())));
            if (hops > 0) { r.glue = gSum / hops; r.lim = lSum / hops; for (int b = 0; b < 4; ++b) r.mb[b] = mSum[b] / hops; }
            return r;
        };
        const float gR = ratios[ms::clampv(rc.ratio, 0, 4)];
        auto adjustComp = [&](const SimResult& r) {
            if (glueOn)
            {
                double t = P[kGlueThr];
                if (r.glue < 0.05) t -= 6.0;
                else t += ms::clampv((r.glue - glueT) / (1.0 - 1.0 / gR), -10.0, 10.0);
                P[kGlueThr] = (float)std::round(ms::clampv(t, -40.0, 0.0) * 10) / 10;
            }
            if (mbOn)
                for (int b = 0; b < 4; ++b)
                {
                    const float rb = std::max(1.1f, P[(size_t)(kMbLowRatio + 3 * b)]);
                    double t = P[(size_t)(kMbLowThr + 3 * b)];
                    if (mbT[b] < 0.05f) { t = 0.0; }
                    else if (r.mb[b] < 0.05) t -= 6.0;
                    else t += ms::clampv((r.mb[b] - mbT[b]) / (1.0 - 1.0 / rb), -10.0, 10.0);
                    P[(size_t)(kMbLowThr + 3 * b)] = (float)std::round(ms::clampv(t, -48.0, 0.0) * 10) / 10;
                }
        };
        SimResult r = run(P);
        adjustComp(r);
        r = run(P);
        adjustComp(r);
        double limG = ms::clampv(T - r.outI, 0.0, 24.0);
        P[kLimGain] = (float)limG;
        for (int it = 0; it < 3; ++it)
        {
            r = run(P);
            const double err = T - r.outI;
            if (std::fabs(err) < 0.1) break;
            limG = ms::clampv(limG + err * (it == 0 ? 1.15 : 1.0), 0.0, 24.0);
            P[kLimGain] = (float)(std::round(limG * 10) / 10);
        }
        r = run(P);

        // ---- results ----
        for (int i = 0; i < kNumParams; ++i) if (isAutoManaged(i)) o.values.push_back({i, P[(size_t)i]});
        char b[256];
        std::string sum;
        std::snprintf(b, sizeof b, "%s  |  heard %.0f s  |  input %.1f LUFS  |  %s%s%s\n",
                      kAutoGenres[j.genre], n / fs, o.in.lufsI, o.tk.bpm > 0 ? "" : "", o.tk.bpm > 0 ? (std::to_string((int)std::lround(o.tk.bpm)) + " BPM").c_str() : "",
                      o.tk.key > 0 ? (std::string(", ") + ms::keyName(o.tk.key)).c_str() : "");
        sum += b;
        std::string eqs = "EQ:";
        if (eq.bassGain != 0) { std::snprintf(b, sizeof b, " bass %+.1f dB,", eq.bassGain); eqs += b; }
        for (int k = 0; k < nb; ++k)
        {
            const double f = eq.bFreq[k];
            if (f >= 1000) std::snprintf(b, sizeof b, " %+.1f dB @ %.1f kHz,", eq.bGain[k], f / 1000.0);
            else std::snprintf(b, sizeof b, " %+.1f dB @ %.0f Hz,", eq.bGain[k], f);
            eqs += b;
        }
        if (eq.airGain != 0) { std::snprintf(b, sizeof b, " air %+.1f dB,", eq.airGain); eqs += b; }
        if (eqs == "EQ:") eqs = "EQ: already balanced, no changes";
        else eqs.pop_back();
        sum += eqs + "\n";
        static const char* monoN[8] = {"off", "60 Hz", "80 Hz", "100 Hz", "120 Hz", "150 Hz", "200 Hz", "250 Hz"};
        std::snprintf(b, sizeof b, "Glue %.1f dB  |  multiband %s  |  width %.0f / %.0f %%  |  mono bass %s\n",
                      r.glue, mbOn ? "on" : "off", P[kWidthMid], P[kWidthHigh], monoN[ms::clampv(mono, 0, 7)]);
        sum += b;
        std::snprintf(b, sizeof b, "Limiter +%.1f dB  ->  %.1f LUFS, %.1f dBTP  (target %.1f LUFS%s%s)",
                      P[kLimGain], r.outI, r.tp, T, j.delivery > 0 ? ", " : "", j.delivery > 0 ? kDeliveries[j.delivery].name : "");
        sum += b;
        if (r.lim > 5.0) sum += "\nHeavy limiting for this target - a lower target will keep more punch.";
        o.summary = sum;
        o.status = 102;
        return o;
    }

    // ---- release recorder: writer thread ----
    void recWriterLoop()
    {
        lowerThreadPriority();
        const double fs = fs_;
        FILE* f = nullptr;
#if defined(_WIN32)
        {
            const int n = MultiByteToWideChar(CP_UTF8, 0, recPath_.c_str(), -1, nullptr, 0);
            std::wstring w((size_t)std::max(0, n), L'\0');
            if (n > 0) MultiByteToWideChar(CP_UTF8, 0, recPath_.c_str(), -1, &w[0], n);
            f = _wfopen(w.c_str(), L"wb+");
        }
#else
        f = std::fopen(recPath_.c_str(), "wb+");
#endif
        auto fail = [&](const char* e) { { std::lock_guard<std::mutex> lk(textMutex_); recErr_ = e; } recState_.store(5); if (f) std::fclose(f); };
        if (!f) { fail("Can't create the file"); return; }
        auto u32 = [](uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); };
        auto u16 = [](uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); };
        uint8_t hdr[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0};
        u16(hdr + 20, 1); u16(hdr + 22, 2); u32(hdr + 24, (uint32_t)std::lround(fs)); u32(hdr + 28, (uint32_t)std::lround(fs) * 6);
        u16(hdr + 32, 6); u16(hdr + 34, 24); hdr[36] = 'd'; hdr[37] = 'a'; hdr[38] = 't'; hdr[39] = 'a';
        std::fwrite(hdr, 1, 44, f);
        const float silence = 0.000316f;                   // -70 dBFS: below this counts as silence once recording
        const float onset = 0.00316f;                      // -50 dBFS: recording starts at the first sound above this
        std::vector<uint8_t> pend;                         // quiet frames held back until sound returns (trailing silence is trimmed)
        std::vector<uint8_t> out;
        long long written = 0, quietRun = 0;
        bool started = false;
        auto put24 = [](std::vector<uint8_t>& v, float x) {
            const int32_t s = (int32_t)std::lround(ms::clampv(x, -1.0f, 1.0f) * 8388607.0f);
            v.push_back((uint8_t)s); v.push_back((uint8_t)(s >> 8)); v.push_back((uint8_t)(s >> 16));
        };
        for (;;)
        {
            const int st = recState_.load();
            const size_t w = recW_.load(std::memory_order_acquire);
            size_t r = recR_.load(std::memory_order_relaxed);
            out.clear();
            for (; r < w; ++r)
            {
                const size_t k = (r % (size_t)kRecRing) * 2;
                const float l = recRing_[k], rr = recRing_[k + 1];
                const bool loud = std::fabs(l) > silence || std::fabs(rr) > silence;
                if (!started) { if (std::fabs(l) < onset && std::fabs(rr) < onset) continue; started = true; recState_.store(2); }
                if (loud) { out.insert(out.end(), pend.begin(), pend.end()); pend.clear(); quietRun = 0; put24(out, l); put24(out, rr); }
                else { put24(pend, l); put24(pend, rr); ++quietRun; }
            }
            recR_.store(r, std::memory_order_release);
            if (!out.empty())
            {
                if (std::fwrite(out.data(), 1, out.size(), f) != out.size()) { fail("Disk full or not writable"); return; }
                written += (long long)(out.size() / 6);
            }
            recFrames_.store(written);
            if (recOverflow_.load()) { fail("Computer too busy - recording stopped"); return; }
            if (started && quietRun > (long long)(4.0 * fs)) recState_.store(3);      // 4 s of silence: the song ended
            if (st == 3 || recState_.load() == 3)
            {
                if (recW_.load() != recR_.load()) continue;                           // drain what is left
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        // keep 0.5 s of the tail (reverb), then fix the header
        const size_t keep = std::min(pend.size(), (size_t)(0.5 * fs) * 6);
        if (keep) { std::fwrite(pend.data(), 1, keep, f); written += (long long)(keep / 6); }
        const uint32_t dataBytes = (uint32_t)(written * 6);
        u32(hdr + 4, 36 + dataBytes); u32(hdr + 40, dataBytes);
        std::fseek(f, 0, SEEK_SET); std::fwrite(hdr, 1, 44, f);
        std::fclose(f);
        recFrames_.store(written);
        if (written == 0) { std::lock_guard<std::mutex> lk(textMutex_); recErr_ = "Nothing was recorded (no sound)"; recState_.store(5); return; }
        { std::lock_guard<std::mutex> lk(textMutex_); recDone_ = recPath_; }
        recState_.store(4);
    }

    // ---- parameter / program helpers ----
    static const char* strdup_(const char* s) { return s; }   // Param copies ids and names into std::string
    void meter(const char* id, const char* name, float lo, float hi, const char* unit)
    {
        mpc::Param p = mpc::floatParam(id, name, lo, hi, lo, unit, 1);
        if (std::string(id) == "m_corr") { p.def = 0.0f; p.decimals = 2; }
        if (std::string(id) == "m_to_target") p.def = 0.0f;
        p.automatable = false;
        addParam(p);
    }

    void addPrograms()
    {
        std::vector<float> base((size_t)kNumControls);
        for (int i = 0; i < kNumControls; ++i) base[(size_t)i] = param(i).def;
        auto prog = [&](const char* name, std::initializer_list<std::pair<int, float>> v) {
            std::vector<float> p = base;
            for (auto& kv : v) p[(size_t)kv.first] = kv.second;
            addProgram(name, p);
        };
        // Program 0 is also what an MPC Sample uses for every parameter that is not on its 6 knobs:
        // every module its knobs touch is switched on but neutral.
        prog("Master Init", {{kGlueOn, 1}, {kAnOn, 1}, {kImgOn, 1}, {kLimOn, 1}, {kCeiling, -1.0f}});
        prog("Streaming -14", {{kHpSlope, 3}, {kHpFreq, 25}, {kAirGain, 1.0f}, {kAirFreq, 14000},
            {kAnOn, 1}, {kAnModel, 1}, {kAnDrive, 30}, {kAnColor, 40},
            {kGlueOn, 1}, {kGlueThr, -14}, {kGlueRatio, 1}, {kGlueAtt, 5}, {kGlueRel, 4}, {kGlueMakeup, 1.0f},
            {kImgOn, 1}, {kWidthMid, 110}, {kWidthHigh, 115}, {kMonoBass, 3},
            {kLimOn, 1}, {kLimGain, 4}, {kCeiling, -1.0f}, {kLimStyle, 0}, {kLimRelease, 120}, {kTarget, 0}});
        prog("Loud Club", {{kHpSlope, 3}, {kHpFreq, 28},
            {kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 3}, {kGlueAtt, 3}, {kGlueRel, 4}, {kGlueMakeup, 2},
            {kMbOn, 1}, {kMbLowThr, -20}, {kMbLowRatio, 2.5f}, {kMbLmThr, -22}, {kMbLmRatio, 1.8f}, {kMbHmThr, -24}, {kMbHmRatio, 2}, {kMbHighThr, -26}, {kMbHighRatio, 2},
            {kImgOn, 1}, {kMonoBass, 4},
            {kSatOn, 1}, {kSatType, 0}, {kSatDrive, 4}, {kSatMix, 40},
            {kClipOn, 1}, {kClipMode, 0}, {kClipDrive, 2}, {kClipCeil, -0.3f},
            {kLimOn, 1}, {kLimGain, 6}, {kCeiling, -0.3f}, {kLimStyle, 2}, {kLimRelease, 60}, {kTarget, 3}});
        prog("Gentle Glue", {{kGlueOn, 1}, {kGlueThr, -18}, {kGlueRatio, 0}, {kGlueAtt, 5}, {kGlueRel, 4}, {kGlueMakeup, 1.5f}, {kGlueMix, 70},
            {kLimOn, 1}, {kLimGain, 2}, {kCeiling, -1.0f}});
        prog("Wide & Air", {{kAirGain, 2}, {kAirFreq, 12000},
            {kImgOn, 1}, {kWidthMid, 120}, {kWidthHigh, 135}, {kMonoBass, 3}, {kPhaseSafe, 1},
            {kExcAmount, 25}, {kExcFreq, 6000}, {kExcColor, 0},
            {kLimOn, 1}, {kLimGain, 3}, {kCeiling, -1.0f}});
        prog("Vintage Tape", {{kTilt, -0.5f}, {kAnOn, 1}, {kAnModel, 1}, {kAnDrive, 60}, {kAnColor, 70},
            {kSatOn, 1}, {kSatType, 0}, {kSatDrive, 6}, {kSatMix, 50},
            {kGlueOn, 1}, {kGlueThr, -12}, {kGlueRatio, 1}, {kGlueAtt, 5}, {kGlueRel, 2},
            {kLimOn, 1}, {kLimGain, 3}, {kLimStyle, 1}, {kCeiling, -1.0f}});
        prog("Hip-Hop Punch", {{kBassGain, 1.5f}, {kBassFreq, 70},
            {kGlueOn, 1}, {kGlueThr, -12}, {kGlueRatio, 3}, {kGlueAtt, 5}, {kGlueRel, 1}, {kGlueMakeup, 1},
            {kMbOn, 1}, {kMbLowThr, -18}, {kMbLowRatio, 2},
            {kImgOn, 1}, {kMonoBass, 5},
            {kClipOn, 1}, {kClipMode, 0}, {kClipDrive, 3}, {kClipCeil, -0.5f},
            {kLimOn, 1}, {kLimGain, 5}, {kCeiling, -0.8f}, {kLimStyle, 1}, {kTarget, 2}});
        prog("Broadcast -23", {{kGlueOn, 1}, {kGlueThr, -20}, {kGlueRatio, 1}, {kGlueRel, 4},
            {kLimOn, 1}, {kLimGain, 0}, {kCeiling, -1.0f}, {kTarget, 4}});
        // ---- 1.3: full-chain genre masters (starting points: set Lim Gain by ear or with the Auto Master) ----
        prog("Pop Shine", {{kHpSlope, 3}, {kHpFreq, 28}, {kB2Freq, 300}, {kB2Gain, -1.5f}, {kB2Q, 1.0f}, {kB3Freq, 3500}, {kB3Gain, 1.0f}, {kB3Q, 0.8f},
            {kAirGain, 2.0f}, {kAirFreq, 12000},
            {kAnOn, 1}, {kAnModel, 0}, {kAnDrive, 20}, {kAnColor, 30},
            {kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 1}, {kGlueAtt, 4}, {kGlueRel, 4},
            {kMbOn, 1}, {kMbLowThr, -20}, {kMbLmThr, -22}, {kMbHmThr, -24}, {kMbHmRatio, 2.5f}, {kMbHighThr, -26},
            {kImgOn, 1}, {kWidthMid, 105}, {kWidthHigh, 118}, {kMonoBass, 3},
            {kExcAmount, 12}, {kExcFreq, 7000}, {kClipOn, 1}, {kClipDrive, 1.5f}, {kClipCeil, -0.5f},
            {kLimOn, 1}, {kLimGain, 6}, {kCeiling, -1.0f}, {kLimStyle, 2}, {kLimRelease, 100}, {kTarget, 0}});
        prog("R&B Silk", {{kHpSlope, 3}, {kHpFreq, 22}, {kBassGain, 1.5f}, {kBassFreq, 80}, {kB2Freq, 350}, {kB2Gain, -1.0f}, {kB2Q, 0.9f},
            {kAirGain, 1.5f}, {kAirFreq, 14000},
            {kAnOn, 1}, {kAnModel, 1}, {kAnDrive, 35}, {kAnColor, 50},
            {kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 1}, {kGlueAtt, 5}, {kGlueRel, 4}, {kGlueMix, 80},
            {kSatOn, 1}, {kSatType, 0}, {kSatDrive, 3}, {kSatMix, 20},
            {kImgOn, 1}, {kWidthMid, 105}, {kWidthHigh, 110}, {kMonoBass, 3},
            {kLimOn, 1}, {kLimGain, 5}, {kCeiling, -1.0f}, {kLimStyle, 2}, {kLimRelease, 120}, {kTarget, 0}});
        prog("Trap Heavy", {{kHpSlope, 3}, {kHpFreq, 18}, {kBassGain, 2.5f}, {kBassFreq, 60}, {kB2Freq, 300}, {kB2Gain, -2.0f}, {kB2Q, 1.2f},
            {kAirGain, 1.5f}, {kAirFreq, 12000},
            {kGlueOn, 1}, {kGlueThr, -14}, {kGlueRatio, 2}, {kGlueAtt, 5}, {kGlueRel, 4},
            {kMbOn, 1}, {kMbX1, 100}, {kMbLowThr, -18}, {kMbLowRatio, 2.5f}, {kMbLmThr, -22}, {kMbHmThr, -24}, {kMbHighThr, -26},
            {kImgOn, 1}, {kWidthHigh, 115}, {kMonoBass, 4},
            {kSatOn, 1}, {kSatType, 0}, {kSatDrive, 3}, {kSatMix, 20}, {kExcAmount, 10}, {kExcFreq, 7000},
            {kClipOn, 1}, {kClipMode, 0}, {kClipDrive, 3}, {kClipCeil, -0.5f},
            {kLimOn, 1}, {kLimGain, 7}, {kCeiling, -1.0f}, {kLimStyle, 1}, {kLimRelease, 60}, {kTarget, 2}});
        prog("Boom Bap Dust", {{kHpSlope, 3}, {kHpFreq, 30}, {kBassGain, 1.5f}, {kBassFreq, 90}, {kB4Freq, 9000}, {kB4Gain, -1.5f}, {kB4Q, 0.7f},
            {kAnOn, 1}, {kAnModel, 1}, {kAnDrive, 55}, {kAnColor, 60},
            {kGlueOn, 1}, {kGlueThr, -14}, {kGlueRatio, 2}, {kGlueAtt, 5}, {kGlueRel, 2},
            {kSatOn, 1}, {kSatType, 0}, {kSatDrive, 6}, {kSatMix, 35},
            {kImgOn, 1}, {kWidthHigh, 95}, {kMonoBass, 4},
            {kClipOn, 1}, {kClipDrive, 2}, {kClipCeil, -0.5f},
            {kLimOn, 1}, {kLimGain, 5}, {kCeiling, -1.0f}, {kLimStyle, 1}, {kTarget, 2}});
        prog("EDM Festival", {{kHpSlope, 3}, {kHpFreq, 25}, {kBassGain, 2.0f}, {kBassFreq, 70}, {kB2Freq, 400}, {kB2Gain, -1.5f}, {kB2Q, 0.8f},
            {kAirGain, 2.5f}, {kAirFreq, 11000},
            {kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 2}, {kGlueAtt, 4}, {kGlueRel, 4},
            {kMbOn, 1}, {kMbLowThr, -18}, {kMbLowRatio, 2}, {kMbLmThr, -22}, {kMbHmThr, -22}, {kMbHighThr, -24},
            {kImgOn, 1}, {kWidthMid, 108}, {kWidthHigh, 125}, {kMonoBass, 4},
            {kExcAmount, 12}, {kExcFreq, 8000}, {kClipOn, 1}, {kClipDrive, 3}, {kClipCeil, -0.3f},
            {kLimOn, 1}, {kLimGain, 8}, {kCeiling, -0.5f}, {kLimStyle, 3}, {kLimRelease, 50}, {kTarget, 3}});
        prog("House Groove", {{kHpSlope, 3}, {kHpFreq, 25}, {kBassGain, 1.5f}, {kBassFreq, 80}, {kAirGain, 1.5f}, {kAirFreq, 12000},
            {kAnOn, 1}, {kAnModel, 0}, {kAnDrive, 20}, {kAnColor, 20},
            {kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 1}, {kGlueAtt, 5}, {kGlueRel, 4},
            {kMbOn, 1}, {kMbLowThr, -20}, {kMbLmThr, -22}, {kMbHmThr, -24}, {kMbHighThr, -26},
            {kImgOn, 1}, {kWidthMid, 105}, {kWidthHigh, 115}, {kMonoBass, 3},
            {kExcAmount, 8}, {kClipOn, 1}, {kClipDrive, 2}, {kClipCeil, -0.5f},
            {kLimOn, 1}, {kLimGain, 6}, {kCeiling, -0.8f}, {kLimStyle, 2}, {kLimRelease, 70}, {kTarget, 2}});
        prog("Rock Power", {{kHpSlope, 3}, {kHpFreq, 30}, {kB1Freq, 120}, {kB1Gain, 1.0f}, {kB2Freq, 400}, {kB2Gain, -1.0f}, {kB3Freq, 2500}, {kB3Gain, 1.5f}, {kB3Q, 0.8f},
            {kAnOn, 1}, {kAnModel, 3}, {kAnDrive, 30}, {kAnColor, 40},
            {kGlueOn, 1}, {kGlueThr, -14}, {kGlueRatio, 2}, {kGlueAtt, 4}, {kGlueRel, 4},
            {kMbOn, 1}, {kMbLowThr, -20}, {kMbLmThr, -20}, {kMbHmThr, -22}, {kMbHighThr, -26},
            {kSatOn, 1}, {kSatType, 1}, {kSatDrive, 4}, {kSatMix, 25},
            {kImgOn, 1}, {kWidthHigh, 105}, {kMonoBass, 2},
            {kClipOn, 1}, {kClipDrive, 1.5f}, {kClipCeil, -0.5f},
            {kLimOn, 1}, {kLimGain, 6}, {kCeiling, -1.0f}, {kLimStyle, 1}, {kTarget, 2}});
        prog("Acoustic Natural", {{kHpSlope, 3}, {kHpFreq, 22}, {kB2Freq, 250}, {kB2Gain, -1.0f}, {kB2Q, 0.8f}, {kAirGain, 1.0f}, {kAirFreq, 14000},
            {kAnOn, 1}, {kAnModel, 2}, {kAnDrive, 15}, {kAnColor, 20},
            {kGlueOn, 1}, {kGlueThr, -20}, {kGlueRatio, 0}, {kGlueAtt, 5}, {kGlueRel, 4}, {kGlueMix, 70},
            {kImgOn, 1}, {kMonoBass, 1},
            {kLimOn, 1}, {kLimGain, 3}, {kCeiling, -1.0f}, {kLimStyle, 0}, {kLimRelease, 150}, {kTarget, 1}});
        prog("Jazz Open", {{kHpSlope, 2}, {kHpFreq, 20}, {kAirGain, 0.8f}, {kAirFreq, 15000},
            {kAnOn, 1}, {kAnModel, 2}, {kAnDrive, 10}, {kAnColor, 20},
            {kGlueOn, 1}, {kGlueThr, -22}, {kGlueRatio, 0}, {kGlueAtt, 5}, {kGlueRel, 4}, {kGlueMix, 60},
            {kImgOn, 1}, {kMonoBass, 0},
            {kLimOn, 1}, {kLimGain, 2}, {kCeiling, -1.0f}, {kLimStyle, 0}, {kLimRelease, 200}, {kTarget, 1}});
        prog("Lo-Fi Warm", {{kHpSlope, 3}, {kHpFreq, 30}, {kLpSlope, 2}, {kLpFreq, 14000}, {kBassGain, 1.0f}, {kTilt, -1.0f},
            {kAnOn, 1}, {kAnModel, 1}, {kAnDrive, 60}, {kAnColor, 70},
            {kSatOn, 1}, {kSatType, 0}, {kSatDrive, 8}, {kSatMix, 45},
            {kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 1}, {kGlueAtt, 5}, {kGlueRel, 2},
            {kImgOn, 1}, {kWidthMid, 90}, {kWidthHigh, 90}, {kMonoBass, 3},
            {kLimOn, 1}, {kLimGain, 4}, {kCeiling, -1.0f}, {kLimStyle, 1}, {kTarget, 0}});
        prog("Afrobeats Bounce", {{kHpSlope, 3}, {kHpFreq, 25}, {kBassGain, 2.0f}, {kBassFreq, 75}, {kB3Freq, 3000}, {kB3Gain, 1.0f}, {kB3Q, 0.8f},
            {kAirGain, 1.5f}, {kAirFreq, 12000},
            {kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 1}, {kGlueAtt, 5}, {kGlueRel, 4},
            {kMbOn, 1}, {kMbLowThr, -20}, {kMbLmThr, -22}, {kMbHmThr, -24}, {kMbHighThr, -26},
            {kImgOn, 1}, {kWidthMid, 105}, {kWidthHigh, 112}, {kMonoBass, 3},
            {kExcAmount, 8}, {kClipOn, 1}, {kClipDrive, 2}, {kClipCeil, -0.5f},
            {kLimOn, 1}, {kLimGain, 6}, {kCeiling, -1.0f}, {kLimStyle, 2}, {kLimRelease, 80}, {kTarget, 2}});
        prog("Drum & Bass", {{kHpSlope, 3}, {kHpFreq, 25}, {kBassGain, 1.5f}, {kBassFreq, 60}, {kB2Freq, 300}, {kB2Gain, -1.5f}, {kAirGain, 2.0f},
            {kGlueOn, 1}, {kGlueThr, -16}, {kGlueRatio, 2}, {kGlueAtt, 3}, {kGlueRel, 4},
            {kMbOn, 1}, {kMbLowThr, -18}, {kMbLowRatio, 2.5f}, {kMbLmThr, -22}, {kMbHmThr, -22}, {kMbHighThr, -24},
            {kImgOn, 1}, {kWidthHigh, 118}, {kMonoBass, 4},
            {kClipOn, 1}, {kClipDrive, 3}, {kClipCeil, -0.3f},
            {kLimOn, 1}, {kLimGain, 7}, {kCeiling, -0.5f}, {kLimStyle, 3}, {kLimRelease, 40}, {kTarget, 3}});
        prog("Podcast Voice", {{kHpSlope, 3}, {kHpFreq, 70}, {kB2Freq, 300}, {kB2Gain, -2.0f}, {kB2Q, 1.0f}, {kB3Freq, 3000}, {kB3Gain, 1.5f}, {kB3Q, 0.9f},
            {kGlueOn, 1}, {kGlueThr, -22}, {kGlueRatio, 2}, {kGlueAtt, 4}, {kGlueRel, 4},
            {kMbOn, 1}, {kMbX3, 6000}, {kMbHighThr, -30}, {kMbHighRatio, 3},
            {kImgOn, 1}, {kWidthMid, 80}, {kWidthHigh, 80}, {kMonoBass, 6},
            {kLimOn, 1}, {kLimGain, 6}, {kCeiling, -1.0f}, {kLimStyle, 0}, {kTarget, 1}});
        prog("Cinematic Wide", {{kHpSlope, 2}, {kHpFreq, 20}, {kAirGain, 1.5f}, {kAirFreq, 14000}, {kBassGain, 1.0f}, {kBassFreq, 60},
            {kAnOn, 1}, {kAnModel, 2}, {kAnDrive, 15}, {kAnColor, 25},
            {kGlueOn, 1}, {kGlueThr, -20}, {kGlueRatio, 0}, {kGlueAtt, 5}, {kGlueRel, 4}, {kGlueMix, 70},
            {kImgOn, 1}, {kWidthMid, 112}, {kWidthHigh, 125}, {kMonoBass, 2},
            {kLimOn, 1}, {kLimGain, 3}, {kCeiling, -1.0f}, {kLimStyle, 0}, {kLimRelease, 200}, {kTarget, 1}});
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Master Session";
        info.vendor       = "GC Master Session";
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);
        info.version      = 1300;
        info.isInstrument = false;
        info.numInputs    = 2;
        info.numOutputs   = 2;
        info.tailSamples  = 1;
        info.latencySamples = 618;
        return info;
    }
    static constexpr char kUid[5] = "G1B6";
    static constexpr int kSpecRing = 65536;

    // ---- state ----
    double fs_ = 44100;
    ms::EqSettings eqTarget_;
    ms::NaturalEq eqNat_;
    ms::LinearDesigner designer_;
    ms::PartitionedConvolver conv_;
    ms::LinearFilterSet slots_[kSlots];
    std::atomic<int> pending_{-1}, busyMask_{1};
    int convCur_ = 0, convNext_ = -1, lastPublished_ = 0;
    ms::EqSettings lastDesigned_;
    int lastLinTaps_ = 0;

    ms::Oversampler anOs_[2], colOs_[2];
    ms::AnalogStage analog_;
    ms::GlueComp glue_;
    ms::Multiband mb_;
    ms::Imager img_;
    ms::Saturator sat_[2];
    ms::Exciter exc_[2];
    ms::Clipper clip_;
    ms::TruePeakLimiter lim_, safe_;
    ms::BandLimit band_;
    ms::DelayBuf anDelay_[2], colDelay_[2], dry_[2], tpDelay_[2];
    ms::Smooth inGain_, outGain_, anMix_, colMix_, eqMix_, matchGain_, tpMix_, byp_;
    std::atomic<bool> hostBypass_{false};
    int lastQuality_ = -1, lastPhase_ = -1, latency_ = -1;
    bool firstBlock_ = true;

    // metering (audio side)
    ms::LoudnessFrontEnd outLoud_, inLoud_;
    ms::TruePeakMeter tpm_;
    double sLR_ = 0, sLL_ = 0, sRR_ = 0, corrC_ = 0.9999, rmsL_ = 0, rmsR_ = 0, rmsC_ = 0.9999;
    float pkL_ = 0, pkR_ = 0;
    float hopGlueGr_ = 0, hopClipGr_ = 0, hopLimGr_ = 0, hopMbGr_[4] = {0, 0, 0, 0};
    double matchDb_ = 0, matchTarget_ = 1.0;
    std::vector<float> specRing_;
    std::atomic<int> specWrite_{0};
    ms::SpscQueue blockQ_, stQ_, tpQ_;
    std::atomic<float> aMom_{-200}, aSt_{-200}, aCorr_{0}, aOutL_{-100}, aOutR_{-100}, aRmsL_{-100}, aRmsR_{-100};
    std::atomic<float> aGlueGr_{0}, aClipGr_{0}, aLimGr_{0}, aMbGr_[4] = {{0}, {0}, {0}, {0}};

    // metering (worker side)
    ms::GatedStats stats_;
    ms::SpectrumAnalyser spec_;
    std::vector<float> tpHist_;
    int tpHead_ = 0;
    float tpMax_ = 0;
    bool lastReset_ = false, forcePublish_ = true;

    // worker control
    std::thread worker_;
    std::atomic<bool> stop_{false}, pauseReq_{false}, paused_{false}, prepared_{false};
    // help / presets / loading page
    std::atomic<int> lastMoved_{0};
    std::atomic<long> moves_{0};
    std::atomic<int> loMoved_{1 << 30}, hiMoved_{-1};
    long lastMoves_ = 0;
    int seenPreset_[kNumPresetParams] = {0, 0, 0, 0, 0, 0, 0};
    std::chrono::steady_clock::time_point born_ = std::chrono::steady_clock::now();
    static thread_local bool tWorker;
    int seenDelivery_ = 0;
    bool sim_ = false;

    // Auto Master
    std::vector<float> capL_, capR_;
    size_t capFrames_ = 0;
    std::atomic<int> capState_{0};               // 0 idle, 1 capturing, 2 full
    std::atomic<size_t> capPos_{0};
    int autoPhase_ = 0, autoMode_ = 0;           // phase: 0 idle 1 listening 2 working; mode: 0 master, 1 detect only
    std::thread autoThread_;
    std::atomic<bool> autoReady_{false};
    std::vector<std::pair<int, float>> autoResult_, autoUndo_;
    std::atomic<int> autoGen_{0};
    mutable std::mutex textMutex_;
    std::string autoSummary_;
    ms::TempoKey detTk_;
    ms::AudioStats lastStats_;

    // reference tracks
    std::atomic<ms::RefTrack*> refTrk_[kRefSlots];
    mutable std::mutex refMutex_;
    std::string refPath_[kRefSlots], refName_[kRefSlots], refErr_[kRefSlots];
    int refState_[kRefSlots] = {};
    bool refWanted_[kRefSlots] = {};
    ms::TempoKey refTk_[kRefSlots];
    std::deque<std::pair<int, std::string>> refJobs_;
    std::vector<std::pair<ms::RefTrack*, std::chrono::steady_clock::time_point>> refGrave_;
    std::thread refThread_;
    bool refLoaderRunning_ = false;
    std::atomic<bool> refStop_{false};
    std::atomic<float> refGainDb_{0.0f};
    bool refFolderMode_ = false;
    std::string refFolder_;
    // reference playback (audio thread)
    ms::RefTrack* refCur_ = nullptr;
    size_t refPos_ = 0, refStartFrame_ = 0;
    float refStartSeen_ = -1.0f;
    double refListenT_ = 0, refGainT_ = 0;
    ms::Smooth refX_, refG_;

    // release recorder
    static constexpr int kRecRing = 1 << 18;     // 5.4 s at 48 kHz
    std::vector<float> recRing_;
    std::atomic<size_t> recW_{0}, recR_{0};
    std::atomic<int> recState_{0};
    std::atomic<bool> recOverflow_{false};
    std::atomic<long long> recFrames_{0};
    std::string recPath_, recErr_, recDone_;
    std::thread recThread_;

    // user presets
    std::string userFolder_, pluginDir_;
    std::atomic<bool> userExists_[8] = {{false}, {false}, {false}, {false}, {false}, {false}, {false}, {false}};
    int userScanTick_ = 0;
};

thread_local bool MasterSession::tWorker = false;

#ifndef MS_NO_VST2_ENTRY          // the VST3 build wraps the same class and defines its own entry point
MPC_PLUGIN_ENTRY(MasterSession)
#endif
