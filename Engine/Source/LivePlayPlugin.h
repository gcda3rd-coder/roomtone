// Note repeat and chords, for an instrument track: the first thing on the track, it changes the notes on their way to
// the instrument. A held key repeats in time with the song at the chosen rate (velocity as hit); one key plays a whole
// chord (a chord type, or the chord that fits the song's key). Notes record as they're played, so the chord or rate can
// be changed afterwards; "Make them notes" (Studio::bakeLivePlay) writes what they play into the clip.
#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <array>
#include <vector>

namespace roomtone {

struct Division { const char* name; double beats; };
// 1/4 .. 1/64, each straight, dotted and triplet (beats: quarter notes)
const std::vector<Division>& divisions();

struct ChordType { const char* name; std::vector<int> intervals; };
const std::vector<ChordType>& chordTypes();   // [0] = off; the last one = "In key" (the song's key)

class LivePlayPlugin : public tracktion::Plugin
{
public:
    explicit LivePlayPlugin (tracktion::PluginCreationInfo);
    ~LivePlayPlugin() override;

    static const char* xmlTypeName;
    juce::String getName() const override { return "Note repeat / chords"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return "Repeat"; }
    juce::String getSelectableDescription() override { return "Roomtone note repeat and chords"; }
    bool takesMidiInput() override { return true; }
    bool isSynth() override { return false; }
    // audio passes straight through (it only changes MIDI)
    BusLayout getBusses() const override { return BusLayout::singleInOut (tracktion::ChannelConfiguration::none(), tracktion::ChannelConfiguration::none()); }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

    // settings (kept in the song): repeat = index into divisions() + 1 (0 = off); chord = index into chordTypes()
    int repeat() const { return (int) state.getProperty ("repeat", 0); }
    int chord() const { return (int) state.getProperty ("chord", 0); }
    void setRepeat (int, juce::UndoManager*);
    void setChord (int, juce::UndoManager*);
    float gate() const { return 0.5f; }   // each repeat lasts half its step

    // the notes one played note becomes (the chord), in the song's key for "In key"
    static std::vector<int> inKeyChord (int note, int root, bool minor);   // the in-key chord on a note
    std::vector<int> chordFor (int note) const;

private:
    double sampleRate = 48000;
    struct Held { int note; float velocity; int channel; double nextBeat; };
    std::vector<Held> held;
    struct Sounding { int note; int channel; double offAt; };   // repeats sounding: when they stop (seconds, block clock)
    std::vector<Sounding> sounding;
    double freeBeat = 0;     // a clock for when the song isn't playing
    std::array<int, 128> fanned {};   // how many sounding chord notes each key has (so overlaps end right)
};

} // namespace roomtone
