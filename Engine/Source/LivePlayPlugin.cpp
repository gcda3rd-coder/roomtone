#include "LivePlayPlugin.h"

namespace roomtone {

namespace te = tracktion;
const char* LivePlayPlugin::xmlTypeName = "roomtoneLivePlay";

const std::vector<Division>& divisions()
{
    static const std::vector<Division> d {
        { "1/4", 1.0 }, { "1/4 dotted", 1.5 }, { "1/4 triplet", 2.0 / 3 },
        { "1/8", 0.5 }, { "1/8 dotted", 0.75 }, { "1/8 triplet", 1.0 / 3 },
        { "1/16", 0.25 }, { "1/16 dotted", 0.375 }, { "1/16 triplet", 1.0 / 6 },
        { "1/32", 0.125 }, { "1/32 dotted", 0.1875 }, { "1/32 triplet", 1.0 / 12 },
        { "1/64", 0.0625 }, { "1/64 dotted", 0.09375 }, { "1/64 triplet", 1.0 / 24 } };
    return d;
}

const std::vector<ChordType>& chordTypes()
{
    static const std::vector<ChordType> c {
        { "Off", { 0 } }, { "Major", { 0, 4, 7 } }, { "Minor", { 0, 3, 7 } }, { "7th", { 0, 4, 7, 10 } },
        { "Major 7th", { 0, 4, 7, 11 } }, { "Minor 7th", { 0, 3, 7, 10 } }, { "Sus2", { 0, 2, 7 } }, { "Sus4", { 0, 5, 7 } },
        { "Diminished", { 0, 3, 6 } }, { "Augmented", { 0, 4, 8 } }, { "Add9", { 0, 4, 7, 14 } }, { "Minor add9", { 0, 3, 7, 14 } },
        { "6th", { 0, 4, 7, 9 } }, { "9th", { 0, 4, 7, 10, 14 } }, { "Power (5th)", { 0, 7, 12 } }, { "Octaves", { 0, 12 } },
        { "In key (fits the song)", {} } };
    return c;
}

LivePlayPlugin::LivePlayPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}
LivePlayPlugin::~LivePlayPlugin() { notifyListenersOfDeletion(); }

void LivePlayPlugin::initialise (const te::PluginInitialisationInfo& info) { sampleRate = info.sampleRate; reset(); }
void LivePlayPlugin::reset() { held.clear(); sounding.clear(); fanned.fill (0); }

void LivePlayPlugin::setRepeat (int r, juce::UndoManager* um) { state.setProperty ("repeat", juce::jlimit (0, (int) divisions().size(), r), um); }
void LivePlayPlugin::setChord (int c, juce::UndoManager* um) { state.setProperty ("chord", juce::jlimit (0, (int) chordTypes().size() - 1, c), um); }

// the chord of the key's scale on this note: thirds stacked from the scale. A note outside the key plays the chord
// of the scale note just below it (C# in C major plays C E G), so every key gives a chord that belongs in the song.
std::vector<int> LivePlayPlugin::inKeyChord (int note, int root, bool minor)
{
    static const int majorSteps[] { 0, 2, 4, 5, 7, 9, 11 }, minorSteps[] { 0, 2, 3, 5, 7, 8, 10 };
    const int* steps = minor ? minorSteps : majorSteps;
    const int rel = ((note - root) % 12 + 12) % 12;
    int deg = 0;
    for (int i = 0; i < 7; ++i) if (steps[i] <= rel) deg = i;
    const int base = note - (rel - steps[deg]);   // the scale note (the note itself when it's in the key)
    std::vector<int> out;
    for (int k = 0; k < 3; ++k)
    {
        const int d = deg + 2 * k;
        const int n = base - steps[deg] + steps[d % 7] + 12 * (d / 7);
        if (n >= 0 && n <= 127) out.push_back (n);
    }
    return out;
}

std::vector<int> LivePlayPlugin::chordFor (int note) const
{
    const int c = chord();
    const auto& types = chordTypes();
    std::vector<int> out;
    if (c <= 0 || c >= (int) types.size()) { out.push_back (note); return out; }
    if (types[(size_t) c].intervals.empty())   // in key: stack thirds from the scale of the song's key
    {
        auto* p = edit.pitchSequence.getPitch (0);
        return inKeyChord (note, p ? p->getPitch() % 12 : 0, p && p->getScale() == te::Scale::minor);
    }
    for (int iv : types[(size_t) c].intervals)
        if (note + iv >= 0 && note + iv <= 127) out.push_back (note + iv);
    return out;
}

void LivePlayPlugin::applyToBuffer (const te::PluginRenderContext& rc)
{
    auto* buf = rc.bufferForMidiMessages;
    if (buf == nullptr) return;
    const int rep = repeat();
    const bool chords = chord() > 0;
    if (rep == 0 && ! chords && held.empty() && sounding.empty()) return;   // off: notes go straight through

    const double t0 = rc.midiBufferOffset, len = rc.bufferNumSamples / sampleRate;
    auto& ts = edit.tempoSequence;
    double b0, b1;
    if (rc.isPlaying)
    {
        b0 = ts.toBeats (rc.editTime.getStart()).inBeats();
        b1 = ts.toBeats (rc.editTime.getEnd()).inBeats();
    }
    else
    {
        const double bpm = ts.getTempo (0) ? ts.getTempo (0)->getBpm() : 120.0;
        b0 = freeBeat; b1 = b0 + len * bpm / 60.0;
    }
    freeBeat = b1;
    const double step = rep > 0 ? divisions()[(size_t) rep - 1].beats : 0.0;
    const double secPerBeat = b1 > b0 ? len / (b1 - b0) : 0.5;
    auto beatAt = [&] (double t) { return b0 + (t - t0) / juce::jmax (1e-9, len) * (b1 - b0); };
    auto timeAt = [&] (double beat) { return t0 + (beat - b0) / juce::jmax (1e-9, b1 - b0) * len; };

    te::MidiMessageArray in;
    in.swapWith (*buf);
    buf->isAllNotesOff = in.isAllNotesOff;
    const auto src = in.isEmpty() ? te::createUniqueMPESourceID() : in[0].mpeSourceID;
    auto on = [&] (int n, float v, int ch, double t) {
        if (n < 0 || n > 127) return;
        if (fanned[(size_t) n]++ > 0) buf->addMidiMessage (juce::MidiMessage::noteOff (ch, n), t, src);   // struck again
        buf->addMidiMessage (juce::MidiMessage::noteOn (ch, n, v), t, src);
    };
    auto off = [&] (int n, int ch, double t) {
        if (n < 0 || n > 127 || fanned[(size_t) n] == 0) return;
        if (--fanned[(size_t) n] == 0) buf->addMidiMessage (juce::MidiMessage::noteOff (ch, n), t, src);
    };
    if (in.isAllNotesOff) { held.clear(); sounding.clear(); fanned.fill (0); }

    // the transport jumped (looped, moved): repeats carry on from the new place
    for (auto& h : held)
        if (step > 0 && (h.nextBeat < b0 - step || h.nextBeat > b1 + 4 * step))
            h.nextBeat = std::ceil (b0 / step - 1e-9) * step;

    for (auto& m : in)
    {
        const double t = m.getTimeStamp();
        if (m.isNoteOn())
        {
            const int n = m.getNoteNumber(); const float v = m.getFloatVelocity(); const int ch = m.getChannel();
            for (int c : chordFor (n)) on (c, v, ch, t);
            if (step > 0)
            {
                for (int c : chordFor (n)) sounding.push_back ({ c, ch, t + step * secPerBeat * gate() - t0 });
                // the next ones fall on the grid
                held.push_back ({ n, v, ch, std::floor (beatAt (t) / step + 1e-6) * step + step });
            }
        }
        else if (m.isNoteOff())
        {
            const int n = m.getNoteNumber();
            const auto it = std::find_if (held.begin(), held.end(), [n] (const Held& h) { return h.note == n; });
            if (it != held.end()) held.erase (it);
            else for (int c : chordFor (n)) off (c, m.getChannel(), t);
        }
        else
            buf->add (m);
    }
    // repeats due in this block
    if (step > 0)
        for (auto& h : held)
            while (h.nextBeat < b1)
            {
                const double t = juce::jmax (t0, timeAt (h.nextBeat));
                for (int c : chordFor (h.note))
                {
                    on (c, h.velocity, h.channel, t);
                    sounding.push_back ({ c, h.channel, t + step * secPerBeat * gate() - t0 });
                }
                h.nextBeat += step;
            }
    // repeats that end in this block (offAt: seconds from this block's start; carried into the next block)
    for (size_t i = 0; i < sounding.size();)
    {
        auto& s = sounding[i];
        if (s.offAt < len || step == 0)
        {
            off (s.note, s.channel, t0 + juce::jlimit (0.0, len, s.offAt));
            sounding.erase (sounding.begin() + (long) i);
        }
        else { s.offAt -= len; ++i; }
    }
    buf->sortByTimestamp();
}

} // namespace roomtone
