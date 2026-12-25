// Makes Roomtone's loop library: original patterns played by Blenda's sounds, rendered with Roomtone's engine.
// Every loop is written as FLAC with an entry in loops.json (category, tempo, length, key), so the studio can
// stretch it to the song's tempo and move it to the song's key. Free to use in anything (made here, no samples
// from elsewhere beyond Blenda's own CC0 library).
//   roomtone_make_loops <blenda presets dir> <blenda library dir> <output dir>
#include "Studio.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cstdio>

using roomtone::Note;

struct Loop
{
    std::string name, category, sound;   // sound: "<Category>/<Name>"
    double bpm;
    int bars;
    int root;      // pitch class of the key (-1: drums, no key)
    bool minor;
    std::vector<Note> notes;   // one cycle, beats from 0
};

static std::vector<Note> drums (const char* hits, int bars, double vel = 100)
{
    // hits: rows "k...s..." per 16th, '|' separates rows in order kick, snare, closed hat, open hat, clap
    const int notesFor[] = { 36, 38, 42, 46, 39 };
    std::vector<Note> out;
    int row = 0, step = 0;
    for (const char* p = hits; *p; ++p)
    {
        if (*p == '|') { ++row; step = 0; continue; }
        if (*p != '.' && *p != '-')
        {
            const int v = *p == 'X' ? 120 : *p == 'x' ? (int) vel : *p == 'o' ? 60 : (int) vel;
            for (int b = 0; b < bars; ++b)
                out.push_back ({ notesFor[row], b * 4.0 + step * 0.25, 0.25, v });
        }
        ++step;
    }
    return out;
}

// a bar per chord; each chord as semitones above the key's root
static std::vector<Note> chords (const std::vector<std::vector<int>>& prog, int baseNote, bool stabs)
{
    std::vector<Note> out;
    for (size_t bar = 0; bar < prog.size(); ++bar)
        for (int iv : prog[bar])
        {
            if (stabs)
                for (double b : { 0.0, 1.5, 2.5 }) out.push_back ({ baseNote + iv, bar * 4.0 + b, 0.45, 92 });
            else
                out.push_back ({ baseNote + iv, bar * 4.0, 3.9, 84 });
        }
    return out;
}

static std::vector<Note> line (const std::vector<std::pair<double, int>>& steps, int baseNote, double len, int vel = 100)
{
    std::vector<Note> out;
    for (auto [b, iv] : steps) out.push_back ({ baseNote + iv, b, len, vel });
    return out;
}

static std::vector<Note> arp (const std::vector<std::vector<int>>& prog, int baseNote, double step)
{
    std::vector<Note> out;
    for (size_t bar = 0; bar < prog.size(); ++bar)
    {
        auto c = prog[bar];
        std::vector<int> up { c[0], c[1], c[2], c[0] + 12 };
        int i = 0;
        for (double b = 0; b < 4 - 1e-9; b += step, ++i)
            out.push_back ({ baseNote + up[(size_t) i % up.size()], bar * 4.0 + b, step * 0.9, i % 4 == 0 ? 105 : 82 });
    }
    return out;
}

int main (int argc, char** argv)
{
    if (argc < 4) { std::printf ("usage: roomtone_make_loops <presets> <library> <out>\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    juce::File presets (argv[1]), out (argv[3]);
    roomtone::Studio::setSoundsFolder (argv[1]);
    if (! roomtone::Studio::setSampleLibrary (argv[2])) std::printf ("warning: no sample library\n");
    out.createDirectory();

    // minor i-VI-III-VII and major I-V-vi-IV, in A minor / C major (the studio moves them to the song's key)
    const std::vector<std::vector<int>> minorProg { { 0, 3, 7 }, { -4, 0, 3 }, { 3, 7, 10 }, { -2, 2, 5 } };
    const std::vector<std::vector<int>> majorProg { { 0, 4, 7 }, { 7, 11, 14 }, { 9, 12, 16 }, { 5, 9, 12 } };
    const std::vector<std::vector<int>> soulProg { { 0, 4, 7, 11 }, { 9, 12, 16, 19 }, { 2, 5, 9, 12 }, { 7, 11, 14, 17 } };

    std::vector<Loop> loops;
    struct G { const char* name; double bpm; const char* hits; };
    const G grooves[] = {
        { "Rock Beat", 110, "x.......x.......|....x.......x...|x.x.x.x.x.x.x.x.|................|................" },
        { "Hip-Hop Beat", 90, "x......x..x.....|....X.......X...|x.x.x.x.x.x.xox.|................|................" },
        { "House Beat", 124, "x...x...x...x...|................|..x...x...x...x.|..o...o...o...o.|....x.......x..." },
        { "Trap Beat", 140, "x.........x.....|........X.......|xxxxxxxxxoxoxxxx|................|........x......." },
        { "Funk Beat", 100, "x..x..x...x.x...|....x..o.o..x..o|xxxxxxxxxxxxxxxx|................|................" },
        { "Half-Time Beat", 80, "x.........x.....|........X.......|x.x.x.x.x.x.x.x.|..............o.|................" },
        { "Breakbeat", 96, "x.x.......xx....|....x..o.o..x...|x.x.x.x.x.x.x.x.|................|................" },
        { "Disco Beat", 118, "x...x...x...x...|....x.......x...|x.x.x.x.x.x.x.x.|..o...o...o...o.|................" } };
    for (auto& g : grooves)
        for (const char* kit : { "Tight Dry Kit", "Big Room Kit", "Lo-Fi Kit" })
            loops.push_back ({ std::string (g.name) + " - " + kit, "Drums", std::string ("Percussion/") + kit, g.bpm, 2, -1, false, drums (g.hits, 2) });

    for (auto [sound, octave] : { std::pair { "Synth-Bass/Analog Fat Bass", 33 }, std::pair { "Bass Guitars/Finger Bass Warm", 33 },
                                  std::pair { "Synth-Bass/Acid Line", 45 } })
    {
        const std::string sn = juce::File (sound).getFileName().toStdString();
        loops.push_back ({ "Root Pulse Bass - " + sn, "Bass", sound, 120, 4, 9, true,
                           [&] { std::vector<Note> v; const int r[] = { 0, -4, 3, -2 };
                                 for (int bar = 0; bar < 4; ++bar) for (int e = 0; e < 8; ++e) v.push_back ({ octave + 12 + r[bar], bar * 4 + e * 0.5, 0.4, e % 2 ? 80 : 108 });
                                 return v; }() });
        loops.push_back ({ "Funk Bass - " + sn, "Bass", sound, 100, 2, 9, true,
                           line ({ { 0, 0 }, { 0.75, 12 }, { 1.5, 0 }, { 2, 3 }, { 2.5, 5 }, { 3, 7 }, { 3.5, 10 },
                                   { 4, 0 }, { 4.75, 12 }, { 5.5, 0 }, { 6, 7 }, { 6.75, 5 }, { 7, 3 }, { 7.5, -2 } }, octave + 12, 0.35) });
        loops.push_back ({ "Octave Bass - " + sn, "Bass", sound, 124, 2, 0, false,
                           [&] { std::vector<Note> v; for (int s = 0; s < 16; ++s) v.push_back ({ octave + 15 + (s % 2 ? 12 : 0) + (s >= 8 ? 5 : 0), s * 0.5, 0.4, 100 }); return v; }() });
    }

    for (auto sound : { "Pianos/Felt Piano", "Pads Warm/Analog Warmth", "Electric Pianos/Classic Rhodes", "Strings/Full String Section" })
    {
        const std::string sn = juce::File (sound).getFileName().toStdString();
        const bool pad = juce::String (sound).contains ("Pads") || juce::String (sound).contains ("Strings");
        loops.push_back ({ "Minor Progression - " + sn, "Chords", sound, 90, 4, 9, true, chords (minorProg, 57, false) });
        loops.push_back ({ "Pop Progression - " + sn, "Chords", sound, 110, 4, 0, false, chords (majorProg, 60, ! pad) });
        if (! pad) loops.push_back ({ "Soul Sevenths - " + sn, "Chords", sound, 84, 4, 0, false, chords (soulProg, 60, false) });
    }

    for (auto sound : { "Plucks/Analog Pluck", "Plucks/Glass Pluck", "Electric Pianos/Bell EP" })
    {
        const std::string sn = juce::File (sound).getFileName().toStdString();
        loops.push_back ({ "Minor Arp 16ths - " + sn, "Arps & Melodies", sound, 120, 4, 9, true, arp (minorProg, 69, 0.25) });
        loops.push_back ({ "Pop Arp 8ths - " + sn, "Arps & Melodies", sound, 110, 4, 0, false, arp (majorProg, 72, 0.5) });
    }
    loops.push_back ({ "Pentatonic Hook - Glass Pluck", "Arps & Melodies", "Plucks/Glass Pluck", 100, 2, 9, true,
                       line ({ { 0, 12 }, { 0.5, 15 }, { 1, 17 }, { 1.5, 19 }, { 2.5, 17 }, { 3, 15 }, { 4, 12 }, { 4.5, 10 }, { 5, 12 }, { 6, 7 }, { 7, 10 } }, 57, 0.45) });

    juce::Array<juce::var> index;
    juce::FlacAudioFormat flac;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    int made = 0;
    for (auto& l : loops)
    {
        const auto soundFile = presets.getChildFile (l.sound + ".json");
        if (! soundFile.existsAsFile()) { std::printf ("  missing sound %s\n", l.sound.c_str()); continue; }
        roomtone::Studio st;
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("roomtone_loop");
        tmp.createDirectory();
        st.newProject (tmp.getChildFile ("loop.roomtone").getFullPathName().toStdString());
        st.setTempo (l.bpm);
        int t = st.addInstrumentTrack ("Loop", soundFile.getFullPathName().toStdString());
        const double beats = l.bars * 4.0;
        // two cycles: the second one starts with the first one's ringing notes, so it loops without a gap
        std::vector<Note> twice = l.notes;
        for (auto n : l.notes) { n.startBeat += beats; twice.push_back (n); }
        st.addMidiRegion (t, 0, beats * 2, twice);
        auto wav = tmp.getChildFile ("loop.wav");
        if (! st.renderTo (wav.getFullPathName().toStdString())) { std::printf ("  render failed: %s\n", l.name.c_str()); continue; }
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (wav));
        if (! r) continue;
        const double sr = r->sampleRate;
        const auto start = (juce::int64) std::llround (60.0 / l.bpm * beats * sr);
        const int len = (int) std::llround (60.0 / l.bpm * beats * sr);
        juce::AudioBuffer<float> b ((int) r->numChannels, len);
        r->read (&b, 0, len, start, true, true);
        // seamless wrap: the last 20 ms crossfade into the audio that leads into the loop's start (from the first
        // cycle), so the end runs straight on into the beginning, even for held, free-running sounds
        const int xf = (int) (0.02 * sr);
        juce::AudioBuffer<float> lead ((int) r->numChannels, xf);
        r->read (&lead, 0, xf, start - xf, true, true);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < xf; ++i)
            {
                const float w = (float) i / xf;
                auto* d = b.getWritePointer (ch, len - xf);
                d[i] = d[i] * (1 - w) + lead.getSample (ch, i) * w;
            }
        const float peak = b.getMagnitude (0, len);
        if (peak < 1e-4f) { std::printf ("  silent: %s\n", l.name.c_str()); continue; }
        b.applyGain (juce::jmin (4.0f, juce::Decibels::decibelsToGain (-1.0f) / peak));   // peak -1 dBFS
        const auto file = out.getChildFile (juce::File::createLegalFileName (l.category)).getChildFile (juce::File::createLegalFileName (l.name) + ".flac");
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        {
            std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (new juce::FileOutputStream (file), sr, (unsigned) b.getNumChannels(), 16, {}, 5));
            if (! w) continue;
            w->writeFromAudioSampleBuffer (b, 0, len);
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("file", file.getRelativePathFrom (out).replaceCharacter ('\\', '/'));
        o->setProperty ("name", juce::String (l.name));
        o->setProperty ("category", juce::String (l.category));
        o->setProperty ("bpm", l.bpm);
        o->setProperty ("beats", beats);
        o->setProperty ("root", l.root);
        o->setProperty ("minor", l.minor);
        index.add (juce::var (o));
        ++made;
        std::printf ("  %-48s %3.0f bpm  %d bars\n", l.name.c_str(), l.bpm, l.bars);
    }
    out.getChildFile ("loops.json").replaceWithText (juce::JSON::toString (juce::var (index)));
    std::printf ("%d loops\n", made);
    return made > 0 ? 0 : 1;
}
