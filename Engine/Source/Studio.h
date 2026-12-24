// Roomtone Studio engine: a thin, testable layer over Tracktion Engine. The app, the iPad build and tests use it.
#pragma once
#include <memory>
#include <string>
#include <vector>

namespace juce { class File; }

namespace roomtone {

struct Note { int pitch; double startBeat; double lengthBeats; int velocity = 100; };

class Studio
{
public:
    Studio();                       // creates the engine (headless-safe; call from the message thread)
    ~Studio();

    void newProject (const std::string& editFilePath);
    bool openProject (const std::string& editFilePath);
    bool save();

    void setTempo (double bpm);
    double tempo() const;
    void setKey (int rootPitchClass, bool minor);
    void setTimeSignature (int numerator, int denominator);

    int addAudioTrack (const std::string& name);                        // returns track index
    int addInstrumentTrack (const std::string& name);                   // built-in synth for now
    bool addAudioRegion (int track, const std::string& wavPath, double startSeconds);
    bool addMidiRegion (int track, double startBeat, double lengthBeats, const std::vector<Note>& notes);
    void setTrackVolumeDb (int track, float db);
    void setTrackPan (int track, float pan);   // -1..1
    void setTrackMute (int track, bool);
    int numTracks() const;
    double lengthSeconds() const;

    bool renderTo (const std::string& wavPath);   // offline mixdown of the whole song

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace roomtone
