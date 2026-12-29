#include "PadPlugin.h"
#include <algorithm>
#include <cmath>

namespace roomtone {

namespace te = tracktion;
const char* PadPlugin::xmlTypeName = "roomtonePads";

PadPlugin::PadPlugin (te::PluginCreationInfo info) : Plugin (info)
{
    for (int i = 0; i < kPads; ++i) load (i);
    publish();
    state.addListener (&watch);
    warpedAt = songTempo();
    startTimer (500);
}

PadPlugin::~PadPlugin()
{
    stopTimer();
    state.removeListener (&watch);
    notifyListenersOfDeletion();
}

juce::ValueTree PadPlugin::padTree (int index, bool create, juce::UndoManager* um)
{
    for (auto c : state)
        if (c.hasType (padType) && (int) c["index"] == index) return c;
    if (! create) return {};
    juce::ValueTree c (padType);
    c.setProperty ("index", index, nullptr);
    state.appendChild (c, um);
    return c;
}

PadSettings PadPlugin::pad (int index) const
{
    PadSettings p;
    for (auto c : state)
        if (c.hasType (padType) && (int) c["index"] == index)
        {
            p.file = c["file"].toString().toStdString();
            p.name = c["name"].toString().toStdString();
            p.start = c.getProperty ("start", 0.0);
            p.end = c.getProperty ("end", 1.0);
            p.gainDb = c.getProperty ("gain", 0.0);
            p.pan = c.getProperty ("pan", 0.0);
            p.pitch = c.getProperty ("pitch", 0.0);
            p.reverse = c.getProperty ("reverse", false);
            p.mode = c.getProperty ("mode", 0);
            p.attackMs = c.getProperty ("attack", 1.0);
            p.releaseMs = c.getProperty ("release", 30.0);
            p.choke = c.getProperty ("choke", 0);
            p.warp = c.getProperty ("warp", false);
            p.bpm = c.getProperty ("bpm", 0.0);
            p.poly = c.getProperty ("poly", false);
        }
    return p;
}

void PadPlugin::setPad (int index, const PadSettings& p, juce::UndoManager* um)
{
    if (! juce::isPositiveAndBelow (index, kPads)) return;
    auto c = padTree (index, true, um);
    c.setProperty ("file", juce::String (p.file), um);
    c.setProperty ("name", juce::String (p.name), um);
    c.setProperty ("start", juce::jlimit (0.0, 1.0, p.start), um);
    c.setProperty ("end", juce::jlimit (0.0, 1.0, juce::jmax (p.end, p.start + 0.001)), um);
    c.setProperty ("gain", juce::jlimit (-60.0, 12.0, p.gainDb), um);
    c.setProperty ("pan", juce::jlimit (-1.0, 1.0, p.pan), um);
    c.setProperty ("pitch", juce::jlimit (-24.0, 24.0, p.pitch), um);
    c.setProperty ("reverse", p.reverse, um);
    c.setProperty ("mode", juce::jlimit (0, 2, p.mode), um);
    c.setProperty ("attack", juce::jlimit (0.0, 2000.0, p.attackMs), um);
    c.setProperty ("release", juce::jlimit (1.0, 5000.0, p.releaseMs), um);
    c.setProperty ("choke", juce::jlimit (0, 4, p.choke), um);
    c.setProperty ("warp", p.warp, um);
    c.setProperty ("bpm", juce::jlimit (0.0, 400.0, p.bpm), um);
    c.setProperty ("poly", p.poly, um);
}

double PadPlugin::padSeconds (int i) const
{
    auto& l = loaded[(size_t) i];
    return l.audio ? l.audio->getNumSamples() / l.fileRate : 0.0;
}

const std::vector<float>* PadPlugin::padPeaks (int i) const
{
    return loaded[(size_t) i].audio ? &loaded[(size_t) i].peaks : nullptr;
}

double PadPlugin::songTempo() const
{
    return edit.tempoSequence.getTempoAt (te::TimePosition()).getBpm();
}

namespace {
// a sound stretched by `speed` (2 = twice as long) and moved by `semis`, offline, with its length exactly that
std::shared_ptr<juce::AudioBuffer<float>> stretched (const juce::AudioBuffer<float>& in, double rate, double speed, double semis)
{
    const int n = in.getNumSamples(), block = 512;
    const int want = juce::jmax (1, (int) std::lround (n * speed));
    te::TimeStretcher ts;
    ts.initialise (rate, block, 2, te::TimeStretcher::signalsmithDefault, {}, false);
    if (! ts.isInitialised()) return {};
    ts.setSpeedAndPitch ((float) speed, (float) semis);
    const int latency = juce::jmax (0, ts.getLatencySamples());
    std::vector<float> outL, outR;
    outL.reserve ((size_t) (want + latency + block)); outR.reserve ((size_t) (want + latency + block));
    juce::AudioBuffer<float> tmp (2, block), zero (2, ts.getMaxFramesNeeded() + block);
    zero.clear();
    int pos = 0, guard = 0;
    while ((int) outL.size() < want + latency && guard++ < 1000000)
    {
        const int need = ts.getFramesNeeded();
        const float* ins[2];
        int take = need;
        if (pos + need <= n) { ins[0] = in.getReadPointer (0, pos); ins[1] = in.getReadPointer (1, pos); pos += need; }
        else { ins[0] = zero.getReadPointer (0); ins[1] = zero.getReadPointer (1); take = need; }   // past the end: silence, to flush
        float* outs[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
        const int got = ts.processData (ins, take, outs);
        outL.insert (outL.end(), outs[0], outs[0] + got);
        outR.insert (outR.end(), outs[1], outs[1] + got);
    }
    auto b = std::make_shared<juce::AudioBuffer<float>> (2, want);
    b->clear();
    for (int i = 0; i < want && latency + i < (int) outL.size(); ++i)
    {
        b->setSample (0, i, outL[(size_t) (latency + i)]);
        b->setSample (1, i, outR[(size_t) (latency + i)]);
    }
    return b;
}
} // namespace

void PadPlugin::load (int i)
{
    if (! juce::isPositiveAndBelow (i, kPads)) return;
    const auto s = pad (i);
    const auto path = s.file;
    auto& l = loaded[(size_t) i];
    const double tempo = songTempo();
    const double bpm = s.bpm > 0 ? s.bpm : tempo;
    const juce::String key = juce::String (path) + (s.warp ? "|" + juce::String (bpm, 3) + "|" + juce::String (tempo, 3) + "|" + juce::String (s.pitch, 3) : juce::String());
    if (key == l.key) return;
    if (l.audio) retired.push_back (l.audio);
    l = {};
    l.path = path;
    l.key = key;
    if (path.empty()) return;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (path)));
    if (! r) return;
    const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 120));   // two minutes at most
    auto b = std::make_shared<juce::AudioBuffer<float>> (2, juce::jmax (1, n));
    b->clear();
    if (r->numChannels == 1)
    {
        r->read (b.get(), 0, n, 0, true, false);
        b->copyFrom (1, 0, *b, 0, 0, n);
    }
    else
        r->read (b.get(), 0, n, 0, true, true);
    l.audio = b;
    l.fileRate = r->sampleRate;
    const int per = juce::jmax (1, (int) (l.fileRate / 200));
    for (int at = 0; at < n; at += per)
        l.peaks.push_back (juce::jmax (b->getMagnitude (0, at, juce::jmin (per, n - at)), b->getMagnitude (1, at, juce::jmin (per, n - at))));
    if (s.warp && tempo > 0)   // warped: a copy at the song's tempo, with Tune applied and its length kept
        if (auto w = stretched (*b, l.fileRate, bpm / tempo, s.pitch)) l.audio = w;
}

void PadPlugin::publish()
{
    std::array<Play, kPads> p;
    for (int i = 0; i < kPads; ++i)
    {
        auto& l = loaded[(size_t) i];
        if (! l.audio) continue;
        const auto s = pad (i);
        auto& q = p[(size_t) i];
        q.audio = l.audio.get();
        q.fileRate = l.fileRate;
        const double len = l.audio->getNumSamples();
        q.start = juce::jlimit (0.0, len - 1, s.start * len);
        q.end = juce::jlimit (q.start + 1, len, s.end * len);
        q.gain = juce::Decibels::decibelsToGain (s.gainDb);
        const double a = (s.pan + 1) * juce::MathConstants<double>::pi / 4;   // equal power, 0 dB in the centre
        q.panL = std::cos (a) * std::sqrt (2.0);
        q.panR = std::sin (a) * std::sqrt (2.0);
        q.ratio = s.warp ? 1.0 : std::pow (2.0, s.pitch / 12);   // a warped pad has its pitch in the stretched copy
        q.poly = s.poly;
        q.attack = s.attackMs / 1000;
        q.release = s.releaseMs / 1000;
        q.reverse = s.reverse;
        q.mode = s.mode;
        q.choke = s.choke;
    }
    {
        const juce::SpinLock::ScopedLockType sl (playLock);
        next = p;
    }
    ++version;
}

void PadPlugin::timerCallback()
{
    // the song's tempo changed: the warped pads are made again for it
    const double t = songTempo();
    if (std::abs (t - warpedAt) > 0.01)
    {
        warpedAt = t;
        bool any = false;
        for (int i = 0; i < kPads; ++i)
            if (pad (i).warp) { load (i); any = true; }
        if (any) publish();
    }
    // audio that no pad uses any more, and the audio thread has moved past: free it here
    if (retired.empty() || seen != version.load()) return;
    retired.clear();
}

void PadPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sr = info.sampleRate;
    for (auto& v : voices) v = {};
    seen = -1;
}

void PadPlugin::reset()
{
    for (auto& v : voices) v = {};
}

void PadPlugin::noteOn (int p, float vel)
{
    const auto& q = now[(size_t) p];
    if (! q.audio) return;
    lastHit = p;
    for (auto& v : voices)   // a pad plays once at a time (hit again: it restarts); its choke group stops too
        if (v.pad >= 0 && ((v.pad == p && ! q.poly) || (q.choke > 0 && now[(size_t) v.pad].choke == q.choke && v.pad != p)) && ! v.releasing)
        {
            v.releasing = true;
            v.envStep = -1.0 / (0.005 * sr);   // a quick fade, never a click
        }
    Voice* best = nullptr;
    for (auto& v : voices) if (v.pad < 0) { best = &v; break; }
    if (! best)   // all busy: take the oldest
    {
        best = &voices[0];
        for (auto& v : voices) if (v.age < best->age) best = &v;
    }
    auto& v = *best;
    v = {};
    v.pad = p;
    v.age = ++voiceAge;
    v.vel = 0.25f + 0.75f * vel;
    v.from = q.reverse ? q.end - 1 : q.start;
    v.to = q.reverse ? q.start : q.end - 1;
    v.pos = v.from;
    v.step = q.ratio * q.fileRate / sr * (q.reverse ? -1 : 1);
    v.held = true;
    v.loop = q.mode == 2;
    v.env = q.attack > 0.0005 ? 0.0 : 1.0;
    v.envStep = q.attack > 0.0005 ? 1.0 / (q.attack * sr) : 0.0;
}

void PadPlugin::noteOff (int p)
{
    for (auto& v : voices)
        if (v.pad == p && v.held)
        {
            v.held = false;
            if (now[(size_t) p].mode != 0 && ! v.releasing)   // hold and loop stop when let go; one-shot plays on
            {
                v.releasing = true;
                v.envStep = -1.0 / (juce::jmax (0.001, now[(size_t) p].release) * sr);
            }
        }
}

void PadPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;
    auto& buf = *fc.destBuffer;
    buf.clear (fc.bufferStartSample, fc.bufferNumSamples);
    const int ver = version.load();
    if (ver != seen)
    {
        const juce::SpinLock::ScopedTryLockType sl (playLock);
        if (sl.isLocked())
        {
            now = next;
            seen = ver;
            for (auto& v : voices)   // a pad emptied or changed while playing: stop it
                if (v.pad >= 0 && ! now[(size_t) v.pad].audio) v.pad = -1;
        }
    }
    if (fc.bufferForMidiMessages && fc.bufferForMidiMessages->isAllNotesOff)
        for (auto& v : voices) v.pad = -1;

    float* L = buf.getWritePointer (0, fc.bufferStartSample);
    float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1, fc.bufferStartSample) : nullptr;
    const int n = fc.bufferNumSamples;
    // MIDI, in order, splitting the block at each event
    struct Ev { int at; int pad; float vel; bool on; };
    Ev evs[256];
    int ne = 0;
    if (fc.bufferForMidiMessages)
        for (auto& m : *fc.bufferForMidiMessages)
        {
            if (ne >= 256) break;
            const int at = juce::jlimit (fc.bufferStartSample, fc.bufferStartSample + n - 1, juce::roundToInt (m.getTimeStamp() * sr)) - fc.bufferStartSample;
            const int p = m.getNoteNumber() - kFirstNote;
            if (! juce::isPositiveAndBelow (p, kPads)) continue;
            if (m.isNoteOn()) evs[ne++] = { at, p, m.getFloatVelocity(), true };
            else if (m.isNoteOff()) evs[ne++] = { at, p, 0, false };
        }
    std::stable_sort (evs, evs + ne, [] (const Ev& a, const Ev& b) { return a.at < b.at; });
    int e = 0;
    for (int i = 0; i < n;)
    {
        while (e < ne && evs[e].at <= i)
        {
            if (evs[e].on) noteOn (evs[e].pad, evs[e].vel); else noteOff (evs[e].pad);
            ++e;
        }
        const int until = e < ne ? juce::jmin (n, evs[e].at) : n;
        for (auto& v : voices)
        {
            if (v.pad < 0) continue;
            const auto& q = now[(size_t) v.pad];
            if (! q.audio) { v.pad = -1; continue; }
            const float* a = q.audio->getReadPointer (0);
            const float* b = q.audio->getReadPointer (1);
            const int len = q.audio->getNumSamples();
            const float gl = (float) (q.gain * q.panL) * v.vel, gr = (float) (q.gain * q.panR) * v.vel;
            for (int s = i; s < until; ++s)
            {
                const bool past = v.step > 0 ? v.pos >= v.to : v.pos <= v.to;
                if (past)
                {
                    if (v.loop && v.held) v.pos = v.from + (v.pos - v.to) - (v.step > 0 ? 1 : -1);
                    else { v.pad = -1; break; }
                }
                // 4-point interpolation
                const int i0 = (int) std::floor (v.pos);
                const float f = (float) (v.pos - i0);
                auto at = [len] (const float* d, int k) { return d[juce::jlimit (0, len - 1, k)]; };
                auto cub = [f] (float ym1, float y0, float y1, float y2) {
                    const float c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
                    return ((c3 * f + c2) * f + c1) * f + y0;
                };
                const float xl = cub (at (a, i0 - 1), at (a, i0), at (a, i0 + 1), at (a, i0 + 2));
                const float xr = cub (at (b, i0 - 1), at (b, i0), at (b, i0 + 1), at (b, i0 + 2));
                // envelope: fade in, then (when released) fade out; one-shots also fade the last 2 ms
                v.env += v.envStep;
                if (v.env >= 1 && ! v.releasing) { v.env = 1; v.envStep = 0; }
                if (v.env <= 0 && v.releasing) { v.pad = -1; break; }
                float g = (float) v.env;
                if (! v.loop)
                {
                    const double left = std::abs (v.to - v.pos) / std::abs (v.step);
                    if (left < 0.002 * sr) g *= (float) (left / (0.002 * sr));
                }
                L[s] += xl * gl * g;
                if (R) R[s] += xr * gr * g;
                v.pos += v.step;
            }
        }
        i = until;
    }
}

} // namespace roomtone
