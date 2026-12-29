// Pads: a sampler like a pocket sampler app. 64 pads (4 banks of 16), each holding its own sound with its own
// trim, pitch, level, pan, reverse, play mode (one-shot / hold / loop), fade in/out and choke group.
// Pad n plays from MIDI note 36 + n (bank A: C2..D#3, B: E3.., C: G#4.., D: C6..).
// The pads' settings live in the song (with undo); each pad's audio is a file next to the song.
#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <array>
#include <atomic>
#include <memory>
#include "PadSettings.h"

namespace roomtone {



class PadPlugin : public tracktion::Plugin, private juce::Timer
{
public:
    explicit PadPlugin (tracktion::PluginCreationInfo);
    ~PadPlugin() override;

    static constexpr int kPads = 64, kFirstNote = 36, kVoices = 32;
    static const char* getPluginName() { return "Pads"; }
    static const char* xmlTypeName;

    juce::String getName() const override { return "Pads"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return "Pads"; }
    juce::String getSelectableDescription() override { return "Pad sampler"; }
    bool takesMidiInput() override { return true; }
    bool takesAudioInput() override { return false; }
    bool isSynth() override { return true; }
    bool producesAudioWhenNoAudioInput() override { return true; }
    int getNumOutputChannelsGivenInputs (int) override { return 2; }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override { return 1.0; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

    // message thread
    PadSettings pad (int index) const;
    void setPad (int index, const PadSettings&, juce::UndoManager*);
    double padSeconds (int index) const;                  // the whole file's length
    const std::vector<float>* padPeaks (int index) const; // a peak per 1/200 s of the file (for the display)
    int lastPlayed() const { return lastHit.load(); }     // the pad hit last (lights the pad)

private:
    struct Loaded
    {
        std::shared_ptr<juce::AudioBuffer<float>> audio;
        double fileRate = 48000;
        std::vector<float> peaks;
        juce::String path, key;   // key: the file plus what the warped copy was made for
    };
    struct Play   // what the audio thread reads, per pad
    {
        juce::AudioBuffer<float>* audio = nullptr;
        double fileRate = 48000, start = 0, end = 1, gain = 1, panL = 1, panR = 1, ratio = 1, attack = 0.001, release = 0.03;
        bool reverse = false, poly = false;
        int mode = 0, choke = 0;
    };
    struct Voice
    {
        int pad = -1;
        double pos = 0, step = 1, from = 0, to = 0, env = 0, envStep = 0;
        bool held = false, releasing = false, loop = false;
        float vel = 1;
        uint64_t age = 0;
    };
    juce::ValueTree padTree (int index, bool create, juce::UndoManager* = nullptr);
    void load (int index);          // (re)reads a pad's file if it changed
    void publish();                 // hands the pads' settings to the audio thread
    void timerCallback() override;  // frees audio no longer played; a tempo change re-warps the warped pads
    double songTempo() const;
    double warpedAt = 0;            // the tempo the warped pads were made for
    void noteOn (int pad, float vel);
    void noteOff (int pad);

    std::array<Loaded, kPads> loaded;
    std::vector<std::shared_ptr<juce::AudioBuffer<float>>> retired;   // freed later, never on the audio thread
    juce::SpinLock playLock;
    std::array<Play, kPads> next, now;   // next: written by publish(); now: the audio thread's copy
    std::atomic<int> version { 0 };
    int seen = -1;
    std::array<Voice, kVoices> voices;
    uint64_t voiceAge = 0;
    double sr = 48000;
    std::atomic<int> lastHit { -1 };

    struct Watch : juce::ValueTree::Listener
    {
        explicit Watch (PadPlugin& o) : owner (o) {}
        void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) override { changed (t); }
        void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree& c) override { changed (c); (void) p; }
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& c, int) override { changed (c); }
        void changed (juce::ValueTree& t)
        {
            if (! t.hasType (padType)) return;
            owner.load ((int) t["index"]);
            owner.publish();
        }
        PadPlugin& owner;
    } watch { *this };
public:
    static inline const juce::Identifier padType { "PAD" };
};

} // namespace roomtone
