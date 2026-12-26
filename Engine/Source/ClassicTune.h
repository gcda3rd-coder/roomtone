// Classic and Natural pitch correction for AutoPitch, written from long-expired, published methods:
//  - pitch detection: autocorrelation kept up to date one sample at a time with running sums, so the cost per
//    sample is a few operations per lag (US patent 5,973,252, Hildebrand, filed 1998, expired), on a decimated
//    signal, taking the shortest strongly-correlated lag (no octave-down errors);
//  - Classic sound: the voice is resampled at the corrected rate and the read point jumps by whole pitch periods
//    to stay in time (Lent, Computer Music Journal 1989; as in the same patent), so its tone moves with the pitch;
//  - Natural sound: pitch-synchronous grains (two periods long, Hann-windowed) re-spaced at the new period, so
//    the voice keeps its own tone (the IVL/Lent "window and replicate" method, 1990s patents, expired).
// The correction (in semitones) glides to the target with the retune-speed time constant: 0 ms snaps (the
// hard-tuned effect), slower speeds let scoops and vibrato through.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace roomtone::classictune {

// ------------------------------------------------------------------ pitch detector

class Detector
{
public:
    void prepare (double sampleRate, double fLo, double fHi)
    {
        sr = sampleRate;
        decim = std::max (1, (int) std::lround (sr / 11025.0));
        dr = sr / decim;
        minLag = std::max (2, (int) std::floor (dr / fHi));
        maxLag = (int) std::ceil (dr / fLo) + 1;
        win = maxLag * 2;
        size = 1;
        while (size < win + maxLag + 4) size <<= 1;
        buf.assign ((size_t) size, 0.0);
        H.assign ((size_t) maxLag + 2, 0.0);
        E.assign ((size_t) maxLag + 2, 0.0);
        r.assign ((size_t) maxLag + 2, 0.0);
        // anti-alias low-pass (two one-pole stages at ~1.8 kHz: vocal fundamentals are far below)
        const double fc = std::min (1800.0, dr * 0.4);
        a = std::exp (-2.0 * 3.14159265358979 * fc / sr);
        z1 = z2 = 0;
        t = 0; phase = 0; sinceExact = 0;
        f0 = 0; clarity = 0;
    }

    // feed one input sample; returns true when a new estimate is ready (every `hop` decimated samples)
    bool push (float x)
    {
        z1 = (1 - a) * x + a * z1;
        z2 = (1 - a) * z1 + a * z2;
        if (++phase < decim) return false;
        phase = 0;
        const double s = z2;
        const long long mask = size - 1;
        // the running sums: add the newest products, take away the ones leaving the window
        const double old = buf[(size_t) ((t - win) & mask)];
        for (int L = minLag; L <= maxLag; ++L)
        {
            const double xl = buf[(size_t) ((t - L) & mask)];
            const double ol = buf[(size_t) ((t - win - L) & mask)];
            H[(size_t) L] += s * xl - old * ol;
            E[(size_t) L] += s * s + xl * xl - old * old - ol * ol;
        }
        buf[(size_t) (t & mask)] = s;
        ++t;
        if (++sinceExact >= 8192) exact();   // keeps rounding from building up
        if (t % hop) return false;
        estimate();
        return true;
    }

    double pitch() const { return f0; }        // Hz, 0 = no clear pitch (breath, noise, silence)
    double strength() const { return clarity; } // 0..1
    double period() const { return f0 > 0 ? sr / f0 : 0; }
    int maxPeriod() const { return maxLag * decim; }
    int lagSamples() const { return (win / 2 + maxLag / 2) * decim + 40; }   // how far behind "now" an estimate describes
    int hopSamples() const { return hop * decim; }

private:
    void exact()
    {
        sinceExact = 0;
        const long long mask = size - 1;
        for (int L = minLag; L <= maxLag; ++L)
        {
            double h = 0, e = 0;
            for (int n = 0; n < win; ++n)
            {
                const double x = buf[(size_t) ((t - 1 - n) & mask)], y = buf[(size_t) ((t - 1 - n - L) & mask)];
                h += x * y; e += x * x + y * y;
            }
            H[(size_t) L] = h; E[(size_t) L] = e;
        }
    }

    void estimate()
    {
        double best = -1;
        for (int L = minLag; L <= maxLag; ++L)
        {
            const double e = E[(size_t) L];
            r[(size_t) L] = e > 1e-9 ? 2 * H[(size_t) L] / e : 0;   // 1 = the waveform repeats exactly after L
            best = std::max (best, r[(size_t) L]);
        }
        // loudness gate: about -60 dBFS
        const double energy = E[(size_t) maxLag] / (2.0 * win);
        if (best < 0.55 || energy < 1e-6) { f0 = 0; clarity = std::max (0.0, best); return; }
        // the shortest lag that repeats nearly as well as the best one (a sub-multiple would be an octave error)
        int L = -1;
        for (int k = minLag + 1; k < maxLag; ++k)
            if (r[(size_t) k] >= 0.9 * best && r[(size_t) k] >= r[(size_t) k - 1] && r[(size_t) k] >= r[(size_t) k + 1]) { L = k; break; }
        if (L < 0) { f0 = 0; clarity = best; return; }
        const double y0 = r[(size_t) L - 1], y1 = r[(size_t) L], y2 = r[(size_t) L + 1];
        const double den = y0 - 2 * y1 + y2;
        const double off = std::abs (den) > 1e-12 ? std::clamp (0.5 * (y0 - y2) / den, -0.5, 0.5) : 0.0;
        f0 = dr / (L + off);
        clarity = y1;
    }

    double sr = 48000, dr = 12000, a = 0, z1 = 0, z2 = 0;
    int decim = 4, minLag = 10, maxLag = 200, win = 400, phase = 0, sinceExact = 0;
    static constexpr int hop = 24;   // a new estimate every ~2 ms
    long long t = 0, size = 1024;
    std::vector<double> buf, H, E, r;
    double f0 = 0, clarity = 0;
};

// ------------------------------------------------------------------ scale + retune

struct Target
{
    int key = 0;                 // 0 = C
    unsigned short mask = 0xfff; // allowed notes (bit 0 = the key's root)
    int current = -1000;

    static double midiOf (double hz) { return 69 + 12 * std::log2 (hz / 440.0); }
    bool allowed (int note) const { return (mask >> (((note - key) % 12 + 12) % 12)) & 1; }

    // the nearest allowed note, keeping the current one until the voice is clearly nearer another
    int choose (double m)
    {
        int best = -1000;
        double bd = 1e9;
        for (int n = (int) std::floor (m) - 6; n <= (int) std::ceil (m) + 6; ++n)
            if (allowed (n) && std::abs (n - m) < bd) { bd = std::abs (n - m); best = n; }
        if (current > -1000 && allowed (current) && std::abs (current - m) < bd + 0.15) return current;
        current = best;
        return best;
    }
};

// ------------------------------------------------------------------ the corrector

class Corrector
{
public:
    enum Sound { classic = 0, natural = 1 };

    void prepare (double sampleRate, double fLo, double fHi)
    {
        sr = sampleRate;
        det.prepare (sr, fLo, fHi);
        maxP = det.maxPeriod();
        delay = 2 * (int) std::ceil (sr / 50.0) + 64;   // fixed (whatever the voice range), so the latency never changes
        size = 1;
        while (size < delay * 4 + 8) size <<= 1;
        inL.assign ((size_t) size, 0.f); inR.assign ((size_t) size, 0.f);
        outL.assign ((size_t) size, 0.f); outR.assign ((size_t) size, 0.f);
        w = 0;
        rp = -(double) delay; rpOld = rp; fade = 1;
        nextOut = 0; lastMark = 0;
        corr = 0; held = 0; period = 0.005 * sr;
        target.current = -1000;
        // the audio comes out `delay` samples late; a pitch estimate is already lagSamples late: hold each
        // correction back by the difference, so it lands on the audio it was measured on
        ctlDelay = std::max (1, (delay - det.lagSamples()) / det.hopSamples());
        ctl.assign ((size_t) ctlDelay + 1, { 1.0, 0.0 });
        ctlPos = 0;
    }
    int latency() const { return delay; }

    // settings
    int sound = classic;
    double speedMs = 20, humanize = 0, strength = 1, transpose = 0;
    void setScale (int key, unsigned short mask) { target.key = key; target.mask = mask ? mask : 0xfff; }

    double correctionCents() const { return corr * 100; }
    double detectedHz() const { return det.pitch(); }

    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float l = L[i], rr = R ? R[i] : l;
            inL[(size_t) (w & (size - 1))] = l;
            inR[(size_t) (w & (size - 1))] = rr;
            if (det.push (0.5f * (l + rr))) retune();
            float ol, orr;
            if (sound == natural) naturalSample (ol, orr);
            else classicSample (ol, orr);
            L[i] = ol;
            if (R) R[i] = orr;
            ++w;
        }
    }

private:
    // called every ~2 ms with a fresh pitch estimate
    void retune()
    {
        const double hz = det.pitch();
        const double dt = 24.0 * std::max (1, (int) std::lround (sr / 11025.0)) / sr;
        double want = transpose;
        if (hz > 0)
        {
            const double m = Target::midiOf (hz);
            const int prev = target.current;
            const int note = target.choose (m);
            held = (note == prev) ? held + dt : 0;
            want = (note - m) * strength + transpose;
        }
        else
        {
            held = 0;
            target.current = -1000;
        }
        // retune speed: how fast the correction follows (0 = at once); humanize relaxes it on long notes
        double tau = speedMs / 1000.0;
        if (held > 0.15) tau += humanize * 0.25;
        const double k = tau <= 1e-4 ? 1.0 : 1.0 - std::exp (-dt / tau);
        corr += (want - corr) * (hz > 0 ? k : 1.0 - std::exp (-dt / 0.03));
        ctl[(size_t) ctlPos] = { std::pow (2.0, corr / 12.0), hz > 0 ? sr / hz : 0.0 };
        ctlPos = (ctlPos + 1) % (int) ctl.size();
        const auto& now = ctl[(size_t) ctlPos];   // the oldest: matches the audio being read out
        ratio = now.first;
        if (now.second > 0) period = now.second;
    }

    float at (const std::vector<float>& b, double pos) const   // cubic (Catmull-Rom) read
    {
        const long long i = (long long) std::floor (pos);
        const float f = (float) (pos - (double) i);
        const long long m = size - 1;
        const float y0 = b[(size_t) ((i - 1) & m)], y1 = b[(size_t) (i & m)], y2 = b[(size_t) ((i + 1) & m)], y3 = b[(size_t) ((i + 2) & m)];
        return y1 + 0.5f * f * (y2 - y0 + f * (2 * y0 - 5 * y1 + 4 * y2 - y3 + f * (3 * (y1 - y2) + y3 - y0)));
    }

    // Classic: read faster/slower; when the read point drifts a period away from where it should be, jump back
    // or forward by whole periods (with a short crossfade), so the sound stays in time
    void classicSample (float& ol, float& orr)
    {
        const double ideal = (double) w - delay;
        const double P = std::clamp (period, 0.002 * sr, (double) maxP);
        if (fade >= 1)
        {
            double jump = 0;
            if (rp - ideal > 0.5 * P) jump = -P * std::ceil ((rp - ideal) / P - 0.25);
            else if (ideal - rp > 0.5 * P) jump = P * std::ceil ((ideal - rp) / P - 0.25);
            if (jump != 0 && (double) w - (rp + jump) > 4)
            {
                rpOld = rp; rp += jump; fade = 0;
                fadeLen = std::clamp (0.5 * P, 32.0, 0.006 * sr);
            }
        }
        const double rpc = std::min (rp, (double) w - 3);
        ol = at (inL, rpc); orr = at (inR, rpc);
        if (fade < 1)
        {
            const float g = (float) (0.5 - 0.5 * std::cos (3.14159265358979 * fade));
            const double ro = std::min (rpOld, (double) w - 3);
            ol = ol * g + at (inL, ro) * (1 - g);
            orr = orr * g + at (inR, ro) * (1 - g);
            fade += 1.0 / fadeLen;
            rpOld += ratio;
        }
        rp += ratio;
    }

    // Natural: grains two periods long, centred on marks one input period apart, laid down one output period
    // apart (period / ratio): the pitch moves, the voice's spectral envelope (its tone) stays
    void naturalSample (float& ol, float& orr)
    {
        const long long m = size - 1;
        const double P = std::clamp (period, 0.0025 * sr, (double) maxP);
        // the newest analysis mark at or before (now - delay + P), one period after the last
        const double readable = (double) w - delay + P;
        while (lastMark + P <= readable) lastMark += P;
        // place output grains up to a period ahead of where we're reading out
        const double outNow = (double) w - delay;
        while (nextOut <= outNow + P)
        {
            const double Pout = P / std::max (0.25, ratio);
            // the analysis mark nearest the grain's time
            double mark = lastMark;
            while (mark - P >= nextOut) mark -= P;
            if (nextOut - mark > 0.5 * P && mark + P <= readable) mark += P;
            const int half = (int) std::lround (P);
            for (int k = -half; k <= half; ++k)
            {
                const float win = 0.5f + 0.5f * std::cos (3.14159265358979f * (float) k / (float) (half + 1));
                const double src = mark + k;
                const long long dst = (long long) std::lround (nextOut + k);
                outL[(size_t) ((dst + delay) & m)] += win * at (inL, src);
                outR[(size_t) ((dst + delay) & m)] += win * at (inR, src);
            }
            // two Hann grains a period apart sum to 1; spaced Pout apart they sum to P / Pout: normalise
            normGain = (float) std::clamp (Pout / P, 0.25, 4.0);
            nextOut += Pout;
        }
        const size_t idx = (size_t) (w & m);
        ol = outL[idx] * normGain; orr = outR[idx] * normGain;
        outL[idx] = 0; outR[idx] = 0;
    }

    double sr = 48000;
    Detector det;
    Target target;
    int maxP = 960, delay = 2000;
    long long size = 8192, w = 0;
    std::vector<float> inL, inR, outL, outR;
    double rp = 0, rpOld = 0, fade = 1, fadeLen = 64, ratio = 1, corr = 0, held = 0, period = 240;
    double nextOut = 0, lastMark = 0;
    float normGain = 1;
    std::vector<std::pair<double, double>> ctl;   // (ratio, period) per estimate, delayed
    int ctlDelay = 1, ctlPos = 0;
};

} // namespace roomtone::classictune
