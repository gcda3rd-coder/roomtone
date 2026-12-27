#include "AudioAnalysis.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>

namespace roomtone {

namespace {
const char* const kNames[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

// Krumhansl-Kessler key profiles (major, minor), from C
constexpr std::array<double, 12> kMajor { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
constexpr std::array<double, 12> kMinor { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

double correlate (const std::array<double, 12>& chroma, const std::array<double, 12>& profile, int root)
{
    double mc = 0, mp = 0;
    for (int i = 0; i < 12; ++i) { mc += chroma[(size_t) i]; mp += profile[(size_t) i]; }
    mc /= 12; mp /= 12;
    double num = 0, dc = 0, dp = 0;
    for (int i = 0; i < 12; ++i)
    {
        const double c = chroma[(size_t) ((i + root) % 12)] - mc, p = profile[(size_t) i] - mp;
        num += c * p; dc += c * c; dp += p * p;
    }
    return num / std::sqrt (dc * dp + 1e-12);
}

// a sustained sound's pitch: the first strong autocorrelation peak (60 Hz .. 2 kHz)
double pitchHz (const std::vector<float>& m, double sr, int from, int len)
{
    if (from + len * 2 >= (int) m.size()) return 0;
    double best = 0; int lag = 0;
    double e0 = 0;
    for (int i = 0; i < len; ++i) e0 += m[(size_t) (from + i)] * m[(size_t) (from + i)];
    if (e0 < 1e-6) return 0;
    for (int l = (int) (sr / 2000); l < (int) (sr / 60); ++l)
    {
        double c = 0, e1 = 0;
        for (int i = 0; i < len; ++i)
        {
            const double a = m[(size_t) (from + i)], b = m[(size_t) (from + i + l)];
            c += a * b; e1 += b * b;
        }
        const double r = c / std::sqrt (e0 * e1 + 1e-20);
        if (r > best + 1e-9) { best = r; lag = l; }
        if (best > 0.9 && r < best - 0.25) break;   // past the first strong peak: that's the fundamental
    }
    return best > 0.75 && lag > 0 ? sr / lag : 0.0;
}
} // namespace

std::string keyName (int root, bool minor)
{
    if (root < 0) return {};
    return std::string (kNames[((root % 12) + 12) % 12]) + (minor ? " minor" : " major");
}

std::string noteName (int n)
{
    if (n < 0) return {};
    return std::string (kNames[n % 12]) + std::to_string (n / 12 - 1);
}

std::string transposedName (const SampleAnalysis& a, int semis)
{
    if (a.note >= 0) return noteName (juce::jlimit (0, 127, a.note + semis));
    if (a.keyRoot < 0) return {};
    const int r = ((a.keyRoot + semis) % 12 + 12) % 12;
    auto s = keyName (r, a.minor);
    if (a.orRelative) s += " / " + keyName (a.minor ? (r + 3) % 12 : (r + 9) % 12, ! a.minor);
    return s;
}

SampleAnalysis analyseSample (const std::string& file)
{
    SampleAnalysis out;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (file)));
    if (! r || r->lengthInSamples < 64) return out;
    const double sr = r->sampleRate;
    const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (sr * 300));
    out.seconds = n / sr;
    juce::AudioBuffer<float> b ((int) r->numChannels, n);
    r->read (&b, 0, n, 0, true, true);
    std::vector<float> m ((size_t) n, 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i) m[(size_t) i] += b.getSample (c, i) / (float) b.getNumChannels();

    // tempo: only worth asking about for something at least ~2 seconds long. The beat: how the onsets (jumps in
    // level) repeat; a loop is usually a whole number of bars, so tempos that make it 4, 8, 16... beats long win ties
    if (out.seconds >= 1.8)
    {
        const int hop = 512;
        std::vector<float> db, env;
        for (int i = 0; i + hop <= n; i += hop)
        {
            double e = 0;
            for (int k = 0; k < hop; ++k) e += m[(size_t) (i + k)] * m[(size_t) (i + k)];
            db.push_back ((float) (10 * std::log10 (e / hop + 1e-10)));
        }
        // an onset: the level rises well above the loudest of the 50 ms before (so wobble in a held sound isn't one)
        float top = 0;
        for (size_t i = 0; i < db.size(); ++i)
        {
            float before = -200;
            for (size_t k = i >= 5 ? i - 5 : 0; k < i; ++k) before = std::max (before, db[k]);
            env.push_back (i ? std::max (0.0f, db[i] - before) : 0.0f);
            top = std::max (top, env.back());
        }
        for (auto& v : env) if (v < top * 0.3f) v = 0;
        const double fps = sr / hop;
        auto ac = [&] (double bpm) {   // how strongly the onsets repeat every beat (and every 2 beats), 0..1
            double num = 0, den = 1e-9;
            for (double mult : { 1.0, 2.0, 4.0 })
            {
                const double lag = fps * 60.0 / bpm * mult;
                const int l0 = (int) lag; const double fr = lag - l0;
                for (size_t i = 0; i + (size_t) l0 + 1 < env.size(); ++i)
                {
                    const double other = env[i + (size_t) l0] * (1 - fr) + env[i + (size_t) l0 + 1] * fr;
                    num += env[i] * other;
                }
            }
            for (auto v : env) den += 3.0 * v * v;
            return num / den;
        };
        double best = 0, bestScore = -1;
        for (int beats = 2; beats <= 64; ++beats)
        {
            const double bpm = beats * 60.0 / out.seconds;
            if (bpm < 60 || bpm > 190) continue;
            const double score = ac (bpm) * (beats % 4 == 0 ? 1.15 : beats % 2 == 0 ? 1.0 : 0.8) - std::abs (bpm - 110) / 4000;
            if (score > bestScore) { bestScore = score; best = bpm; }
        }
        // a free tempo (not a whole number of beats): the strongest repeat between 60 and 190 BPM
        double freeBest = 0, freeScore = -1;
        for (double bpm = 60; bpm <= 190; bpm += 0.5)
            if (const double a = ac (bpm); a > freeScore) { freeScore = a; freeBest = bpm; }
        if (bestScore > 0.12 && bestScore >= freeScore * 0.6)
        {
            out.bpm = std::round (best * 100) / 100;
            out.beats = std::round (out.seconds * out.bpm / 60.0 * 100) / 100;
            out.loop = true;
        }
        else if (freeScore > 0.35)
        {
            out.bpm = freeBest;
            out.beats = std::round (out.seconds * out.bpm / 60.0 * 100) / 100;
        }
    }

    // key or note: a chroma profile from the spectrum (notes C1..C8), weighted by loudness
    constexpr int order = 13, size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) size), buf ((size_t) size * 2);
    for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2 * juce::MathConstants<float>::pi * i / (size - 1));
    std::array<double, 12> chroma {};
    int frames = 0;
    for (int at = 0; at + size <= n; at += size / 2)
    {
        double e = 0;
        for (int i = 0; i < size; ++i) { const float v = m[(size_t) (at + i)]; buf[(size_t) i] = v * win[(size_t) i]; e += v * v; }
        if (e / size < 1e-7) continue;   // silence
        std::fill (buf.begin() + size, buf.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int note = 24; note <= 108; ++note)
        {
            const double hz = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            const int bin = (int) std::round (hz * size / sr);
            if (bin < 2 || bin >= size / 2 - 1) continue;
            const double mag = std::max ({ buf[(size_t) bin - 1], buf[(size_t) bin], buf[(size_t) bin + 1] });
            chroma[(size_t) (note % 12)] += std::log1p (mag) * (note < 52 ? 2.0 : note < 64 ? 1.3 : 1.0);   // the bass says most about the key
        }
        ++frames;
    }
    // a one-shot (short, one sound): its note, if it has a clear pitch
    if (out.seconds < 2.5 && ! out.loop)
    {
        int peakAt = 0; float peak = 0;
        for (int i = 0; i < n; ++i) if (std::abs (m[(size_t) i]) > peak) { peak = std::abs (m[(size_t) i]); peakAt = i; }
        const int from = juce::jmin (n - 1, peakAt + (int) (0.04 * sr)), len = (int) (0.05 * sr);
        const double hz = pitchHz (m, sr, from, len);
        if (hz > 0) out.note = juce::jlimit (0, 127, (int) std::round (69 + 12 * std::log2 (hz / 440.0)));
        return out;
    }
    if (frames >= 2)
    {
        double best = -2; int root = -1; bool minor = false;
        for (int k = 0; k < 12; ++k)
        {
            const double ma = correlate (chroma, kMajor, k), mi = correlate (chroma, kMinor, k);
            if (ma > best) { best = ma; root = k; minor = false; }
            if (mi > best) { best = mi; root = k; minor = true; }
        }
        if (best > 0.5)   // only a clear match counts
        {
            out.keyRoot = root; out.minor = minor;
            const double rel = minor ? correlate (chroma, kMajor, (root + 3) % 12) : correlate (chroma, kMinor, (root + 9) % 12);
            out.orRelative = rel > best - 0.12;
        }
    }
    return out;
}

} // namespace roomtone
