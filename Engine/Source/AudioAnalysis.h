// What a sample is: its tempo (if it has a beat), its key (if it has chords or a melody), or its note (a one-shot).
// Used when a sample is dragged in (match it to the song's tempo?) and to show the key a tune knob takes it to.
#pragma once
#include <string>

namespace roomtone {

struct SampleAnalysis
{
    double seconds = 0;
    double bpm = 0;          // 0 = no steady beat found
    double beats = 0;        // its length in beats at that tempo (a whole number when it's a loop)
    bool loop = false;       // long enough and a whole number of beats: worth matching to the song's tempo
    int keyRoot = -1;        // 0 = C .. 11 = B; -1 = no clear key
    bool minor = false;
    bool orRelative = false; // its relative major / minor fits almost as well (same notes): shown as "C major / A minor"
    int note = -1;           // a one-shot's pitch (MIDI note); -1 = not pitched, or not a one-shot
};

SampleAnalysis analyseSample (const std::string& audioFile);

std::string keyName (int root, bool minor);   // "A minor", "F# major"
std::string noteName (int midiNote);          // "C#4"
// a key (or note) moved by some semitones, for "A minor -> B minor (+2)"
std::string transposedName (const SampleAnalysis&, int semitones);

} // namespace roomtone
