// A pad's settings (plain C++, shared by the engine and the app).
#pragma once
#include <string>

namespace roomtone {

struct PadSettings
{
    std::string file;              // empty: no sound on this pad
    std::string name;
    double start = 0, end = 1;     // the part that plays, as fractions of the file
    double gainDb = 0, pan = 0;    // pan -1..1
    double pitch = 0;              // semitones (-24..24, fractions are cents)
    bool reverse = false;
    int mode = 0;                  // 0 one-shot (plays to the end), 1 hold (plays while held), 2 loop (while held)
    double attackMs = 1, releaseMs = 30;
    int choke = 0;                 // 0 none; pads in the same group (1-4) stop each other (open / closed hi-hat)
    bool warp = false;             // follows the song's tempo (stretched, pitch kept), and Tune keeps the length
    double bpm = 0;                // the sound's own tempo, for warp (0: taken as the song's tempo)
    bool poly = false;             // hits overlap (else a new hit stops the pad's last one)
};

} // namespace roomtone
