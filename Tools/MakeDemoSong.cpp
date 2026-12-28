// makes the demo song used for the manual's screenshots (run by hand)
#include "Studio.h"
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>
using namespace roomtone;
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const std::string out = argc > 1 ? argv[1] : "/home/claude/manual/Demo/Late Night.roomtone";
    const std::string inst = "/root/Documents/Roomtone/Roomtone Instruments";
    Studio::setLoopsFolder (ROOMTONE_LOOPS);
    Studio::setListBlendaSounds (false);
    Studio::addSoundPack (inst, "Roomtone Instruments");
    juce::File (out).getParentDirectory().createDirectory();
    Studio s;
    s.newProject (out);
    s.setTempo (90);
    s.setKey (9, true);   // A minor
    auto loop = [] (const std::string& n) { for (auto& l : Studio::loops()) if (l.name == n) return l; return LoopEntry {}; };
    const double bar = 4 * 60.0 / 90;
    // drums: a kit with a beat in the step grid
    const int dr = s.addInstrumentTrack ("Drums", inst + "/Presets/Drums/Acoustic Kit Room.json");
    s.setTrackIsDrums (dr, true);
    std::vector<Note> beat;
    for (int b = 0; b < 8; ++b)
    {
        const double o = b * 4;
        for (double k : { 0.0, 1.5, 2.5 }) beat.push_back ({ 36, o + k, 0.25, 110 });
        for (double k : { 1.0, 3.0 }) beat.push_back ({ 38, o + k, 0.25, 105 });
        for (int h = 0; h < 8; ++h) beat.push_back ({ 42, o + h * 0.5, 0.25, h % 2 ? 70 : 95 });
    }
    s.addMidiRegion (dr, 0, 32, beat);
    // bass and keys: loops
    const int bs = s.addAudioTrack ("Bass");
    const int ky = s.addAudioTrack ("Keys");
    const int st = s.addAudioTrack ("Strings");
    for (int i = 0; i < 4; ++i)
    {
        s.addLoop (bs, loop ("Root Pulse Bass - Finger Bass Warm"), i * 2 * bar);
        s.addLoop (ky, loop ("Minor Progression - Classic Rhodes"), i * 2 * bar);
        if (i >= 2) s.addLoop (st, loop ("Minor Progression - Full String Section"), i * 2 * bar);
    }
    // piano: chords in the piano roll (Am F C G)
    const int pn = s.addInstrumentTrack ("Piano", inst + "/Presets/Pianos/" + juce::File (inst + "/Presets/Pianos").findChildFiles (juce::File::findFiles, false, "*.json")[0].getFileName().toStdString());
    std::vector<Note> ch;
    const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 55, 60, 64 }, { 55, 59, 62 } };
    for (int r = 0; r < 2; ++r)
        for (int c = 0; c < 4; ++c)
            for (int p : chords[c]) ch.push_back ({ p, r * 16.0 + c * 4.0, 3.5, 90 });
    s.addMidiRegion (pn, 0, 32, ch);
    // vocal
    const int vo = s.addAudioTrack ("Vocal");
    s.addAudioRegion (vo, "/home/claude/manual/vocal_take.wav", 2 * bar);
    s.addTrackEffect (vo, "voiceclean");
    s.addTrackEffect (vo, "lyricoreFull");
    // space maker on the keys, making room for the vocal
    const int sm = s.addTrackEffect (ky, "space");
    s.setEffectSidechain (ky, sm, vo);
    s.addTrackEffect (st, "reverb");
    s.setTrackVolumeDb (st, -6);
    s.setTrackVolumeDb (pn, -8);
    s.addTrackEffect (Studio::masterTrack, "masterSession");
    s.save();
    std::printf ("saved %s with %d tracks\n", out.c_str(), s.numTracks());
    return 0;
}
