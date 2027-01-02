// Headless check of the studio engine: builds a short song (drums-free synth track + an audio track), mixes it,
// renders it offline and checks the result is real audio of the right length and level. Exit code 0 = pass.
#include <juce_audio_processors/juce_audio_processors.h>
#include "Studio.h"
#include "HostedPlugin.h"
#include "BlendaPlugin.h"
#include "LiveSync.h"
#include "LivePlayPlugin.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <cstdio>

static int checks = 0, failed = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failed; std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static juce::File writeSine (const juce::File& f, double hz, double secs, double sr = 48000)
{
    juce::AudioBuffer<float> b (2, (int) (secs * sr));
    for (int i = 0; i < b.getNumSamples(); ++i)
        b.setSample (0, i, 0.3f * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / sr)),
        b.setSample (1, i, b.getSample (0, i));
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("roomtone_check");
    dir.deleteRecursively();
    dir.createDirectory();
    {
        roomtone::Studio st;
        st.newProject (dir.getChildFile ("song.tracktionedit").getFullPathName().toStdString());
        st.setTempo (120);
        CHECK (std::abs (st.tempo() - 120) < 1e-6);
        st.setTimeSignature (4, 4);
        st.setKey (9, true);   // A minor

        int keys = st.addInstrumentTrack ("Keys");
        std::vector<roomtone::Note> chords;
        for (int bar = 0; bar < 2; ++bar)
            for (int p : { 57, 60, 64 })
                chords.push_back ({ p, bar * 4.0, 3.5, 90 });
        CHECK (st.addMidiRegion (keys, 0, 8, chords));

        int vox = st.addAudioTrack ("Vocal");
        auto wav = writeSine (dir.getChildFile ("tone.wav"), 440, 2.0);
        CHECK (st.addAudioRegion (vox, wav.getFullPathName().toStdString(), 1.0));
        st.setTrackVolumeDb (vox, -6);
        st.setTrackPan (vox, 0.3f);
        CHECK (st.numTracks() == 2);
        CHECK (st.lengthSeconds() >= 3.9);

        // transitions: listed with the loops; a riser follows the tempo, an impact plays as it is
        if (roomtone::Studio::setTransitionsFolder ("/home/claude/Transitions"))
        {
            roomtone::Studio tr;
            tr.newProject (dir.getChildFile ("tr.roomtone").getFullPathName().toStdString());
            tr.setTempo (100);
            const int t = tr.addAudioTrack ("Transitions");
            const roomtone::LoopEntry* riser = nullptr; const roomtone::LoopEntry* boom = nullptr;
            auto all = roomtone::Studio::loops();
            int n = 0;
            for (auto& l : all) if (l.transition) { ++n; if (l.name == "Noise Riser 2 bars") riser = &l; if (l.name == "Impact Boom") boom = &l; }
            std::printf ("  transitions: %d\n", n);
            CHECK (n >= 30 && riser && boom && riser->endsOnDrop && boom->oneShot && riser->root == -1);
            if (riser && boom)
            {
                CHECK (tr.addLoop (t, *riser, 0.0) && tr.addLoop (t, *boom, 4.8));
                auto rs = tr.regions (t);
                CHECK (rs.size() == 2);
                if (rs.size() == 2)
                {
                    std::printf ("  riser at 100 BPM: %.2f s (2 bars = 4.80), impact %.2f s (as made: %.2f)\n", rs[0].length, rs[1].length, boom->seconds);
                    CHECK (std::abs (rs[0].length - 4.8) < 0.02 && std::abs (rs[1].length - boom->seconds) < 0.05);
                }
            }
        }

        {
            // effects on one region only: the first copy goes through the effect, the second doesn't
            roomtone::Studio ce;
            ce.newProject (dir.getChildFile ("ce.roomtone").getFullPathName().toStdString());
            const int t = ce.addAudioTrack ("Loops");
            auto tone = writeSine (dir.getChildFile ("ce440.wav"), 440, 2.0);
            CHECK (ce.addAudioRegion (t, tone.getFullPathName().toStdString(), 0.0) && ce.addAudioRegion (t, tone.getFullPathName().toStdString(), 3.0));
            const auto rs = ce.regions (t);
            const int key = rs.size() == 2 ? ce.clipEffectsKey (rs[0].id) : 0;
            CHECK (key <= roomtone::Studio::firstClipKey);
            CHECK (ce.addTrackEffect (key, "tremolo") == 0 && ce.numClipEffects (rs[0].id) == 1 && ce.numClipEffects (rs[1].id) == 0);
            CHECK (ce.trackEffects (t).empty());   // the track itself has none
            auto o = dir.getChildFile ("ce.wav");
            CHECK (ce.renderTo (o.getFullPathName().toStdString()));
            juce::AudioFormatManager f2; f2.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rr (f2.createReaderFor (o));
            juce::AudioBuffer<float> b (2, (int) rr->lengthInSamples);
            rr->read (&b, 0, (int) rr->lengthInSamples, 0, true, true);
            const int sr = (int) rr->sampleRate;
            auto wobble = [&] (double at) {   // how much the level moves over a second (tremolo makes it move)
                float lo = 1e9f, hi = 0;
                for (int k = 0; k < 20; ++k) { const float v = b.getRMSLevel (0, (int) ((at + k * 0.05) * sr), sr / 50); lo = std::min (lo, v); hi = std::max (hi, v); }
                return hi > 0 ? (hi - lo) / hi : 0.0f; };
            std::printf ("  clip effect: level moves %.2f on the first copy, %.2f on the second\n", wobble (0.4), wobble (3.4));
            CHECK (wobble (0.4) > 0.2f && wobble (3.4) < 0.05f);
        }

        {
            // effects on one MIDI clip only: they sit on the track but act only while that clip plays
            roomtone::Studio mc;
            mc.newProject (dir.getChildFile ("mce.roomtone").getFullPathName().toStdString());
            const int t = mc.addInstrumentTrack ("Keys");
            CHECK (mc.addMidiRegion (t, 0, 4, { { 60, 0, 4, 100 } }) && mc.addMidiRegion (t, 6, 4, { { 60, 0, 4, 100 } }));   // 0-2 s and 3-5 s
            const auto rs = mc.regions (t);
            const int key = rs.size() == 2 ? mc.clipEffectsKey (rs[0].id) : 0;
            CHECK (key <= roomtone::Studio::firstClipKey);
            CHECK (mc.addTrackEffect (key, "tremolo") == 0 && mc.numClipEffects (rs[0].id) == 1 && mc.numClipEffects (rs[1].id) == 0);
            CHECK (mc.trackEffects (t).empty() && mc.trackEffects (key).size() == 1);
            auto o = dir.getChildFile ("mce.wav");
            CHECK (mc.renderTo (o.getFullPathName().toStdString()));
            juce::AudioFormatManager f2; f2.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rr (f2.createReaderFor (o));
            juce::AudioBuffer<float> b (2, (int) rr->lengthInSamples);
            rr->read (&b, 0, (int) rr->lengthInSamples, 0, true, true);
            const int sr = (int) rr->sampleRate;
            auto wobble = [&] (double at) {
                float lo = 1e9f, hi = 0;
                for (int k = 0; k < 20; ++k) { const float v = b.getRMSLevel (0, (int) ((at + k * 0.05) * sr), sr / 50); lo = std::min (lo, v); hi = std::max (hi, v); }
                return hi > 0 ? (hi - lo) / hi : 0.0f; };
            std::printf ("  MIDI clip effect: level moves %.2f on the first clip, %.2f on the second (level %.3f)\n", wobble (0.4), wobble (3.4), b.getRMSLevel (0, (int) (3.4 * sr), sr));
            CHECK (wobble (0.4) > 0.2f && wobble (3.4) < 0.05f && b.getRMSLevel (0, (int) (3.4 * sr), sr) > 0.01f);
        }

        {
            // the song's key from its notes: A minor chords -> A minor
            roomtone::Studio kd;
            kd.newProject (dir.getChildFile ("key.roomtone").getFullPathName().toStdString());
            const int t = kd.addInstrumentTrack ("Keys");
            CHECK (kd.addMidiRegion (t, 0, 16, { { 57, 0, 4, 100 }, { 60, 0, 4, 100 }, { 64, 0, 4, 100 },     // Am
                                                 { 53, 4, 4, 100 }, { 57, 4, 4, 100 }, { 60, 4, 4, 100 },     // F
                                                 { 52, 8, 4, 100 }, { 56, 8, 4, 100 }, { 59, 8, 4, 100 },     // E
                                                 { 57, 12, 4, 100 }, { 60, 12, 4, 100 }, { 64, 12, 4, 100 }, { 45, 0, 16, 100 } }));
            int root = -1; bool minor = false;
            const bool found = kd.detectKey (root, minor);
            std::printf ("  song key detected: %s root %d %s\n", found ? "yes" : "no", root, minor ? "minor" : "major");
            CHECK (found && root == 9 && minor);

            // a warped pad follows the tempo, and Tune keeps its length
            const int pt = kd.addPadTrack ("Pads");
            auto tone = writeSine (dir.getChildFile ("warp440.wav"), 440, 2.0);
            CHECK (kd.loadPad (pt, 0, tone.getFullPathName().toStdString()));
            kd.setTempo (120);
            auto ps = kd.pad (pt, 0);
            ps.warp = true; ps.bpm = 120; ps.pitch = 12;
            CHECK (kd.setPad (pt, 0, ps));
            const double atSame = kd.padSeconds (pt, 0);
            kd.setTempo (60);
            for (int i = 0; i < 10; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            const double atHalf = kd.padSeconds (pt, 0);
            std::printf ("  warped pad: %.2f s at its own tempo (+12 st), %.2f s at half the tempo\n", atSame, atHalf);
            CHECK (std::abs (atSame - 2.0) < 0.15 && std::abs (atHalf - 4.0) < 0.25);

            // and its pitch stays put: a 440 Hz tone tuned +12 plays at 880 Hz, stretched to the slower tempo (a song with just the pad)
            roomtone::Studio pp;
            pp.newProject (dir.getChildFile ("padpitch.roomtone").getFullPathName().toStdString());
            const int pt2 = pp.addPadTrack ("Pads");
            CHECK (pp.loadPad (pt2, 0, tone.getFullPathName().toStdString()));
            pp.setTempo (60);
            auto q = pp.pad (pt2, 0); q.warp = true; q.bpm = 120; q.pitch = 12;
            CHECK (pp.setPad (pt2, 0, q));
            CHECK (pp.addMidiRegion (pt2, 0, 4, { { 36, 0, 4, 110 } }));
            auto o = dir.getChildFile ("warp-pitch.wav");
            CHECK (pp.renderTo (o.getFullPathName().toStdString()));
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rr (fm.createReaderFor (o));
            juce::AudioBuffer<float> b (2, (int) rr->lengthInSamples);
            rr->read (&b, 0, (int) rr->lengthInSamples, 0, true, true);
            const int sr = (int) rr->sampleRate;
            int crossings = 0, last = 0;
            for (int i = (int) (1.0 * sr) + 1; i < (int) (1.5 * sr); ++i) if ((b.getSample (0, i - 1) < 0) != (b.getSample (0, i) < 0)) ++crossings;
            for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > 0.01f) last = i;
            const double hz = crossings / 2.0 / 0.5;
            std::printf ("  warped pad: %.0f Hz for %.2f s (want 880 Hz for 4 s: Tune +12 at half the tempo, not sped up)\n", hz, last / (double) sr);
            CHECK (std::abs (hz - 880) < 25 && std::abs (last / (double) sr - 4.0) < 0.3);
        }

        {
            // the mixdown is what you hear: a muted track stays out of it
            roomtone::Studio mu;
            mu.newProject (dir.getChildFile ("mute.roomtone").getFullPathName().toStdString());
            const int t = mu.addInstrumentTrack ("Keys");
            CHECK (mu.addMidiRegion (t, 0, 4, { { 60, 0, 4, 110 } }));
            const int t2 = mu.addInstrumentTrack ("Lead");
            CHECK (mu.addMidiRegion (t2, 8, 4, { { 72, 0, 4, 110 } }));   // later in the song
            auto lvl = [&] (const char* name) {
                auto f = dir.getChildFile (name);
                mu.renderTo (f.getFullPathName().toStdString());
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
                if (! r) return -1.0f;
                juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                return b.getMagnitude (0, 0, (int) (1.5 * r->sampleRate)); };   // the first track's part
            const float on = lvl ("mute-on.wav");
            mu.setTrackMute (t, true);
            const float off = lvl ("mute-off.wav");
            std::printf ("  mixdown: first part %.3f with the track, %.4f with it muted (other track still there)\n", on, off);
            CHECK (on > 0.05f && off >= 0 && off < 0.001f);
        }

        {
            // a bus: two tracks play into it, its effects and mute work on both, and it can't loop back
            roomtone::Studio bu;
            bu.newProject (dir.getChildFile ("bus.roomtone").getFullPathName().toStdString());
            const int a = bu.addInstrumentTrack ("Keys"), b = bu.addInstrumentTrack ("Lead");
            CHECK (bu.addMidiRegion (a, 0, 8, { { 60, 0, 8, 110 } }) && bu.addMidiRegion (b, 0, 8, { { 67, 0, 8, 110 } }));
            const int bus = bu.addBusTrack ("Music bus");
            CHECK (bu.isBus (bus) && ! bu.isBus (a) && bu.trackInfo (bus).bus);
            CHECK (bu.setTrackOutput (a, bus) && bu.setTrackOutput (b, bus) && bu.trackOutput (a) == bus && bu.trackInfo (b).output == bus);
            CHECK (! bu.setTrackOutput (bus, bus) && ! bu.setTrackOutput (a, b));   // not into itself, not into a non-bus
            const int bus2 = bu.addBusTrack ("Second bus");
            CHECK (bu.setTrackOutput (bus2, bus) && ! bu.setTrackOutput (bus, bus2));   // no loop: bus2 -> bus -> bus2
            CHECK (! bu.setTrackArmed (bus, true));
            auto lvl = [&] (const char* name) {
                auto f = dir.getChildFile (name);
                bu.renderTo (f.getFullPathName().toStdString());
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
                if (! r) return -1.0f;
                juce::AudioBuffer<float> buf (2, (int) r->lengthInSamples);
                r->read (&buf, 0, (int) r->lengthInSamples, 0, true, true);
                return buf.getRMSLevel (0, (int) (0.5 * r->sampleRate), (int) (2 * r->sampleRate)); };
            const float through = lvl ("bus-on.wav");
            bu.setTrackMute (bus, true);
            const float mutedBus = lvl ("bus-muted.wav");
            bu.setTrackMute (bus, false);
            bu.setTrackVolumeDb (bus, -12);
            const float quieter = lvl ("bus-12.wav");
            std::printf ("  bus: %.3f through it, %.4f with the bus muted, %.3f at -12 dB\n", through, mutedBus, quieter);
            CHECK (through > 0.02f && mutedBus < 0.002f && std::abs (quieter / through - 0.25f) < 0.05f);
            CHECK (bu.addTrackEffect (bus, "tremolo") == 0 && bu.trackEffects (bus).size() == 1);
            CHECK (bu.addTrackEffect (roomtone::Studio::masterTrack, "tremolo") >= 0);   // and the master takes effects too
        }

        {
            // following an MPC's MIDI clock: its tempo, start and stop, and a song-position jump
            roomtone::Studio ck;
            ck.newProject (dir.getChildFile ("clock.roomtone").getFullPathName().toStdString());
            ck.setTempo (120);
            ck.setFollowMidiClock (true);
            const double bpm = 92.0, gap = 60.0 / (bpm * 24);
            double t = 100.0;
            for (int i = 0; i < 120; ++i, t += gap + (i % 2 ? 0.0003 : -0.0003))   // a little jitter, like USB MIDI
                ck.handleClockMessage (juce::MidiMessage (0xf8), t, "MPC One G2");
            ck.handleClockMessage (juce::MidiMessage (0xf2, 16 & 127, 0), t, "MPC One G2");   // song position: 16 sixteenths = bar 2
            ck.applyMidiClock();
            std::printf ("  MIDI clock: song at %.1f BPM (sent %.1f), position %.2f s, from %s\n", ck.tempo(), bpm, ck.position(), ck.midiClockSource().c_str());
            CHECK (std::abs (ck.tempo() - bpm) < 0.15 && std::abs (ck.position() - ck.beatsToSeconds (4)) < 0.01 && ck.midiClockSource() == "MPC One G2");
        }

        {
            // MIDI channel per track: channel 1 plays Keys, channel 2 Bass, whatever is selected; saved with the song
            roomtone::Studio mc;
            auto f = dir.getChildFile ("chan.roomtone");
            mc.newProject (f.getFullPathName().toStdString());
            const int k = mc.addInstrumentTrack ("Keys"), b = mc.addInstrumentTrack ("Bass"), au = mc.addAudioTrack ("Vox");
            mc.giveTracksMidiChannels();
            for (int i = 0; i < 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);   // the inputs appear a moment later
            mc.setLiveTrack (b);
            const auto c1 = mc.tracksOnMidiChannel (1), c2 = mc.tracksOnMidiChannel (2), c3 = mc.tracksOnMidiChannel (3);
            std::printf ("  MIDI channels: ch1 -> %d track(s), ch2 -> %d, ch3 -> %d (Keys ch %d, Bass ch %d, Vox ch %d)\n",
                         (int) c1.size(), (int) c2.size(), (int) c3.size(), mc.trackMidiChannel (k), mc.trackMidiChannel (b), mc.trackMidiChannel (au));
            CHECK (mc.trackMidiChannel (k) == 1 && mc.trackMidiChannel (b) == 2 && mc.trackMidiChannel (au) == 0);
            CHECK (c1 == std::vector<int> { k } && c2 == std::vector<int> { b } && c3.empty());
            mc.setTrackMidiChannel (k, 0);   // back to "when selected"
            CHECK (mc.tracksOnMidiChannel (1).empty());
            mc.setTrackMidiChannel (k, 5);
            CHECK (mc.save());
            roomtone::Studio again;
            CHECK (again.openProject (f.getFullPathName().toStdString()));
            for (int i = 0; i < 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            CHECK (again.trackMidiChannel (0) == 5 && again.tracksOnMidiChannel (5) == std::vector<int> { 0 });
        }

        {
            // MPC channels route themselves: a new channel from the MPC makes its own track; a keyboard's doesn't
            roomtone::Studio au;
            au.newProject (dir.getChildFile ("auto.roomtone").getFullPathName().toStdString());
            const int keys = au.addInstrumentTrack ("Keys");
            au.setTrackMidiChannel (keys, 1);
            int made = -1, madeCh = 0;
            au.onAutoTrack = [&] (int t, int ch) { made = t; madeCh = ch; };
            au.setAutoMpcChannels (true);
            au.handleAutoChannelNote (1, "MPC One G2 Port 1");   // channel 1 already has Keys: nothing new
            au.handleAutoChannelNote (5, "Some Keyboard");       // not an MPC: nothing
            au.applyMidiClock();
            CHECK (au.numTracks() == 1 && made < 0);
            au.handleAutoChannelNote (5, "MPC One G2 Port 1");
            au.handleAutoChannelNote (5, "MPC One G2 Port 1");   // the same channel again: still one track
            au.applyMidiClock();
            au.handleAutoChannelNote (5, "MPC One G2 Port 1");
            au.applyMidiClock();
            std::printf ("  MPC auto channels: %d tracks, new one '%s' on channel %d\n", au.numTracks(),
                         made >= 0 ? au.trackInfo (made).name.c_str() : "-", made >= 0 ? au.trackMidiChannel (made) : 0);
            CHECK (au.numTracks() == 2 && made == 1 && madeCh == 5 && au.trackMidiChannel (1) == 5 && au.trackInfo (1).name == "MPC ch 5");
        }

        {
            // plug-in delay compensation: the same click on two tracks, one through a lookahead limiter, still lines up
            auto click = dir.getChildFile ("click.wav");
            {
                juce::AudioBuffer<float> c (1, 48000); c.clear();
                for (int i = 0; i < 48; ++i) c.setSample (0, 4800 + i, 0.9f);   // a 1 ms click at 0.1 s
                click.deleteFile();
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (click), 48000, 1, 24, {}, 0));
                w->writeFromAudioSampleBuffer (c, 0, c.getNumSamples());
            }
            roomtone::Studio pd;
            pd.newProject (dir.getChildFile ("pdc.roomtone").getFullPathName().toStdString());
            const int a = pd.addAudioTrack ("Dry"), b = pd.addAudioTrack ("Limited");
            CHECK (pd.addAudioRegion (a, click.getFullPathName().toStdString(), 0.5) && pd.addAudioRegion (b, click.getFullPathName().toStdString(), 0.5));
            pd.setTrackPan (a, -1); pd.setTrackPan (b, 1);
            CHECK (pd.addTrackEffect (b, "limit6") >= 0);
            auto onsets = [&] (const char* name, double& l, double& r) {
                auto f = dir.getChildFile (name);
                pd.renderTo (f.getFullPathName().toStdString());
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
                juce::AudioBuffer<float> buf (2, (int) rd->lengthInSamples);
                rd->read (&buf, 0, (int) rd->lengthInSamples, 0, true, true);
                l = r = -1;
                for (int i = 0; i < buf.getNumSamples(); ++i)
                {
                    if (l < 0 && std::abs (buf.getSample (0, i)) > 0.05f) l = i * 1000.0 / rd->sampleRate;
                    if (r < 0 && std::abs (buf.getSample (1, i)) > 0.05f) r = i * 1000.0 / rd->sampleRate;
                }
            };
            double l = 0, r = 0;
            onsets ("pdc.wav", l, r);
            std::printf ("  delay compensation: dry click at %.2f ms, through the limiter %.2f ms\n", l, r);
            CHECK (l > 0 && r > 0 && std::abs (l - r) < 0.3);
            // nudge: the dry track 10 ms later, then 10 ms earlier, than the other
            pd.setTrackNudgeMs (a, 10);
            double l2 = 0, r2 = 0; onsets ("nudge-late.wav", l2, r2);
            pd.setTrackNudgeMs (a, -10);
            double l3 = 0, r3 = 0; onsets ("nudge-early.wav", l3, r3);
            std::printf ("  nudge: +10 ms -> %.2f ms after the other track, -10 ms -> %.2f ms (want +10, -10)\n", l2 - r2, l3 - r3);
            CHECK (std::abs ((l2 - r2) - 10) < 0.3 && std::abs ((l3 - r3) + 10) < 0.3 && pd.trackNudgeMs (a) == -10);
            CHECK (pd.trackEffects (a).empty());   // hidden from the effects list
            pd.setTrackNudgeMs (a, 0);
        }

        {
            // open-ended punch: the take runs until you stop; then the range ends there and the playhead waits at the pre-roll
            roomtone::Studio pu;
            pu.newProject (dir.getChildFile ("punch.roomtone").getFullPathName().toStdString());
            pu.setTempo (120);   // a bar = 2 s
            pu.addAudioTrack ("Vox");
            pu.setLoop (false, 8.0, 12.0);
            pu.setPunch (true);
            CHECK (pu.punchOpenEnded());
            pu.record();
            const double openEnd = pu.loopEnd();
            pu.stop();
            pu.finishPunchTake (21.5);   // the take went on past the old range, to 21.5 s
            std::printf ("  open punch: range opened to %.0f s while recording, then %.1f-%.1f s; playhead at %.1f s\n",
                         openEnd, pu.loopStart(), pu.loopEnd(), pu.position());
            CHECK (openEnd > 1000 && std::abs (pu.loopStart() - 8.0) < 1e-6 && std::abs (pu.loopEnd() - 21.5) < 1e-6);
            CHECK (std::abs (pu.position() - 6.0) < 1e-6);   // one bar of pre-roll before the punch-in
            pu.setPunchOpenEnded (false);   // the fixed range, as before: it stays, the playhead still comes back
            pu.record();
            CHECK (std::abs (pu.loopEnd() - 21.5) < 1e-6);
            pu.stop();
            pu.finishPunchTake (30.0);
            CHECK (std::abs (pu.loopEnd() - 21.5) < 1e-6 && std::abs (pu.position() - 6.0) < 1e-6);
        }

        {
            // swing per track: the off-beat 1/16 plays late, the notes themselves don't move
            auto onsetAfter = [&] (const juce::File& f, double from) {
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rr (fm.createReaderFor (f));
                juce::AudioBuffer<float> b (2, (int) rr->lengthInSamples);
                rr->read (&b, 0, (int) rr->lengthInSamples, 0, true, true);
                const int sr = (int) rr->sampleRate;
                for (int i = (int) (from * sr); i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > 0.02f) return i / (double) sr;
                return -1.0; };
            roomtone::Studio sw;
            sw.newProject (dir.getChildFile ("swing.roomtone").getFullPathName().toStdString());
            sw.setTempo (120);
            const int t = sw.addInstrumentTrack ("Keys");
            CHECK (sw.addMidiRegion (t, 0, 4, { { 72, 0.25, 0.1, 110 } }));   // the off-beat 1/16
            auto straight = dir.getChildFile ("swing0.wav"), swung = dir.getChildFile ("swing75.wav");
            CHECK (sw.renderTo (straight.getFullPathName().toStdString()));
            sw.setTrackSwing (t, 75, 16);
            CHECK (sw.trackSwing (t) == 75 && sw.trackSwingGrid (t) == 16);
            CHECK (sw.renderTo (swung.getFullPathName().toStdString()));
            const double a = onsetAfter (straight, 0.0), b2 = onsetAfter (swung, 0.0);
            std::printf ("  swing 75%% on 1/16: off-beat at %.3f s straight, %.3f s swung (want +0.062)\n", a, b2);
            CHECK (a > 0 && std::abs ((b2 - a) - 0.0625) < 0.008);
            CHECK (sw.regionNotes (sw.regions (t)[0].id)[0].startBeat == 0.25);   // the note didn't move
        }

        {
            // automation: volume drawn down to silence halfway, pan hard left; saved; Blenda's knobs are listed
            const auto song = dir.getChildFile ("auto.roomtone");
            auto tone = writeSine (dir.getChildFile ("auto440.wav"), 440, 4.0);
            {
                roomtone::Studio a;
                a.newProject (song.getFullPathName().toStdString());
                const int t = a.addAudioTrack ("Auto");
                CHECK (a.addAudioRegion (t, tone.getFullPathName().toStdString(), 0.0));
                const auto ps = a.automationParams (t);
                CHECK (ps.size() >= 2 && ps[0].id == "volume" && ps[1].id == "pan");
                const float unity = a.automationValue (t, "volume");
                CHECK (a.addAutomationPoint (t, "volume", 1.5, unity) >= 0);
                CHECK (a.addAutomationPoint (t, "volume", 2.0, 0.0f) >= 0);
                CHECK (a.automation (t, "volume").size() == 3);   // a start point where the fader was, then the two
                std::printf ("  automation: volume at 0 = %s, at the end = %s\n", a.automationText (t, "volume", unity).c_str(),
                             a.automationText (t, "volume", 0.0f).c_str());
                CHECK (a.addAutomationPoint (t, "pan", 0.0, 0.0f) >= 0);   // 0 = hard left
                a.showAutomation (t, "volume");
                CHECK (a.automationParams (t)[0].hasPoints);
                const int moved = a.moveAutomationPoint (t, "volume", 1, 1.4, unity);
                CHECK (moved == 1 && std::abs (a.automation (t, "volume")[1].time - 1.4) < 0.01);
                const int bt = a.addFullBlendaTrack ("Blenda");
                int blendaKnobs = 0;
                for (auto& p : a.automationParams (bt)) if (p.group == "Blenda") ++blendaKnobs;
                std::printf ("  automation: %d of Blenda's knobs can be automated\n", blendaKnobs);
                CHECK (blendaKnobs > 50);
                CHECK (a.save());
            }
            roomtone::Studio a;
            CHECK (a.openProject (song.getFullPathName().toStdString()));
            CHECK (a.automation (0, "volume").size() == 3 && a.shownAutomation (0) == "volume");
            auto o = dir.getChildFile ("auto.wav");
            CHECK (a.renderTo (o.getFullPathName().toStdString()));
            juce::AudioFormatManager f2; f2.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rr (f2.createReaderFor (o));
            juce::AudioBuffer<float> b (2, (int) rr->lengthInSamples);
            rr->read (&b, 0, (int) rr->lengthInSamples, 0, true, true);
            const int sr = (int) rr->sampleRate;
            const float l1 = b.getRMSLevel (0, sr / 2, sr / 2), r1 = b.getRMSLevel (1, sr / 2, sr / 2), l3 = b.getRMSLevel (0, 3 * sr, sr / 2);
            std::printf ("  automation plays: left %.3f right %.3f at 0.5 s, left %.4f at 3 s\n", l1, r1, l3);
            CHECK (l1 > 0.05f && r1 < l1 * 0.1f && l3 < l1 * 0.01f);
            a.clearAutomation (0, "volume");
            CHECK (a.automation (0, "volume").empty());
            CHECK (a.undo() && a.automation (0, "volume").size() == 3);
        }

        {
            // overdub: two takes over each other on one track both play
            roomtone::Studio od;
            od.newProject (dir.getChildFile ("od.roomtone").getFullPathName().toStdString());
            const int t = od.addAudioTrack ("Takes");
            auto a440 = writeSine (dir.getChildFile ("od440.wav"), 440, 2.0), a660 = writeSine (dir.getChildFile ("od660.wav"), 660, 2.0);
            CHECK (od.addAudioRegion (t, a440.getFullPathName().toStdString(), 0.0) && od.addAudioRegion (t, a660.getFullPathName().toStdString(), 0.5));
            auto o = dir.getChildFile ("od.wav");
            CHECK (od.renderTo (o.getFullPathName().toStdString()));
            juce::AudioFormatManager f2; f2.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rr (f2.createReaderFor (o));
            juce::AudioBuffer<float> b (2, (int) rr->lengthInSamples);
            rr->read (&b, 0, (int) rr->lengthInSamples, 0, true, true);
            auto tone = [&] (double hz, double at) {   // the strength of one frequency around a time
                const int s0 = (int) (at * rr->sampleRate), n = 4096; double re = 0, im = 0;
                for (int i = 0; i < n; ++i) { const double w = 2 * juce::MathConstants<double>::pi * hz * i / rr->sampleRate; re += b.getSample (0, s0 + i) * std::cos (w); im += b.getSample (0, s0 + i) * std::sin (w); }
                return std::sqrt (re * re + im * im) / n; };
            std::printf ("  overlapping takes at 1 s: 440 Hz %.3f, 660 Hz %.3f\n", tone (440, 1.0), tone (660, 1.0));
            CHECK (tone (440, 1.0) > 0.03 && tone (660, 1.0) > 0.03);
            // copies: Alt+drag a region, duplicate a track
            const auto regs = od.regions (t);
            CHECK (regs.size() == 2);
            const int t2 = od.addAudioTrack ("Other");
            const auto cp = od.copyRegion (regs[0].id, 4.0, t2);
            CHECK (cp != 0 && od.regions (t2).size() == 1 && std::abs (od.regions (t2)[0].start - 4.0) < 1e-6 && od.regions (t).size() == 2);
            od.setTrackVolumeDb (t, -3.0f);
            const int t3 = od.duplicateTrack (t);
            CHECK (t3 == t + 1 && od.numTracks() == 3 && od.trackInfo (t3).name == "Takes copy" && od.regions (t3).size() == 2
                   && std::abs (od.trackInfo (t3).volumeDb + 3.0f) < 0.05f);
            {
                // replace / punch: where a new take meets an older one, they crossfade over 10 ms
                const int pt = od.addAudioTrack ("Punch");
                auto longTone = writeSine (dir.getChildFile ("od_long.wav"), 330, 6.0);
                CHECK (od.addAudioRegion (pt, longTone.getFullPathName().toStdString(), 0.0));
                const auto old = od.regions (pt)[0].id;
                CHECK (od.splitRegion (old, 2.0));
                auto rs = od.regions (pt);
                CHECK (rs.size() == 2);
                CHECK (od.splitRegion (rs[1].id, 3.0));
                rs = od.regions (pt);   // 0-2, 2-3, 3-6: the middle one is "the new take"
                CHECK (rs.size() == 3);
                od.setOverdub (false);
                od.tidyNewRecordings ({ rs[0].id, rs[2].id });
                auto after = od.regions (pt);
                std::sort (after.begin(), after.end(), [] (auto& x, auto& y) { return x.start < y.start; });
                std::printf ("  punch crossfades: before %.3f-%.3f, take %.3f-%.3f, after %.3f-%.3f\n", after[0].start, after[0].start + after[0].length,
                             after[1].start, after[1].start + after[1].length, after[2].start, after[2].start + after[2].length);
                CHECK (std::abs (after[0].start + after[0].length - 2.010) < 0.002 && std::abs (after[2].start - 2.990) < 0.002);
                od.setOverdub (true);
            }
            od.setPreRoll (2); od.setPostRoll (0.5);
            CHECK (od.preRoll() == 2 && od.postRoll() == 0.5 && ! od.punch());
            od.setPunch (true);
            CHECK (od.punch() && ! od.looping() && od.loopEnd() > od.loopStart());
            od.setLoop (true, od.loopStart(), od.loopEnd());
            CHECK (! od.punch() && od.looping());   // looping turns punch off
            od.setLoop (false, od.loopStart(), od.loopEnd());
            // what a sample is: a loop's tempo and key, a one-shot's note
            {
                const double sr = 48000, bpm = 100;
                const int n = (int) (sr * 60.0 / bpm * 8);   // 8 beats
                juce::AudioBuffer<float> lb (1, n);
                lb.clear();
                const int chord[] { 57, 60, 64 };   // A minor
                for (int i = 0; i < n; ++i)
                {
                    float v = 0;
                    for (int k : chord) v += 0.12f * (float) std::sin (2 * juce::MathConstants<double>::pi * 440.0 * std::pow (2.0, (k - 69) / 12.0) * i / sr);
                    const int beatLen = (int) (sr * 60.0 / bpm), inBeat = i % beatLen;
                    v += (inBeat < 2000 ? 0.7f * (float) std::exp (-inBeat / 300.0) * (float) std::sin (inBeat * 0.05) : 0.f);   // a kick on each beat
                    lb.setSample (0, i, v);
                }
                auto lf = dir.getChildFile ("aminor100.wav");
                {
                    juce::WavAudioFormat wf;
                    std::unique_ptr<juce::AudioFormatWriter> w (wf.createWriterFor (lf.createOutputStream().release(), sr, 1, 16, {}, 0));
                    w->writeFromAudioSampleBuffer (lb, 0, n);
                }
                const auto& la = roomtone::Studio::analysis (lf.getFullPathName().toStdString());
                std::printf ("  sample analysis: %.1f BPM, %.2f beats, loop %d, key %s\n", la.bpm, la.beats, (int) la.loop, roomtone::keyName (la.keyRoot, la.minor).c_str());
                CHECK (std::abs (la.bpm - 100) < 1.5 && la.loop && std::abs (la.beats - 8) < 0.1);
                CHECK (la.keyRoot == 9 && la.minor);
                CHECK (roomtone::transposedName (la, 2).rfind ("B minor", 0) == 0);
                // real loops (Roomtone's own, whose tempo and key are known)
                roomtone::Studio::setLoopsFolder (ROOMTONE_LOOPS);
                int right = 0, tried = 0, keys = 0;
                for (auto& l : roomtone::Studio::loops())
                {
                    if (tried >= 50) break;
                    ++tried;
                    const auto& ra = roomtone::Studio::analysis (l.path);
                    const bool ok = std::abs (ra.bpm - l.bpm) < 1.0 || std::abs (ra.bpm - l.bpm * 2) < 2 || std::abs (ra.bpm * 2 - l.bpm) < 2;
                    right += ok;
                    const bool keyOk = l.root < 0 || (ra.keyRoot == l.root && ra.minor == l.minor)
                                       || (ra.orRelative && ra.keyRoot == (l.minor ? (l.root + 3) % 12 : (l.root + 9) % 12) && ra.minor != l.minor);
                    keys += keyOk;
                    std::printf ("    %-40s %5.1f BPM (is %5.1f) %s  key %-8s (is %s) %s\n", l.name.c_str(), ra.bpm, l.bpm, ok ? "ok" : "--",
                                 roomtone::transposedName (ra, 0).c_str(), roomtone::keyName (l.root, l.minor).c_str(), keyOk ? "ok" : "--");
                }
                std::printf ("  tempo right %d of %d, key right %d of %d\n", right, tried, keys, tried);
                CHECK (tried > 0 && right >= tried * 3 / 4);
                auto one = writeSine (dir.getChildFile ("a3.wav"), 220, 1.0);
                const auto& oa = roomtone::Studio::analysis (one.getFullPathName().toStdString());
                std::printf ("  one-shot: note %s (%d)\n", roomtone::noteName (oa.note).c_str(), oa.note);
                CHECK (oa.note == 57 && oa.bpm == 0 && roomtone::transposedName (oa, 3) == "C4");
                // matched to the song's tempo (120): 8 beats = 4 s; transposed it keeps that length
                const int wt = od.addAudioTrack ("Warped");
                CHECK (od.addAudioRegion (wt, lf.getFullPathName().toStdString(), 8.0));
                const auto wid = od.regions (wt)[0].id;
                CHECK (od.warpRegion (wid, la.bpm, la.beats));
                od.setRegionAnalysis (wid, la);
                auto wr = od.regions (wt)[0];
                std::printf ("  warped: %.2f s long at %.0f BPM (was %.2f s)\n", wr.length, od.tempo(), la.seconds);
                CHECK (std::abs (wr.length - 4.0) < 0.02 && wr.keyRoot == 9 && wr.minor && std::abs (wr.bpm - la.bpm) < 0.01);
                CHECK (od.setRegionTranspose (wid, 2));
                wr = od.regions (wt)[0];
                CHECK (std::abs (wr.length - 4.0) < 0.02 && std::abs (wr.transpose - 2) < 0.01);
                od.deleteTrack (wt);
            }
            {
                // note repeat and chords: one held note becomes a major chord, repeating every 1/8
                auto one = dir.getChildFile ("a3.wav");
                roomtone::Studio lp;
                lp.newProject (dir.getChildFile ("lp.roomtone").getFullPathName().toStdString());
                lp.setTempo (120);
                const int s = lp.addSamplerTrack ("S", one.getFullPathName().toStdString(), 0);
                CHECK (lp.addMidiRegion (s, 0, 4, { { 60, 0, 2, 100 } }));   // C4 held 2 beats (1 s)
                CHECK (lp.setChordType (s, 1) && lp.chordType (s) == 1 && lp.setNoteRepeat (s, 4) && lp.noteRepeat (s) == 4);   // Major, 1/8
                CHECK (roomtone::divisions()[3].beats == 0.5 && roomtone::divisions().size() == 15);
                auto o4 = dir.getChildFile ("lp.wav");
                CHECK (lp.renderTo (o4.getFullPathName().toStdString()));
                juce::AudioFormatManager f4; f4.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r4 (f4.createReaderFor (o4));
                juce::AudioBuffer<float> b4 (2, (int) r4->lengthInSamples);
                r4->read (&b4, 0, (int) r4->lengthInSamples, 0, true, true);
                const double sr4 = r4->sampleRate;
                auto strength = [&] (double hz, double at) {
                    const int s0 = (int) (at * sr4), n = 4096; double re = 0, im = 0;
                    for (int i = 0; i < n; ++i) { const double w = 2 * juce::MathConstants<double>::pi * hz * i / sr4; re += b4.getSample (0, s0 + i) * std::cos (w); im += b4.getSample (0, s0 + i) * std::sin (w); }
                    return std::sqrt (re * re + im * im) / n; };
                const double root = strength (220.0, 0.02), third = strength (220.0 * std::pow (2.0, 4 / 12.0), 0.02), fifth = strength (220.0 * std::pow (2.0, 7 / 12.0), 0.02);
                // the repeats: loud at each 1/8 (0, 0.25, 0.5, 0.75 s), quiet in the gaps (gate: half the step)
                auto rms = [&] (double a, double l) { return b4.getRMSLevel (0, (int) (a * sr4), (int) (l * sr4)); };
                const float hit = rms (0.30, 0.05), gap = rms (0.43, 0.04), hit2 = rms (0.80, 0.05), after = rms (1.3, 0.1);
                std::printf ("  chord + repeat: C %.3f E %.3f G %.3f; hit %.3f gap %.3f hit %.3f after release %.4f\n", root, third, fifth, hit, gap, hit2, after);
                CHECK (root > 0.01 && third > 0.01 && fifth > 0.01);
                CHECK (hit > gap * 3 && hit2 > gap * 3 && after < hit * 0.1);
                // made into notes: 4 repeats x 3 chord notes, and repeat / chords off
                const auto rid = lp.regions (s)[0].id;
                CHECK (lp.bakeLivePlay (rid));
                const auto baked = lp.regionNotes (rid);
                CHECK (baked.size() == 12 && lp.noteRepeat (s) == 0 && lp.chordType (s) == 0);
                lp.setChordType (s, (int) roomtone::chordTypes().size() - 1);   // in key (C major): D -> D F A
                CHECK (lp.addMidiRegion (s, 8, 4, { { 62, 0, 1, 100 } }));
                // in-key chords: C major D -> D F A, C# (outside the key) -> C E G; A minor A -> A C E, B -> B D F
                using LP = roomtone::LivePlayPlugin;
                CHECK ((LP::inKeyChord (62, 0, false) == std::vector<int> { 62, 65, 69 }));
                CHECK ((LP::inKeyChord (61, 0, false) == std::vector<int> { 60, 64, 67 }));
                CHECK ((LP::inKeyChord (57, 9, true) == std::vector<int> { 57, 60, 64 }));
                CHECK ((LP::inKeyChord (59, 9, true) == std::vector<int> { 59, 62, 65 }));
            }
            {
                // the sampler's tune knob: a 220 Hz one-shot on C4, tuned +2, plays 2 semitones higher (B3: 246.9 Hz)
                auto one = dir.getChildFile ("a3.wav");
                for (int tune : { 0, 2, -5 })
                {
                    roomtone::Studio sp;
                    sp.newProject (dir.getChildFile ("sp.roomtone").getFullPathName().toStdString());
                    const int s = sp.addSamplerTrack ("S", one.getFullPathName().toStdString(), 0);
                    CHECK (s >= 0 && sp.setSamplerTune (s, tune) && sp.samplerInfo (s).tune == tune && sp.samplerInfo (s).analysis.note == 57);
                    CHECK (sp.addMidiRegion (s, 0, 2, { { 60, 0, 1.5, 100 } }));
                    auto o2 = dir.getChildFile ("sp.wav");
                    CHECK (sp.renderTo (o2.getFullPathName().toStdString()));
                    juce::AudioFormatManager f3; f3.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> r3 (f3.createReaderFor (o2));
                    juce::AudioBuffer<float> b3 (2, (int) r3->lengthInSamples);
                    r3->read (&b3, 0, (int) r3->lengthInSamples, 0, true, true);
                    // count zero crossings over 0.4 s
                    int zc = 0; const int s0 = (int) (0.2 * r3->sampleRate), len = (int) (0.4 * r3->sampleRate);
                    for (int i = s0 + 1; i < s0 + len; ++i) if ((b3.getSample (0, i - 1) < 0) != (b3.getSample (0, i) < 0)) ++zc;
                    const double hz = zc / 2.0 / 0.4, want = 220.0 * std::pow (2.0, tune / 12.0);
                    std::printf ("  sampler tune %+d: %.1f Hz (want %.1f)\n", tune, hz, want);
                    CHECK (std::abs (hz - want) < want * 0.02);
                }
            }
            CHECK (od.overdub());   // the default
            od.setOverdub (false);
            CHECK (! od.overdub());
            CHECK (od.save());
            roomtone::Studio od2;
            CHECK (od2.openProject (dir.getChildFile ("od.roomtone").getFullPathName().toStdString()) && ! od2.overdub());
        }
        CHECK (st.save());
        auto out = dir.getChildFile ("mix.wav");
        CHECK (st.renderTo (out.getFullPathName().toStdString()));
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
        CHECK (r != nullptr);
        if (r)
        {
            double secs = (double) r->lengthInSamples / r->sampleRate;
            std::printf ("  mix: %.2f s, %d ch, %.0f Hz\n", secs, (int) r->numChannels, r->sampleRate);
            CHECK (secs > 3.5 && secs < 6.0);
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            float synthPeak = b.getMagnitude (0, (int) (0.2 * r->sampleRate), (int) (0.6 * r->sampleRate));
            float bothPeak = b.getMagnitude (0, (int) (1.2 * r->sampleRate), (int) (0.6 * r->sampleRate));
            std::printf ("  synth-only peak %.3f, synth+vocal peak %.3f, total peak %.3f\n", synthPeak, bothPeak, b.getMagnitude (0, b.getNumSamples()));
            CHECK (synthPeak > 0.01f);              // the instrument track plays
            CHECK (bothPeak > synthPeak);           // the audio region adds to the mix from 1 s
            CHECK (b.getMagnitude (0, b.getNumSamples()) < 1.0f);   // no clipping
            // pan 0.3 right: the vocal is louder on the right channel
            float l = b.getRMSLevel (0, (int) (1.2 * r->sampleRate), (int) (0.6 * r->sampleRate));
            float rr = b.getRMSLevel (1, (int) (1.2 * r->sampleRate), (int) (0.6 * r->sampleRate));
            CHECK (rr > l);
        }
        // ---- studio editing: regions, tracks, undo, transport settings
        {
            auto rs = st.regions (vox);
            CHECK (rs.size() == 1);
            CHECK (! rs.empty() && std::abs (rs[0].start - 1.0) < 1e-3 && std::abs (rs[0].length - 2.0) < 1e-3);
            CHECK (! rs.empty() && ! rs[0].midi && rs[0].file == wav.getFullPathName().toStdString());
            auto mr = st.regions (keys);
            CHECK (mr.size() == 1 && mr[0].midi);
            CHECK (! mr.empty() && st.regionNotes (mr[0].id).size() == 6);
            const auto id = rs.empty() ? 0 : rs[0].id;

            auto& pk = st.peaks (wav.getFullPathName().toStdString(), 100);
            CHECK (pk.size() >= 199 && pk.size() <= 201);
            CHECK (! pk.empty() && std::abs (pk[50] - 0.3f) < 0.02f);   // the 0.3 sine

            CHECK (st.moveRegion (id, 2.5, vox));                       // move later on the same track
            CHECK (std::abs (st.regions (vox)[0].start - 2.5) < 1e-3);
            CHECK (st.splitRegion (id, 3.5));                           // 2.5..3.5 and 3.5..4.5
            CHECK (st.regions (vox).size() == 2);
            CHECK (! st.splitRegion (id, 0.2));                         // outside the region: refused
            auto parts = st.regions (vox);
            double total = 0;
            for (auto& r : parts) total += r.length;
            CHECK (std::abs (total - 2.0) < 1e-3);
            CHECK (st.duplicateRegion (parts[0].id));
            CHECK (st.regions (vox).size() == 3);
            CHECK (st.deleteRegion (st.regions (vox).back().id));
            CHECK (st.regions (vox).size() == 2);
            CHECK (st.undo());                                          // the delete comes back
            CHECK (st.regions (vox).size() == 3);
            CHECK (st.redo());
            CHECK (st.regions (vox).size() == 2);

            int extra = st.addAudioTrack ("Take 2");
            auto first = st.regions (vox)[0];
            CHECK (st.moveRegion (first.id, 0.5, extra));               // move to another track
            CHECK (st.regions (extra).size() == 1 && st.regions (vox).size() == 1);
            CHECK (std::abs (st.regions (extra)[0].start - 0.5) < 1e-3);
            auto moved = st.regions (extra)[0];
            CHECK (st.trimRegion (moved.id, moved.start + 0.25, moved.length - 0.25));   // trim the front
            CHECK (std::abs (st.regions (extra)[0].offset - (moved.offset + 0.25)) < 1e-3);
            CHECK (! st.trimRegion (moved.id, moved.start - 5, 1));    // can't start before the recording

            st.setTrackName (extra, "Backing");
            st.setTrackSolo (extra, true);
            auto info = st.trackInfo (extra);
            CHECK (info.name == "Backing" && info.solo && ! info.instrument && info.colour != 0);
            CHECK (st.trackInfo (keys).instrument);
            st.deleteTrack (extra);
            CHECK (st.numTracks() == 2);
            CHECK (st.undo());
            CHECK (st.numTracks() == 3);
            st.deleteTrack (2);
            // put the vocal back as it was for the mix below
            while (! st.regions (vox).empty()) st.deleteRegion (st.regions (vox)[0].id);
            CHECK (st.addAudioRegion (vox, wav.getFullPathName().toStdString(), 1.0));

            st.setLoop (true, 1.0, 3.0);
            CHECK (st.looping() && std::abs (st.loopStart() - 1.0) < 1e-6 && std::abs (st.loopEnd() - 3.0) < 1e-6);
            st.setLoop (false, 0, 0);
            st.setMetronome (true);
            CHECK (st.metronome());
            st.setMetronome (false);
            st.setPosition (1.5);
            CHECK (std::abs (st.position() - 1.5) < 1e-3);
            st.setPosition (0);
            CHECK (std::abs (st.beatsToSeconds (4) - 2.0) < 1e-6);     // 120 bpm
            CHECK (st.keyRoot() == 9 && st.keyMinor());
            CHECK (st.timeSigNumerator() == 4 && st.timeSigDenominator() == 4);
        }
        // reopen the saved project
        roomtone::Studio again;
        CHECK (again.openProject (dir.getChildFile ("song.tracktionedit").getFullPathName().toStdString()));
        CHECK (again.numTracks() == 2);
        CHECK (std::abs (again.tempo() - 120) < 1e-6);
    }
    // ---- audio region settings: gain, fades, reverse, transpose (pitch moves, length doesn't)
    {
        roomtone::Studio st;
        st.newProject (dir.getChildFile ("regionfx.roomtone").getFullPathName().toStdString());
        int t = st.addAudioTrack ("Tone");
        auto wav = writeSine (dir.getChildFile ("tone440b.wav"), 440, 2.0);
        CHECK (st.addAudioRegion (t, wav.getFullPathName().toStdString(), 0.0));
        auto id = st.regions (t)[0].id;
        auto readMix = [&] (juce::AudioBuffer<float>& b, double& sr) {
            auto out = dir.getChildFile ("regionfx.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return false;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            if (! r) return false;
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        juce::AudioBuffer<float> a, b; double sr = 44100;
        CHECK (readMix (a, sr));
        const float base = a.getRMSLevel (0, (int) (0.8 * sr), (int) (0.4 * sr));
        CHECK (st.setRegionGain (id, -6));
        CHECK (readMix (b, sr));
        CHECK (std::abs (20 * std::log10 (b.getRMSLevel (0, (int) (0.8 * sr), (int) (0.4 * sr)) / base) + 6) < 0.2);
        CHECK (st.setRegionGain (id, 0));
        CHECK (st.setRegionFades (id, 0.5, 0.5));
        CHECK (readMix (b, sr));
        CHECK (b.getRMSLevel (0, 0, (int) (0.05 * sr)) < base * 0.2f);   // fades in from silence
        CHECK (std::abs (st.regions (t)[0].fadeIn - 0.5) < 1e-6);
        CHECK (st.setRegionFades (id, 0, 0));
        CHECK (st.setRegionTranspose (id, 12));
        CHECK (readMix (b, sr));
        // zero crossings in 0.4 s: twice as many an octave up, and the region is still 2 s long
        auto crossings = [&] (const juce::AudioBuffer<float>& buf) {
            int n = 0; const int s0 = (int) (0.8 * sr), s1 = (int) (1.2 * sr);
            for (int i = s0 + 1; i < s1; ++i) n += (buf.getSample (0, i - 1) < 0) != (buf.getSample (0, i) < 0);
            return n;
        };
        const double ratio = (double) crossings (b) / juce::jmax (1, crossings (a));
        std::printf ("  transpose +12: %.2f x the zero crossings (2.00 = an octave up)\n", ratio);
        CHECK (std::abs (ratio - 2.0) < 0.08);
        CHECK (std::abs (st.regions (t)[0].length - 2.0) < 1e-3);
        CHECK (st.undo() && std::abs (st.regions (t)[0].transpose) < 1e-6);
        CHECK (st.setRegionReversed (id, true) && st.regions (t)[0].reversed);
        CHECK (readMix (b, sr) && b.getRMSLevel (0, (int) (0.8 * sr), (int) (0.4 * sr)) > base * 0.5f);
    }

    // ---- piano-roll editing: add, change, remove, quantize; undo; a trimmed region keeps its notes in place
    {
        roomtone::Studio st;
        st.newProject (dir.getChildFile ("notes.roomtone").getFullPathName().toStdString());
        st.setTempo (120);
        int t = st.addInstrumentTrack ("Synth");
        CHECK (st.addMidiRegion (t, 0, 8, {}));
        auto id = st.regions (t)[0].id;
        CHECK (st.regionNotes (id).empty());
        CHECK (st.addNote (id, { 60, 1.0, 1.0, 100 }) == 0);
        CHECK (st.addNote (id, { 64, 0.0, 0.5, 90 }) == 0);      // sorted by start: the new one is first
        CHECK (st.regionNotes (id).size() == 2 && st.regionNotes (id)[1].pitch == 60);
        st.beginEdit();
        CHECK (st.setNote (id, 1, { 62, 2.1, 1.5, 70 }));
        auto n = st.regionNotes (id)[1];
        CHECK (n.pitch == 62 && std::abs (n.startBeat - 2.1) < 1e-6 && std::abs (n.lengthBeats - 1.5) < 1e-6 && n.velocity == 70);
        CHECK (st.quantizeNotes (id, 0.5));
        CHECK (std::abs (st.regionNotes (id)[1].startBeat - 2.0) < 1e-6);
        CHECK (st.undo());                                       // the quantize
        CHECK (std::abs (st.regionNotes (id)[1].startBeat - 2.1) < 1e-6);
        CHECK (st.removeNote (id, 0));
        CHECK (st.regionNotes (id).size() == 1);
        CHECK (st.undo());
        CHECK (st.regionNotes (id).size() == 2);
        CHECK (st.addNote (12345, { 60, 0, 1 }) == -1);          // not a region
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);   // the device list updates on the next tick
        bool haveKeyboard = false;
        for (auto& n : st.midiInputs()) { haveKeyboard |= n == "Roomtone keyboard"; std::printf ("  MIDI input: %s\n", n.c_str()); }
        CHECK (haveKeyboard);
        int audio = st.addAudioTrack ("Mic");
        CHECK (st.setLiveTrack (t) && st.liveTrack() == t);
        CHECK (! st.setLiveTrack (audio));                       // only instruments play live
        st.playNote (60, 100);
        st.playNote (60, 0);
        CHECK (st.setLiveTrack (-1) && st.liveTrack() == -1);
        st.deleteTrack (audio);
        // trim the first beat off the region: a note at beat 2.1 is now at 1.1 from the region's start
        auto r = st.regions (t)[0];
        CHECK (st.trimRegion (id, r.start + st.beatsToSeconds (1), r.length - st.beatsToSeconds (1)));
        auto after = st.regionNotes (id);
        CHECK (after.size() == 2 && std::abs (after[1].startBeat - 1.1) < 1e-6);
    }

    // ---- the 6-band EQ on a track: changes the sound, is saved with the song, and undoes
    {
        roomtone::Studio st;
        auto songFile = dir.getChildFile ("eq.roomtone");
        st.newProject (songFile.getFullPathName().toStdString());
        int t = st.addAudioTrack ("Tone");
        auto wav = writeSine (dir.getChildFile ("tone440.wav"), 440, 2.0);
        CHECK (st.addAudioRegion (t, wav.getFullPathName().toStdString(), 0.0));
        auto rmsOf = [&] (const char* name) {
            auto out = dir.getChildFile (name);
            if (! st.renderTo (out.getFullPathName().toStdString())) return -1.0f;
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            if (! r) return -1.0f;
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return b.getRMSLevel (0, (int) (0.5 * r->sampleRate), (int) (1.0 * r->sampleRate));
        };
        CHECK (! st.trackEqBand (t, 2).on);                   // a new EQ starts flat
        CHECK (std::abs (st.trackEqResponseDb (t, 1000)) < 0.01);
        const float flat = rmsOf ("eq_flat.wav");
        auto b = st.trackEqBand (t, 2);
        b.on = true; b.shape = roomtone::fx::Shape::Bell; b.freq = 440; b.gainDb = -12; b.q = 2;
        st.beginEdit();
        st.setTrackEqBand (t, 2, b);
        CHECK (std::abs (st.trackEqResponseDb (t, 440) + 12) < 0.2);
        const float cut = rmsOf ("eq_cut.wav");
        const double changeDb = 20 * std::log10 (cut / flat);
        std::printf ("  EQ: -12 dB bell at 440 Hz on a 440 Hz tone: %.2f dB\n", changeDb);
        CHECK (flat > 0.01f && std::abs (changeDb + 12) < 0.6);
        CHECK (st.save());
        {
            roomtone::Studio again;
            CHECK (again.openProject (songFile.getFullPathName().toStdString()));
            auto rb = again.trackEqBand (0, 2);
            CHECK (rb.on && std::abs (rb.freq - 440) < 0.01 && std::abs (rb.gainDb + 12) < 0.01 && std::abs (rb.q - 2) < 1e-3);
        }
        CHECK (st.undo());
        CHECK (! st.trackEqBand (t, 2).on);
        float buf[1024];
        CHECK (st.trackEqRecentAudio (t, buf, 1024) > 0);
    }

    // ---- track effects: every kind renders, and the main ones do what they say
    {
        roomtone::Studio st;
        auto songFile = dir.getChildFile ("fx.roomtone");
        st.newProject (songFile.getFullPathName().toStdString());
        st.setTempo (120);
        int t = st.addAudioTrack ("Tone");
        // a loud 1 s burst of 330 Hz, then silence (to hear tails)
        auto burst = dir.getChildFile ("burst.wav");
        {
            const double sr = 48000;
            juce::AudioBuffer<float> b (2, (int) (1.0 * sr));
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (0, i, 0.7f * (float) std::sin (2 * juce::MathConstants<double>::pi * 330 * i / sr)), b.setSample (1, i, b.getSample (0, i));
            burst.deleteFile();
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (burst), sr, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        CHECK (st.addAudioRegion (t, burst.getFullPathName().toStdString(), 0.0));
        CHECK (st.addMidiRegion (st.addInstrumentTrack ("Pad"), 0, 0.01, {}));   // an empty part: makes the song 2.5 s+ long
        st.deleteTrack (1);
        auto render = [&] (juce::AudioBuffer<float>& b, double& sr) {
            auto out = dir.getChildFile ("fx_out.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return false;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            if (! r) return false;
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        auto rms = [] (const juce::AudioBuffer<float>& b, double sr, double a, double len) {
            const int s0 = (int) (a * sr), n = juce::jmin ((int) (len * sr), b.getNumSamples() - s0);
            return n > 0 ? b.getRMSLevel (0, s0, n) : 0.0f;
        };
        auto finite = [] (const juce::AudioBuffer<float>& b) {
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
                for (int i = 0; i < b.getNumSamples(); ++i)
                    if (! std::isfinite (b.getSample (ch, i))) return false;
            return true;
        };
        juce::AudioBuffer<float> dry; double sr = 48000;
        CHECK (render (dry, sr));
        const float dryRms = rms (dry, sr, 0.2, 0.6);
        CHECK (st.trackEffects (t).empty());
        CHECK (st.addTrackEffect (t, "nonsense") == -1);
        for (auto& k : roomtone::fxKinds())
        {
            if (k.id == "plugin") continue;   // yours: tested with a real VST3 below
            int i = st.addTrackEffect (t, k.id);
            CHECK (i == 0);
            juce::AudioBuffer<float> b;
            const bool ok = render (b, sr);
            const float level = rms (b, sr, 0.2, 0.6);
            std::printf ("  %-22s %+6.1f dB vs dry\n", k.name.c_str(), 20 * std::log10 (juce::jmax (1e-9f, level) / dryRms));
            CHECK (ok && finite (b) && level > dryRms * 0.05f);
            st.removeTrackEffect (t, 0);
        }
        // compressor: -40 dB threshold, 10:1 on one band: the loud tone comes down a lot
        int c = st.addTrackEffect (t, "comp6");
        st.setEffectParam (t, c, "bands", 1);
        st.setEffectParam (t, c, "b0_threshold", -40);
        st.setEffectParam (t, c, "b0_ratio", 10);
        st.setEffectParam (t, c, "b0_knee", 0);
        juce::AudioBuffer<float> b;
        CHECK (render (b, sr));
        CHECK (rms (b, sr, 0.3, 0.5) < dryRms * 0.25f);
        CHECK (st.setTrackEffectBypassed (t, c, true) && st.trackEffects (t)[0].bypassed);
        CHECK (render (b, sr));
        CHECK (std::abs (rms (b, sr, 0.3, 0.5) - dryRms) < dryRms * 0.02f);   // bypassed: the dry level
        st.setTrackEffectBypassed (t, c, false);
        // limiter: +12 dB in, -3 dB ceiling: no sample above -3 dBFS
        int l = st.addTrackEffect (t, "limit6");
        CHECK (l == 1);
        st.setEffectParam (t, l, "input", 12);
        st.setEffectParam (t, l, "ceiling", -3);
        st.setTrackEffectBypassed (t, 0, true);
        CHECK (render (b, sr));
        // the track's centre pan law (-3 dB) comes after the effects: -3 dB ceiling -> -6 dBFS in the mix
        const float peakDb = juce::Decibels::gainToDecibels (b.getMagnitude (0, b.getNumSamples()));
        std::printf ("  limiter peak %.2f dBFS in the mix (ceiling -3, then the -3 dB pan law; +6 dBFS without it)\n", peakDb);
        CHECK (peakDb <= -5.95f && peakDb > -7.0f);
        CHECK (st.moveTrackEffect (t, 1, 0) && st.trackEffects (t)[0].kind == "limit6");
        CHECK (st.undo() && st.trackEffects (t)[0].kind == "comp6");
        st.removeTrackEffect (t, 1);
        st.removeTrackEffect (t, 0);
        // delay: a 1/4 note at 120 bpm = 0.5 s, 50% feedback, all wet: sound continues after the burst ends at 1 s
        int d = st.addTrackEffect (t, "delay");
        st.setEffectParam (t, d, "note", 1);
        st.setEffectParam (t, d, "mix", 100);
        st.setEffectParam (t, d, "feedback", 50);
        CHECK (render (b, sr));
        const float echo = rms (b, sr, 1.05, 0.4), firstPart = rms (b, sr, 0.0, 0.45);
        std::printf ("  delay: before the first repeat %.4f, after the burst %.4f\n", firstPart, echo);
        CHECK (firstPart < dryRms * 0.05f && echo > dryRms * 0.2f);   // fully wet: silent until 0.5 s; echoes after 1 s
        st.removeTrackEffect (t, 0);
        // reverb: a tail after the burst
        int rv = st.addTrackEffect (t, "reverb");
        st.setEffectParam (t, rv, "mix", 50);
        CHECK (render (b, sr));
        const float tail = rms (b, sr, 1.1, 0.4);
        std::printf ("  reverb tail %.1f dB below the dry tone\n", 20 * std::log10 (dryRms / juce::jmax (1e-9f, tail)));
        CHECK (tail > dryRms * 0.01f);
        CHECK (b.getNumSamples() > dry.getNumSamples() + sr);   // the export runs on for the tail
        // tremolo at full depth: the level swings
        st.removeTrackEffect (t, 0);
        int tr = st.addTrackEffect (t, "tremolo");
        st.setEffectParam (t, tr, "depth", 100);
        st.setEffectParam (t, tr, "rate", 4);
        CHECK (render (b, sr));
        float lo = 1, hi = 0;
        for (double a = 0.1; a < 0.9; a += 0.02) { const float v = rms (b, sr, a, 0.01); lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); }
        CHECK (hi > lo * 4);
        // saved with the song
        CHECK (st.save());
        {
            roomtone::Studio again;
            CHECK (again.openProject (songFile.getFullPathName().toStdString()));
            auto fx = again.trackEffects (0);
            CHECK (fx.size() == 1 && fx[0].kind == "tremolo" && std::abs (again.effectParam (0, 0, "depth") - 100) < 1e-9);
        }
    }

    // ---- AutoPitch (Lyricore's pitch corrector): a voice-like tone 39 cents sharp of A3 is pulled onto the song's key
    {
        auto tone = dir.getChildFile ("sharp.wav");
        {
            const double sr = 48000, f = 225.0;
            juce::AudioBuffer<float> b (2, (int) (2.0 * sr));
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                double x = 0;
                for (int k = 1; k <= 10; ++k) x += std::sin (2 * juce::MathConstants<double>::pi * f * k * i / sr) / k;
                b.setSample (0, i, 0.3f * (float) x), b.setSample (1, i, b.getSample (0, i));
            }
            tone.deleteFile();
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (tone), sr, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        auto tuned = [&] (int key, bool minor, int keyParam) -> double {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("autopitch.roomtone").getFullPathName().toStdString());
            st.setKey (key, minor);
            int t = st.addAudioTrack ("Vocal");
            st.addAudioRegion (t, tone.getFullPathName().toStdString(), 0.0);
            int ap = st.addTrackEffect (t, "autopitch");
            st.setEffectParam (t, ap, "speed", 0);
            st.setEffectParam (t, ap, "humanize", 0);
            st.setEffectParam (t, ap, "key", keyParam);
            auto out = dir.getChildFile ("autopitch.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return 0;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            const double sr = r->sampleRate;
            const int s0 = (int) (1.0 * sr), n = (int) (0.3 * sr);
            double best = -1; double bestLag = 0;
            for (int lag = (int) (sr / 300); lag < (int) (sr / 150); ++lag)
            {
                double c = 0, e1 = 0, e2 = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double a = b.getSample (0, s0 + i), d = b.getSample (0, s0 + i + lag);
                    c += a * d; e1 += a * a; e2 += d * d;
                }
                const double rr = c / std::sqrt (e1 * e2 + 1e-20);
                if (rr > best) { best = rr; bestLag = lag; }
            }
            return bestLag > 0 ? sr / bestLag : 0.0;
        };
        const double inC = tuned (0, false, 0), inB = tuned (11, false, 0), setC = tuned (11, false, 1);
        auto cents = [] (double f, double want) { return 1200 * std::log2 (f / want); };
        std::printf ("  AutoPitch: 225 Hz in C major -> %.1f Hz (%+.0f c from A3), in B major -> %.1f Hz (%+.0f c from A#3), key set to C -> %.1f Hz\n",
                     inC, cents (inC, 220), inB, cents (inB, 233.08), setC);
        CHECK (std::abs (cents (inC, 220)) < 12);
        CHECK (std::abs (cents (inB, 233.08)) < 12);
        CHECK (std::abs (cents (setC, 220)) < 12);
    }

    // ---- AutoPitch Natural and Classic sounds (the published Hildebrand / Lent methods)
    {
        const double sr = 48000;   // the test voices
        double osr = 48000;        // the rendered song's rate
        // a voice-like tone: harmonics shaped by two formants (700 Hz, 1200 Hz), optionally with vibrato
        auto makeVoice = [&] (const juce::String& name, double f, double vibCents) {
            auto file = dir.getChildFile (name);
            juce::AudioBuffer<float> b (2, (int) (3.0 * sr));
            double ph = 0;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double fi = f * std::pow (2.0, vibCents / 1200.0 * std::sin (2 * juce::MathConstants<double>::pi * 5.5 * i / sr));
                ph += 2 * juce::MathConstants<double>::pi * fi / sr;
                double x = 0;
                for (int k = 1; k <= 24; ++k)
                {
                    const double hz = fi * k;
                    const double env = 1.0 / (1 + std::pow ((hz - 700) / 150, 2)) + 0.6 / (1 + std::pow ((hz - 1200) / 200, 2)) + 0.05;
                    x += env * std::sin (ph * k);
                }
                b.setSample (0, i, 0.12f * (float) x), b.setSample (1, i, b.getSample (0, i));
            }
            file.deleteFile();
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (file), sr, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            return file;
        };
        auto render = [&] (const juce::File& in, std::vector<std::pair<const char*, double>> params) {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("classictune.roomtone").getFullPathName().toStdString());
            st.setKey (0, false);   // C major
            int t = st.addAudioTrack ("Vocal");
            st.addAudioRegion (t, in.getFullPathName().toStdString(), 0.0);
            int ap = st.addTrackEffect (t, "autopitch");
            for (auto& [id, v] : params) st.setEffectParam (t, ap, id, v);
            auto out = dir.getChildFile ("classictune.wav");
            juce::AudioBuffer<float> b;
            if (! st.renderTo (out.getFullPathName().toStdString())) return b;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            osr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return b;
        };
        // the pitch at a moment (normalised autocorrelation, interpolated)
        auto pitchAt = [&] (const juce::AudioBuffer<float>& b, double sec, double win = 0.03) {
            const int s0 = (int) (sec * osr), n = (int) (win * osr);
            std::vector<double> rr;
            const int lo = (int) (osr / 400), hi = (int) (osr / 120);
            for (int lag = lo; lag <= hi; ++lag)
            {
                double c = 0, e1 = 0, e2 = 0;
                for (int i = 0; i < n; ++i) { const double a = b.getSample (0, s0 + i), d = b.getSample (0, s0 + i + lag); c += a * d; e1 += a * a; e2 += d * d; }
                rr.push_back (c / std::sqrt (e1 * e2 + 1e-20));
            }
            double best = -1; int bi = 0;
            for (int i = 0; i < (int) rr.size(); ++i) if (rr[(size_t) i] > best) { best = rr[(size_t) i]; bi = i; }
            for (int i = 1; i + 1 < (int) rr.size(); ++i)   // the first lag nearly as good (no octave-down)
                if (rr[(size_t) i] > 0.92 * best && rr[(size_t) i] >= rr[(size_t) i - 1] && rr[(size_t) i] >= rr[(size_t) i + 1]) { bi = i; break; }
            double off = 0;
            if (bi > 0 && bi + 1 < (int) rr.size())
            {
                const double y0 = rr[(size_t) bi - 1], y1 = rr[(size_t) bi], y2 = rr[(size_t) bi + 1], den = y0 - 2 * y1 + y2;
                if (std::abs (den) > 1e-12) off = 0.5 * (y0 - y2) / den;
            }
            return osr / (lo + bi + off);
        };
        auto cents = [] (double f, double want) { return 1200 * std::log2 (f / want); };
        // how much the pitch moves (cents, standard deviation over a second)
        auto wobble = [&] (const juce::AudioBuffer<float>& b) {
            std::vector<double> c;
            for (double t = 1.0; t < 2.0; t += 0.01) c.push_back (cents (pitchAt (b, t, 0.02), 220));
            double m = 0; for (auto x : c) m += x; m /= (double) c.size();
            double v = 0; for (auto x : c) v += (x - m) * (x - m);
            return std::sqrt (v / (double) c.size());
        };
        // where the voice's tone sits: the spectral centroid (Hz) of a 4096-sample stretch
        auto centroid = [&] (const juce::AudioBuffer<float>& b) {
            const int N = 4096, s0 = (int) (1.2 * osr);
            double num = 0, den = 0;
            for (int k = 1; k < 900; ++k)   // up to ~10 kHz
            {
                double re = 0, im = 0;
                for (int i = 0; i < N; ++i)
                {
                    const double w = 0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * i / N);
                    const double x = w * b.getSample (0, s0 + i), a = 2 * juce::MathConstants<double>::pi * k * i / N;
                    re += x * std::cos (a); im -= x * std::sin (a);
                }
                const double mag = std::sqrt (re * re + im * im), hz = k * osr / N;
                num += hz * mag; den += mag;
            }
            return num / (den + 1e-20);
        };

        auto sharp = makeVoice ("voice225.wav", 225.0, 0), vib = makeVoice ("voice225vib.wav", 225.0, 45);
        for (int sound : { 1, 2 })
        {
            const char* name = sound == 1 ? "Natural" : "Classic";
            auto b = render (sharp, { { "sound", sound }, { "speed", 0 }, { "humanize", 0 }, { "key", 0 } });
            const double f = b.getNumSamples() ? pitchAt (b, 1.2) : 0;
            auto bb = render (sharp, { { "sound", sound }, { "speed", 0 }, { "humanize", 0 }, { "key", 12 } });   // B major: A#3 is in, A3 isn't
            const double fb = bb.getNumSamples() ? pitchAt (bb, 1.2) : 0;
            std::printf ("  AutoPitch %s: 225 Hz -> %.1f Hz in C (%+.0f c from A3), %.1f Hz in B major (%+.0f c from A#3)\n",
                         name, f, cents (f, 220), fb, cents (fb, 233.08));
            CHECK (std::abs (cents (f, 220)) < 10);
            CHECK (std::abs (cents (fb, 233.08)) < 10);
            const double hard = wobble (render (vib, { { "sound", sound }, { "speed", 0 }, { "humanize", 0 } }));
            const double slow = wobble (render (vib, { { "sound", sound }, { "speed", 300 }, { "humanize", 0 } }));
            std::printf ("  AutoPitch %s vibrato (45 c in): hard snap leaves %.1f c, retune 300 ms keeps %.1f c\n", name, hard, slow);
            CHECK (hard < 10);
            CHECK (slow > 20);
        }
        // up 5 semitones with no correction: Classic moves the voice's tone up with it, Natural keeps it
        const double c0 = centroid (render (sharp, { { "sound", 1 }, { "strength", 0 }, { "transpose", 0 } }));
        const double cn = centroid (render (sharp, { { "sound", 1 }, { "strength", 0 }, { "transpose", 5 } }));
        const double cc = centroid (render (sharp, { { "sound", 2 }, { "strength", 0 }, { "transpose", 5 } }));
        std::printf ("  AutoPitch +5 st: tone centre %.0f Hz -> Natural %.0f Hz (x%.2f), Classic %.0f Hz (x%.2f)\n", c0, cn, cn / c0, cc, cc / c0);
        CHECK (std::abs (cn / c0 - 1) < 0.15);
        CHECK (cc / c0 > 1.2);
        // presets exist and set real parameters
        const auto* k = roomtone::fxKind ("autopitch");
        bool presetsOk = k && k->presets.size() >= 5;
        if (k) for (auto& [pn, vals] : k->presets) for (auto& [id, v] : vals)
        {
            bool found = false;
            for (auto& p : k->params) found |= p.id == id;
            presetsOk &= found;
        }
        CHECK (presetsOk);
    }

    // ---- Voice cleaner and vocal rider (Lyricore)
    {
        auto take = dir.getChildFile ("noisy.wav");
        {
            const double sr = 48000;
            juce::Random rnd (7);
            juce::AudioBuffer<float> b (2, (int) (4.0 * sr));
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double t = i / sr;
                double x = 0.004 * (rnd.nextFloat() * 2 - 1);                       // hiss about -54 dB RMS
                if (t < 1.5) x += 0.3 * std::sin (2 * juce::MathConstants<double>::pi * 220 * t);        // loud phrase
                else if (t > 2.0 && t < 3.5) x += 0.03 * std::sin (2 * juce::MathConstants<double>::pi * 220 * t);   // quiet phrase
                b.setSample (0, i, (float) x), b.setSample (1, i, (float) x);
            }
            take.deleteFile();
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (take), sr, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        auto run = [&] (const char* kind, std::vector<std::pair<const char*, double>> ps, juce::AudioBuffer<float>& b, double& sr) {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("clean.roomtone").getFullPathName().toStdString());
            int t = st.addAudioTrack ("Vocal");
            st.addAudioRegion (t, take.getFullPathName().toStdString(), 0.0);
            if (kind) { int e = st.addTrackEffect (t, kind); for (auto& [id, v] : ps) st.setEffectParam (t, e, id, v); }
            auto out = dir.getChildFile ("clean.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return false;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        auto db = [] (const juce::AudioBuffer<float>& b, double sr, double a, double len) {
            return 20 * std::log10 (juce::jmax (1e-9f, b.getRMSLevel (0, (int) (a * sr), (int) (len * sr))));
        };
        juce::AudioBuffer<float> dry, clean, ridden; double sr = 48000;
        CHECK (run (nullptr, {}, dry, sr));
        CHECK (run ("voiceclean", { { "noise", 100 }, { "gateRange", 0 } }, clean, sr));
        const double hissDry = db (dry, sr, 1.6, 0.3), hissClean = db (clean, sr, 1.6, 0.3);
        const double toneDry = db (dry, sr, 0.5, 0.8), toneClean = db (clean, sr, 0.5, 0.8);
        std::printf ("  voice cleaner: hiss %.1f -> %.1f dB, voice %.1f -> %.1f dB\n", hissDry, hissClean, toneDry, toneClean);
        CHECK (hissClean < hissDry - 10);
        CHECK (std::abs (toneClean - toneDry) < 1.5);
        CHECK (run ("rider", { { "target", -18 }, { "range", 12 }, { "speed", 80 } }, ridden, sr));
        const double gapDry = db (dry, sr, 0.8, 0.6) - db (dry, sr, 2.8, 0.6), gapRidden = db (ridden, sr, 0.8, 0.6) - db (ridden, sr, 2.8, 0.6);
        std::printf ("  vocal rider: loud vs quiet phrase %.1f dB -> %.1f dB\n", gapDry, gapRidden);
        CHECK (gapRidden < gapDry - 8);
    }

    // ---- Mastering on the master bus: louder, never over the ceiling, saved with the song
    {
        auto file = dir.getChildFile ("master.roomtone");
        auto mixOf = [&] (roomtone::Studio& st, juce::AudioBuffer<float>& b, double& sr) {
            auto out = dir.getChildFile ("master.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return false;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        roomtone::Studio st;
        st.newProject (file.getFullPathName().toStdString());
        int t = st.addAudioTrack ("Mix");
        st.addAudioRegion (t, dir.getChildFile ("noisy.wav").getFullPathName().toStdString(), 0.0);
        juce::AudioBuffer<float> dry, mastered; double sr = 48000;
        CHECK (mixOf (st, dry, sr));
        const int m = st.addTrackEffect (roomtone::Studio::masterTrack, "master");
        CHECK (m == 0 && st.trackEffects (roomtone::Studio::masterTrack).size() == 1);
        st.setEffectParam (roomtone::Studio::masterTrack, m, "loudness", 10);
        st.setEffectParam (roomtone::Studio::masterTrack, m, "ceiling", -1);
        st.setTrackEqBand (roomtone::Studio::masterTrack, 0, st.trackEqBand (roomtone::Studio::masterTrack, 0));   // the master has an EQ too
        CHECK (mixOf (st, mastered, sr));
        const float pk = mastered.getMagnitude (0, mastered.getNumSamples());
        const double gain = 20 * std::log10 (mastered.getRMSLevel (0, 0, (int) (1.4 * sr)) / dry.getRMSLevel (0, 0, (int) (1.4 * sr)));
        std::printf ("  mastering: %+.1f dB louder, peak %.2f dBFS (ceiling -1)\n", gain, 20 * std::log10 (pk));
        CHECK (gain > 4);
        CHECK (20 * std::log10 (pk) < -0.8 && 20 * std::log10 (pk) > -1.3);
        CHECK (std::abs (st.masterVolumeDb()) < 0.05f);   // the master fader went to 0 dB with mastering
        CHECK (st.save());
        roomtone::Studio again;
        CHECK (again.openProject (file.getFullPathName().toStdString()));
        auto fx = again.trackEffects (roomtone::Studio::masterTrack);
        CHECK (fx.size() == 1 && fx[0].kind == "master" && std::abs (again.effectParam (roomtone::Studio::masterTrack, 0, "loudness") - 10) < 1e-9);
    }

    // ---- Audio to MIDI: a played melody becomes notes on a new instrument track
    {
        auto mel = dir.getChildFile ("melody.wav");
        struct N { int pitch; double at, len; };
        const N tune[] = { { 60, 0.0, 0.5 }, { 64, 0.5, 0.5 }, { 67, 1.0, 0.5 }, { 69, 1.75, 0.5 } };
        {
            const double sr = 44100;
            juce::AudioBuffer<float> b (1, (int) (2.5 * sr));
            b.clear();
            for (auto& n : tune)
            {
                const double f = 440 * std::pow (2.0, (n.pitch - 69) / 12.0);
                for (int i = (int) (n.at * sr); i < (int) ((n.at + n.len) * sr) - 200; ++i)
                {
                    const double t = i / sr - n.at;
                    double x = 0;
                    for (int k = 1; k <= 6; ++k) x += std::sin (2 * juce::MathConstants<double>::pi * f * k * t) / (k * k);
                    b.setSample (0, i, (float) (0.4 * x * juce::jmin (1.0, t * 100)));
                }
            }
            mel.deleteFile();
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (mel), sr, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        roomtone::Studio st;
        st.newProject (dir.getChildFile ("a2m.roomtone").getFullPathName().toStdString());
        st.setTempo (120);
        int t = st.addAudioTrack ("Hum");
        CHECK (st.addAudioRegion (t, mel.getFullPathName().toStdString(), 2.0));
        const int m = st.audioToMidi (st.regions (t)[0].id);
        CHECK (m > t);
        auto rs = m >= 0 ? st.regions (m) : std::vector<roomtone::Region> {};
        CHECK (rs.size() == 1 && rs[0].midi && std::abs (rs[0].start - 2.0) < 1e-6);
        auto ns = rs.empty() ? std::vector<roomtone::Note> {} : st.regionNotes (rs[0].id);
        std::printf ("  audio to MIDI:");
        for (auto& n : ns) std::printf (" %d@%.2f+%.2f", n.pitch, n.startBeat, n.lengthBeats);
        std::printf ("  (want 60@0 64@1 67@2 69@3.5, ~1 beat each)\n");
        bool ok = ns.size() == 4;
        for (size_t i = 0; ok && i < 4; ++i)
            ok = ns[i].pitch == tune[i].pitch && std::abs (ns[i].startBeat - tune[i].at * 2) < 0.15 && std::abs (ns[i].lengthBeats - 1) < 0.25;
        CHECK (ok);
    }

    // ---- Auto-mix: a too-quiet vocal and a too-loud part end up near their usual levels
    {
        roomtone::Studio st;
        st.newProject (dir.getChildFile ("automix.roomtone").getFullPathName().toStdString());
        int v = st.addAudioTrack ("Lead vocal"), a = st.addAudioTrack ("Synth"), b2 = st.addAudioTrack ("Pad");
        st.addAudioRegion (v, dir.getChildFile ("sharp.wav").getFullPathName().toStdString(), 0.0);
        st.addAudioRegion (a, dir.getChildFile ("melody.wav").getFullPathName().toStdString(), 0.0);
        st.addAudioRegion (b2, dir.getChildFile ("melody.wav").getFullPathName().toStdString(), 0.0);
        st.setTrackVolumeDb (v, -20);
        st.setTrackVolumeDb (a, 4);
        auto lines = st.autoMix();
        for (auto& l : lines) std::printf ("  auto-mix: %s\n", l.c_str());
        CHECK (lines.size() == 3);
        CHECK (st.trackInfo (v).volumeDb > -20 + 8 && std::abs (st.trackInfo (v).pan) < 1e-3);
        CHECK (st.trackInfo (a).volumeDb < 4 - 4);
        CHECK (st.trackInfo (a).pan * st.trackInfo (b2).pan < 0);   // the two parts spread to either side
        CHECK (std::abs (st.trackInfo (a).volumeDb - st.trackInfo (b2).volumeDb) < 0.5f);   // same sound, same level
        CHECK (st.canUndo());
        st.undo();
        CHECK (std::abs (st.trackInfo (v).volumeDb + 20) < 0.05f && std::abs (st.trackInfo (a).volumeDb - 4) < 0.05f);
    }

    // ---- Space maker (sidechain) and Mic Mod
    {
        auto writeTones = [&] (const char* name, std::vector<std::pair<double, double>> tones, double from, double to, double len) {
            const double sr = 48000;
            juce::AudioBuffer<float> b (1, (int) (len * sr));
            b.clear();
            for (int i = (int) (from * sr); i < (int) (to * sr); ++i)
                for (auto& [f, a] : tones) b.addSample (0, i, (float) (a * std::sin (2 * juce::MathConstants<double>::pi * f * i / sr)));
            auto f = dir.getChildFile (name);
            f.deleteFile();
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (f), sr, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            return f.getFullPathName().toStdString();
        };
        const auto bed = writeTones ("bed.wav", { { 200, 0.2 }, { 3000, 0.2 } }, 0, 2.5, 2.5);
        const auto voice = writeTones ("voice.wav", { { 3100, 0.3 } }, 1.0, 2.0, 2.5);
        auto mag = [] (const juce::AudioBuffer<float>& b, double sr, double f, double a, double len) {
            const int s0 = (int) (a * sr), n = (int) (len * sr);
            double re = 0, im = 0;
            for (int i = 0; i < n; ++i) { const double w = 2 * juce::MathConstants<double>::pi * f * (s0 + i) / sr; re += b.getSample (0, s0 + i) * std::cos (w); im += b.getSample (0, s0 + i) * std::sin (w); }
            return 20 * std::log10 (2 * std::sqrt (re * re + im * im) / n + 1e-12);
        };
        auto mixOf = [&] (bool spacer, juce::AudioBuffer<float>& b, double& sr, int& source) {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("space.roomtone").getFullPathName().toStdString());
            int a = st.addAudioTrack ("Guitars"), v = st.addAudioTrack ("Vocal");
            st.addAudioRegion (a, bed, 0);
            st.addAudioRegion (v, voice, 0);
            if (spacer)
            {
                int e = st.addTrackEffect (a, "space");
                st.setEffectParam (a, e, "amount", 9);
                CHECK (st.setEffectSidechain (a, e, v));
                source = st.effectSidechain (a, e);
            }
            auto out = dir.getChildFile ("space.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return false;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        juce::AudioBuffer<float> off, on; double sr = 48000; int src = -1;
        CHECK (mixOf (false, off, sr, src));
        CHECK (mixOf (true, on, sr, src));
        CHECK (src == 1);
        const double clashCut = mag (off, sr, 3000, 1.3, 0.5) - mag (on, sr, 3000, 1.3, 0.5);
        const double lowCut = mag (off, sr, 200, 1.3, 0.5) - mag (on, sr, 200, 1.3, 0.5);
        const double beforeCut = mag (off, sr, 3000, 0.3, 0.5) - mag (on, sr, 3000, 0.3, 0.5);
        std::printf ("  space maker: guitars at 3 kHz -%.1f dB while the vocal sings there, at 200 Hz -%.1f dB, before the vocal -%.1f dB\n",
                     clashCut, lowCut, beforeCut);
        CHECK (clashCut > 4);
        CHECK (std::abs (lowCut) < 1 && std::abs (beforeCut) < 1);

        // Mic Mod: no amount = no change; telephone takes the lows away
        const auto low = writeTones ("low.wav", { { 100, 0.3 }, { 1500, 0.1 } }, 0, 1.5, 1.5);
        auto micOf = [&] (int target, double amount, juce::AudioBuffer<float>& b) {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("mic.roomtone").getFullPathName().toStdString());
            int t = st.addAudioTrack ("Vocal");
            st.addAudioRegion (t, low, 0);
            int e = st.addTrackEffect (t, "micmod");
            st.setEffectParam (t, e, "target", target);
            st.setEffectParam (t, e, "amount", amount);
            st.setEffectParam (t, e, "lowcut", 0);
            auto out = dir.getChildFile ("mic.wav");
            st.renderTo (out.getFullPathName().toStdString());
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        };
        juce::AudioBuffer<float> flat, phone;
        micOf (7, 0, flat);
        micOf (7, 100, phone);
        const double lows = mag (flat, sr, 100, 0.5, 0.5) - mag (phone, sr, 100, 0.5, 0.5);
        const double mids = mag (flat, sr, 1500, 0.5, 0.5) - mag (phone, sr, 1500, 0.5, 0.5);
        std::printf ("  mic mod: telephone takes 100 Hz down %.1f dB, 1.5 kHz changes %+.1f dB\n", lows, -mids);
        CHECK (lows > 20 && mids < 0);
    }

    // ---- Pads (the pad sampler)
    {
        auto file = dir.getChildFile ("pads.roomtone");
        auto burst = dir.getChildFile ("burst.wav").getFullPathName().toStdString();   // 330 Hz for 1 s
        auto renderOf = [&] (roomtone::Studio& st, juce::AudioBuffer<float>& b, double& sr) {
            auto out = dir.getChildFile ("pads.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return false;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        auto periodHz = [] (const juce::AudioBuffer<float>& b, double sr, double at) {
            const int s0 = (int) (at * sr), n = (int) (0.1 * sr);
            double best = -1; int lagBest = 0;
            for (int lag = (int) (sr / 1500); lag < (int) (sr / 100); ++lag)
            {
                double c = 0, e1 = 0, e2 = 0;
                for (int i = 0; i < n; ++i) { const double a = b.getSample (0, s0 + i), d = b.getSample (0, s0 + i + lag); c += a * d; e1 += a * a; e2 += d * d; }
                const double r = c / std::sqrt (e1 * e2 + 1e-20);
                if (r > best + 1e-9) { best = r; lagBest = lag; }
                if (best > 0.95 && r < best - 0.3) break;
            }
            return lagBest ? sr / lagBest : 0.0;
        };
        auto rmsAt = [] (const juce::AudioBuffer<float>& b, double sr, double a, double len) { return b.getRMSLevel (0, (int) (a * sr), (int) (len * sr)); };
        {
            roomtone::Studio st;
            st.newProject (file.getFullPathName().toStdString());
            st.setTempo (120);
            const int t = st.addPadTrack ("Pads");
            CHECK (t >= 0 && st.isPadTrack (t) && st.trackInfo (t).instrument);
            CHECK (st.loadPad (t, 0, burst));
            CHECK (std::abs (st.padSeconds (t, 0) - 1.0) < 0.01 && ! st.padPeaks (t, 0).empty());
            auto up = st.pad (t, 0);
            up.pitch = 12;
            st.beginEdit();
            CHECK (st.copyPad (t, 0, 1));
            st.setPad (t, 1, up);
            auto hold = st.pad (t, 0);
            hold.mode = 1;
            st.setPad (t, 2, hold);
            // pad 1 (one-shot) a short tap at 0 s; pad 2 (octave up) at 2 s; pad 3 (hold) tapped at 4 s
            CHECK (st.addMidiRegion (t, 0, 12, { { 36, 0, 0.1, 110 }, { 37, 4, 0.1, 110 }, { 38, 8, 0.1, 110 } }));
            juce::AudioBuffer<float> b; double sr = 48000;
            CHECK (renderOf (st, b, sr));
            const double f0 = periodHz (b, sr, 0.3), f1 = periodHz (b, sr, 2.3);
            const float oneShotLate = rmsAt (b, sr, 0.8, 0.1), holdLate = rmsAt (b, sr, 4.3, 0.1), holdEarly = rmsAt (b, sr, 4.0, 0.03);
            std::printf ("  pads: pad 1 %.1f Hz, pad 2 (+12) %.1f Hz; one-shot still playing at 0.8 s (%.3f); hold stopped after the tap (%.4f vs %.3f)\n",
                         f0, f1, oneShotLate, holdLate, holdEarly);
            CHECK (std::abs (f0 - 330) < 6 && std::abs (f1 - 660) < 12);
            CHECK (oneShotLate > 0.05f && holdLate < 0.002f && holdEarly > 0.05f);
            // chop: 8 equal parts of the melody onto pads 16-23
            CHECK (st.chopToPads (t, dir.getChildFile ("melody.wav").getFullPathName().toStdString(), 16, 1) == 8);
            CHECK (std::abs (st.pad (t, 19).start - 3.0 / 8) < 1e-4 && std::abs (st.pad (t, 19).end - 4.0 / 8) < 1e-4);
            CHECK (st.chopToPads (t, dir.getChildFile ("melody.wav").getFullPathName().toStdString(), 32, 0) >= 4);   // 4 notes: 4 hits
            {
                // one note of the melody on its own, for a one-shot instrument
                const auto mel = dir.getChildFile ("melody.wav").getFullPathName().toStdString();
                const auto one = st.oneShotFrom (mel, 1);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (one.empty() ? nullptr : fm.createReaderFor (juce::File (one)));
                const double len = rd ? rd->lengthInSamples / rd->sampleRate : 0;
                std::printf ("  one-shot from a loop: hit 2 of %d, %.2f s, in %s\n", st.countHits (mel), len, juce::File (one).getParentDirectory().getFileName().toRawUTF8());
                CHECK (st.countHits (mel) >= 4 && len > 0.1 && len < 1.6 && juce::File (one).getParentDirectory().getFileName() == "Samples");
                const int s1 = st.addSamplerTrack ("One-shot", one, 0);
                CHECK (s1 >= 0 && st.samplerInfo (s1).mode == 0);
            }
            // resample the song onto pad 48
            const auto res = st.resampleSong (t, 48);
            CHECK (! res.empty() && juce::File (res).existsAsFile() && st.padSeconds (t, 48) > 1);
            CHECK (st.save());
        }
        roomtone::Studio again;
        CHECK (again.openProject (file.getFullPathName().toStdString()));
        CHECK (again.isPadTrack (0) && std::abs (again.pad (0, 1).pitch - 12) < 1e-9 && again.pad (0, 2).mode == 1 && again.padSeconds (0, 19) > 0);
    }

    // ---- One-file packs (iPad <-> PC): the song and all its sounds, opened somewhere else
    {
        auto file = dir.getChildFile ("packsrc").getChildFile ("Beat.roomtone");
        file.getParentDirectory().createDirectory();
        auto pack = dir.getChildFile ("Beat.roomtonepack");
        auto dest = dir.getChildFile ("unpacked");
        dest.deleteRecursively();
        dest.createDirectory();
        {
            roomtone::Studio st;
            st.newProject (file.getFullPathName().toStdString());
            int a = st.addAudioTrack ("Vocal");
            CHECK (st.addAudioRegion (a, dir.getChildFile ("melody.wav").getFullPathName().toStdString(), 0));
            int p = st.addPadTrack ("Pads");
            CHECK (st.loadPad (p, 0, dir.getChildFile ("burst.wav").getFullPathName().toStdString()));
            CHECK (st.loadPad (p, 1, dir.getChildFile ("burst.wav").getFullPathName().toStdString()));   // the same sound twice: packed once
            int n = 0;
            CHECK (st.exportPack (pack.getFullPathName().toStdString(), &n));
            std::printf ("  pack: %d sounds, %.0f KB\n", n, pack.getSize() / 1024.0);
            CHECK (n == 2);
        }
        file.getParentDirectory().deleteRecursively();   // the originals are gone, as on another device
        roomtone::Studio other;
        const auto opened = other.importPack (pack.getFullPathName().toStdString(), dest.getFullPathName().toStdString());
        CHECK (! opened.empty());
        CHECK (other.numTracks() == 2 && other.regions (0).size() == 1);
        CHECK (other.isPadTrack (1) && std::abs (other.padSeconds (1, 0) - 1.0) < 0.01 && other.padSeconds (1, 1) > 0);
        CHECK (juce::String (other.pad (1, 0).file).startsWith (dest.getFullPathName()));
        auto out = dir.getChildFile ("unpacked.wav");
        CHECK (other.renderTo (out.getFullPathName().toStdString()));
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        CHECK (b.getRMSLevel (0, 0, juce::jmin (b.getNumSamples(), (int) r->sampleRate)) > 0.01f);   // the vocal plays from the pack
    }

    // ---- Lyricore's whole vocal chain: presets play, in time with the other tracks
    {
        auto clickFile = dir.getChildFile ("clicks.wav");
        {
            const double sr = 48000;
            juce::AudioBuffer<float> b (1, (int) (3 * sr));
            b.clear();
            for (double at : { 0.5, 1.5 })
                for (int i = 0; i < 2400; ++i)
                    b.setSample (0, (int) (at * sr) + i, (float) (0.5 * std::sin (2 * juce::MathConstants<double>::pi * 220 * i / sr) * std::exp (-i / 600.0)));
            clickFile.deleteFile();
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (clickFile), sr, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        auto onsetOf = [&] (int preset) -> double {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("lyr.roomtone").getFullPathName().toStdString());
            int t = st.addAudioTrack ("Vocal");
            st.addAudioRegion (t, clickFile.getFullPathName().toStdString(), 0);
            if (preset >= 0) { int e = st.addTrackEffect (t, "lyricore"); st.setEffectParam (t, e, "preset", preset); }
            auto out = dir.getChildFile ("lyr.wav");
            st.renderTo (out.getFullPathName().toStdString());
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            const float pk = b.getMagnitude (0, (int) (1.3 * r->sampleRate), (int) (0.6 * r->sampleRate));
            for (int i = (int) (1.3 * r->sampleRate); i < b.getNumSamples(); ++i)
                if (std::abs (b.getSample (0, i)) > pk * 0.3f) return i / r->sampleRate;
            return -1;
        };
        const double dry = onsetOf (-1);
        double worst = 0;
        for (const char* name : { "Modern Rap Lead", "Silky R&B", "Hard Tune Trap", "Podcast Clean" })
        {
            const int idx = [&] { auto& ks = roomtone::fxKind ("lyricore")->params[0].choices;
                                  for (int i = 0; i < (int) ks.size(); ++i) if (juce::String (ks[(size_t) i]).endsWith (name)) return i; return -1; }();
            CHECK (idx >= 0);
            const double on = onsetOf (idx);
            CHECK (on > 0);
            worst = juce::jmax (worst, std::abs (on - dry));
        }
        std::printf ("  Lyricore chain: 4 presets play; furthest from the dry timing %.2f ms\n", worst * 1000);
        CHECK (worst < 0.003);
    }

    // ---- Blenda's and Lyricore's full editions on tracks
    {
        auto file = dir.getChildFile ("full.roomtone");
        juce::String program;
        {
            roomtone::Studio st;
            st.newProject (file.getFullPathName().toStdString());
            st.setTempo (120);
            const int t = st.addFullBlendaTrack ("Blenda");
            CHECK (t >= 0 && st.isFullBlendaTrack (t) && st.trackInfo (t).instrument);
            auto* proc = st.hostedEdition (t, -1);
            CHECK (proc != nullptr);   // Blenda is a host now: it starts with four empty slots
            if (proc)
            {
                program = proc->getProgramName (proc->getCurrentProgram());
                if (program.isEmpty()) program = "New patch";
                CHECK (proc->getNumPrograms() >= 1);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            }
            st.addMidiRegion (t, 0, 4, { { 69, 0, 2, 100 } });
            const int v = st.addAudioTrack ("Vocal");
            st.addAudioRegion (v, dir.getChildFile ("melody.wav").getFullPathName().toStdString(), 0);
            const int e = st.addTrackEffect (v, "lyricoreFull");
            CHECK (e == 0 && st.hostedEdition (v, e) != nullptr);
            auto out = dir.getChildFile ("full.wav");
            CHECK (st.renderTo (out.getFullPathName().toStdString()));
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            bool finite = true;
            for (int i = 0; i < b.getNumSamples(); ++i) finite &= std::isfinite (b.getSample (0, i));
            const float level = b.getRMSLevel (0, (int) (0.2 * r->sampleRate), (int) (0.6 * r->sampleRate));
            std::printf ("  full Blenda (%s) + full Lyricore: mix level %.3f\n", program.toRawUTF8(), level);
            CHECK (finite && level > 0.01f);
            CHECK (st.save());
        }
        roomtone::Studio again;
        CHECK (again.openProject (file.getFullPathName().toStdString()));
        auto* p2 = again.hostedEdition (0, -1);
        CHECK (p2 != nullptr);
        if (p2) std::printf ("  reopened Blenda host: '%s' (was '%s')\n", p2->getProgramName (p2->getCurrentProgram()).toRawUTF8(), program.toRawUTF8());
        CHECK (again.hostedEdition (1, 0) != nullptr);
    }

    // ---- arming: an armed instrument track is the one you play and hear; monitoring follows the setting
    {
        roomtone::Studio st;
        st.newProject (dir.getChildFile ("arm.roomtone").getFullPathName().toStdString());
        const int a = st.addInstrumentTrack ("Keys A", "");
        const int b = st.addInstrumentTrack ("Keys B", "");
        st.setTrackArmed (b, true);
        std::printf ("  arm: live %d armed %d instrument %d\n", st.liveTrack(), (int) st.trackInfo (b).armed, (int) st.trackInfo (b).instrument);
        CHECK (st.liveTrack() == b);
        CHECK (st.trackMonitoring (a));                       // on by default
        roomtone::Studio::setDefaultMonitoring (false);
        CHECK (! st.trackMonitoring (a));                     // the setting, for tracks not set either way
        st.setTrackMonitoring (a, true);
        CHECK (st.trackMonitoring (a));
        roomtone::Studio::setDefaultMonitoring (true);
        CHECK (st.liveRecordedNotes (b).empty());             // nothing while not recording
    }

    // ---- Master Session (the mastering suite) on a track: plays, its Output knob works, its settings are saved
    {
        auto file = dir.getChildFile ("mastersession.roomtone");
        auto levelOf = [&] (const juce::File& f) {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (! r) return -1.0f;
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (0, i))) return -2.0f;
            return b.getRMSLevel (0, (int) (0.5 * r->sampleRate), (int) (1.0 * r->sampleRate));
        };
        float full = 0, down = 0;
        {
            roomtone::Studio st;
            st.newProject (file.getFullPathName().toStdString());
            const int v = st.addAudioTrack ("Mix");
            st.addAudioRegion (v, dir.getChildFile ("melody.wav").getFullPathName().toStdString(), 0);
            const int e = st.addTrackEffect (v, "masterSession");
            auto* ms = st.hostedEdition (v, e);
            CHECK (e == 0 && ms != nullptr && ms->getName() == "Master Session");
            if (ms)
            {
                CHECK (ms->getParameters().size() > 100 && ms->hasEditor());
                auto a = dir.getChildFile ("ms0.wav");
                CHECK (st.renderTo (a.getFullPathName().toStdString()));
                full = levelOf (a);
                ms->getParameters()[0]->setValueNotifyingHost (0.5f);   // Output -12 dB
                auto b = dir.getChildFile ("ms12.wav");
                CHECK (st.renderTo (b.getFullPathName().toStdString()));
                down = levelOf (b);
                std::unique_ptr<juce::AudioProcessorEditor> ed (ms->createEditorAndMakeActive());
                CHECK (ed != nullptr && ed->getWidth() > 500);
                if (ed) { juce::Image im (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true); juce::Graphics g (im); ed->paintEntireComponent (g, true);
                          im.getPixelAt (10, 10);
                          juce::PNGImageFormat png; juce::FileOutputStream os (dir.getChildFile ("ms_screen.png")); if (os.openedOk()) { os.setPosition (0); os.truncate(); png.writeImageToStream (im, os); } }
            }
            std::printf ("  Master Session: level %.3f, Output -12 dB %.3f (%.1f dB)\n", full, down, 20 * std::log10 (juce::jmax (1e-6f, down) / juce::jmax (1e-6f, full)));
            CHECK (full > 0.01f && down > 0 && down < full * 0.5f);
            CHECK (st.save());
        }
        roomtone::Studio again;
        CHECK (again.openProject (file.getFullPathName().toStdString()));
        auto* ms2 = again.hostedEdition (0, 0);
        CHECK (ms2 != nullptr && std::abs (ms2->getParameters()[0]->getValue() - 0.5f) < 0.01f);
    }

    // ---- your own plug-ins: a VST3 effect (a test plug-in that halves the level) found by a scan, on a track, saved
    if (const juce::File plugDir ("/home/claude/testplug/b/TestGain_artefacts/Release/VST3"); plugDir.isDirectory())
    {
        roomtone::Studio::addUserPluginFolder (plugDir.getFullPathName().toStdString());
        bool finished = false;
        roomtone::Studio::scanUserPlugins ([&] { finished = true; });
        for (int i = 0; i < 600 && ! finished; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        std::string id;
        for (auto& u : roomtone::Studio::userPlugins())
            if (u.name == "Test Gain") id = u.id;
        std::printf ("  plug-in scan: %s; Test Gain %s\n", roomtone::Studio::userPluginScanStatus().c_str(), id.empty() ? "NOT found" : "found");
        CHECK (! id.empty());
        auto levelOf = [&] (const juce::File& f) {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (! r) return 0.0f;
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return b.getRMSLevel (0, (int) (0.2 * r->sampleRate), (int) (0.8 * r->sampleRate));
        };
        auto file = dir.getChildFile ("plug.roomtone");
        float dry = 0, wet = 0;
        {
            roomtone::Studio st;
            st.newProject (file.getFullPathName().toStdString());
            const int v = st.addAudioTrack ("Vocal");
            st.addAudioRegion (v, dir.getChildFile ("melody.wav").getFullPathName().toStdString(), 0);
            CHECK (st.renderTo (dir.getChildFile ("plug-dry.wav").getFullPathName().toStdString()));
            dry = levelOf (dir.getChildFile ("plug-dry.wav"));
            const int e = st.addTrackEffect (v, "plugin:" + id);
            CHECK (e == 0);
            for (int i = 0; i < 40 && ! st.hostedEdition (v, e); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            CHECK (st.hostedEdition (v, e) != nullptr);
            CHECK (st.trackEffects (v).size() == 1 && st.trackEffects (v)[0].name == "Test Gain");
            CHECK (st.renderTo (dir.getChildFile ("plug-wet.wav").getFullPathName().toStdString()));
            wet = levelOf (dir.getChildFile ("plug-wet.wav"));
            CHECK (st.save());
        }
        std::printf ("  VST3 effect on a track: dry %.4f, through the plug-in %.4f (want half)\n", dry, wet);
        CHECK (dry > 0.001f && std::abs (wet / dry - 0.5f) < 0.02f);
        roomtone::Studio again;
        CHECK (again.openProject (file.getFullPathName().toStdString()));
        for (int i = 0; i < 40 && ! again.hostedEdition (0, 0); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (again.hostedEdition (0, 0) != nullptr && again.trackEffects (0)[0].kind == "plugin");

        // the same VST3 on one MIDI clip only: that clip at half level, the other untouched
        {
            roomtone::Studio mv;
            mv.newProject (dir.getChildFile ("plugmidi.roomtone").getFullPathName().toStdString());
            const int t = mv.addInstrumentTrack ("Keys");
            CHECK (mv.addMidiRegion (t, 0, 4, { { 60, 0, 4, 100 } }) && mv.addMidiRegion (t, 6, 4, { { 60, 0, 4, 100 } }));
            CHECK (mv.renderTo (dir.getChildFile ("pm-dry.wav").getFullPathName().toStdString()));
            const auto rs = mv.regions (t);
            const int key = mv.clipEffectsKey (rs[0].id);
            CHECK (mv.addTrackEffect (key, "plugin:" + id) == 0);
            for (int i = 0; i < 40 && ! mv.hostedEdition (key, 0); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            CHECK (mv.hostedEdition (key, 0) != nullptr);
            CHECK (mv.renderTo (dir.getChildFile ("pm-wet.wav").getFullPathName().toStdString()));
            auto lv = [&] (const char* name, double at) {
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (dir.getChildFile (name)));
                if (! r) return 0.0f;
                juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                return b.getRMSLevel (0, (int) (at * r->sampleRate), (int) (0.8 * r->sampleRate));
            };
            const float d1 = lv ("pm-dry.wav", 0.5), w1 = lv ("pm-wet.wav", 0.5), d2 = lv ("pm-dry.wav", 3.5), w2 = lv ("pm-wet.wav", 3.5);
            std::printf ("  VST3 on one MIDI clip: first clip %.4f -> %.4f (want half), second %.4f -> %.4f (want same)\n", d1, w1, d2, w2);
            CHECK (d1 > 0.001f && std::abs (w1 / d1 - 0.5f) < 0.05f && std::abs (w2 / d2 - 1.0f) < 0.05f);
        }
    }

    // ---- Blenda instruments: sounds list, a synth sound and a sampled piano play in tune, saved with the song
    {
        CHECK (roomtone::Studio::setSoundsFolder (ROOMTONE_BLENDA_PRESETS));
        auto sounds = roomtone::Studio::sounds();
        std::printf ("  Blenda: %d sounds\n", (int) sounds.size());
        CHECK (sounds.size() >= 400);
        const bool haveLibrary = roomtone::Studio::setSampleLibrary ("/home/claude/BlendaLibrary");
        auto pitchOf = [] (const juce::AudioBuffer<float>& b, double sr, double from, double len) {
            const int s0 = (int) (from * sr), n = (int) (len * sr);
            double best = 0; int bestLag = 0;
            for (int lag = (int) (sr / 2000); lag < (int) (sr / 100); ++lag)
            {
                double c = 0, e1 = 0, e2 = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double a = b.getSample (0, s0 + i), d = b.getSample (0, s0 + i + lag);
                    c += a * d; e1 += a * a; e2 += d * d;
                }
                const double r = c / std::sqrt (e1 * e2 + 1e-20);
                if (r > best + 1e-9) { best = r; bestLag = lag; }
                if (best > 0.93 && r < best - 0.2) break;   // first strong peak: the fundamental
            }
            return bestLag > 0 ? sr / bestLag : 0.0;
        };
        auto findSound = [&] (const char* cat) {
            for (auto& s : sounds) if (juce::String (s.category).containsIgnoreCase (cat)) return s;
            return roomtone::SoundInfo {};
        };
        for (const char* cat : { "Lead", "Piano" })
        {
            auto sound = findSound (cat);
            CHECK (! sound.path.empty());
            if (sound.path.empty() || (juce::String (cat) == "Piano" && ! haveLibrary)) continue;
            roomtone::Studio st;
            auto songFile = dir.getChildFile (juce::String ("blenda_") + cat + ".roomtone");
            st.newProject (songFile.getFullPathName().toStdString());
            st.setTempo (120);
            int t = st.addInstrumentTrack ("Inst", sound.path);
            CHECK (st.trackInfo (t).instrument && st.trackSound (t) != "");
            CHECK (st.addMidiRegion (t, 0, 4, { { 69, 0, 2, 100 } }));   // A4 for 1 s
            auto out = dir.getChildFile ("blenda.wav");
            CHECK (st.renderTo (out.getFullPathName().toStdString()));
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            if (! r) { CHECK (false); continue; }
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            const float level = b.getRMSLevel (0, (int) (0.2 * r->sampleRate), (int) (0.5 * r->sampleRate));
            const double hz = pitchOf (b, r->sampleRate, 0.3, 0.1);
            const double cents = hz > 0 ? 1200 * std::log2 (hz / 440.0) : 9999;
            std::printf ("  %s \"%s\": level %.3f, pitch %.1f Hz (%+.0f cents from A4)\n", cat, st.trackSound (t).c_str(), level, hz, cents);
            CHECK (level > 0.005f);
            CHECK (std::abs (std::remainder (cents, 1200.0)) < 25);   // in tune (any octave)
            CHECK (st.save());
            roomtone::Studio again;
            CHECK (again.openProject (songFile.getFullPathName().toStdString()));
            CHECK (again.trackSound (0) == st.trackSound (t));
            auto other = findSound ("Bass");
            CHECK (st.setTrackSound (t, other.path) && st.trackSound (t) == other.name);
            CHECK (st.undo() && st.trackSound (t) == sound.name);
        }
        if (! haveLibrary) std::printf ("  (no sample library here: the piano check was skipped)\n");
    }

    // ---- Roomtone Sounds (its own instruments and presets): listed under the pack, play in tune, drums hit
    if (juce::File ("/home/claude/RoomtoneSounds/Presets").isDirectory())
    {
        auto pitchOf = [] (const juce::AudioBuffer<float>& b, double sr, double from, double len) {
            const int s0 = (int) (from * sr), n = (int) (len * sr);
            double best = 0; int bestLag = 0;
            for (int lag = (int) (sr / 2000); lag < (int) (sr / 100); ++lag)
            {
                double c = 0, e1 = 0, e2 = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double a = b.getSample (0, s0 + i), d = b.getSample (0, s0 + i + lag);
                    c += a * d; e1 += a * a; e2 += d * d;
                }
                const double r = c / std::sqrt (e1 * e2 + 1e-20);
                if (r > best + 1e-9) { best = r; bestLag = lag; }
                if (best > 0.93 && r < best - 0.2) break;   // first strong peak: the fundamental
            }
            return bestLag > 0 ? sr / bestLag : 0.0;
        };
        CHECK (roomtone::Studio::addSoundPack ("/home/claude/RoomtoneSounds", "Roomtone Sounds"));
        CHECK (roomtone::Studio::addSoundPack ("/home/claude/RoomtoneSounds", "Roomtone Sounds"));   // twice: once
        CHECK (roomtone::Studio::soundPacks().size() == 1);
        int inPack = 0; std::string piano, kit;
        for (auto& s : roomtone::Studio::sounds())
            if (s.pack == "Roomtone Sounds")
            {
                ++inPack;
                if (s.name == "Salamander Concert Grand") piano = s.path;
                if (s.name == "Rock Kit") kit = s.path;
            }
        std::printf ("  Roomtone Sounds: %d presets\n", inPack);
        CHECK (inPack >= 60 && ! piano.empty() && ! kit.empty());
        auto renderOne = [&] (const std::string& sound, std::vector<roomtone::Note> notes, juce::AudioBuffer<float>& b) {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("pack.roomtone").getFullPathName().toStdString());
            st.setTempo (120);
            const int t = st.addInstrumentTrack ("Inst", sound);
            double endBeat = 4;
            for (auto& n : notes) endBeat = std::max (endBeat, n.startBeat + n.lengthBeats + 1);
            CHECK (st.addMidiRegion (t, 0, endBeat, notes));
            auto out = dir.getChildFile ("pack.wav");
            CHECK (st.renderTo (out.getFullPathName().toStdString()));
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            if (! r) return 0.0;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return r->sampleRate;
        };
        juce::AudioBuffer<float> b;
        double sr = renderOne (piano, { { 69, 0, 2, 100 } }, b);
        const double hz = sr > 0 ? pitchOf (b, sr, 0.3, 0.1) : 0;
        const double cents = hz > 0 ? 1200 * std::log2 (hz / 440.0) : 9999;
        std::printf ("  Salamander Concert Grand: level %.3f, pitch %.1f Hz (%+.0f cents from A4)\n",
                     sr > 0 ? b.getRMSLevel (0, (int) (0.2 * sr), (int) (0.5 * sr)) : 0.f, hz, cents);
        CHECK (std::abs (std::remainder (cents, 1200.0)) < 25);
        // re-struck notes don't click: a repeated A4 (each new hit while the last still rings)
        sr = renderOne (piano, { { 69, 0, 0.5, 110 }, { 69, 0.5, 0.5, 70 }, { 69, 1.0, 0.5, 100 } }, b);
        double worst = 0;
        for (double at : { 0.25, 0.5 })   // the 2nd and 3rd hits (beats -> seconds at 120 bpm)
            for (int i = (int) (at * sr) - 32; i < (int) (at * sr) + 4; ++i)
                worst = std::max (worst, (double) std::abs (b.getSample (0, i + 1) - b.getSample (0, i)));
        std::printf ("  repeated piano note: biggest step at a re-strike %.4f\n", worst);
        CHECK (worst < 0.05);
        sr = renderOne (kit, { { 36, 0, 0.25, 110 }, { 38, 1, 0.25, 110 }, { 42, 2, 0.25, 100 } }, b);
        const float kick = sr > 0 ? b.getMagnitude (0, 0, (int) (0.4 * sr)) : 0.f;
        const float snare = sr > 0 ? b.getMagnitude (0, (int) (0.5 * sr), (int) (0.4 * sr)) : 0.f;
        std::printf ("  Rock Kit: kick peak %.2f, snare peak %.2f\n", kick, snare);
        CHECK (kick > 0.05f && snare > 0.05f);

        // Roomtone Instruments (the instruments pack that ships with the app): listed, in tune, kits hit, pads hold
        if (juce::File ("/home/claude/RoomtoneInstruments/Presets").isDirectory())
        {
            CHECK (roomtone::Studio::addSoundPack ("/home/claude/RoomtoneInstruments", "Roomtone Instruments"));
            std::map<std::string, std::string> ri;
            for (auto& s : roomtone::Studio::sounds()) if (s.pack == "Roomtone Instruments") ri[s.name] = s.path;
            std::printf ("  Roomtone Instruments: %d\n", (int) ri.size());
            CHECK (ri.size() >= 60);
            for (auto [name, note] : { std::pair { "Upright Piano", 62 }, std::pair { "Reverb Grand", 69 }, std::pair { "Double Bass", 50 }, std::pair { "Plucked Guitar", 64 },
                                       std::pair { "Violin Section", 72 }, std::pair { "Flute", 76 }, std::pair { "FM Strings", 60 }, std::pair { "Harmonium", 57 } })
            {
                juce::AudioBuffer<float> bb;
                const double r = renderOne (ri[name], { { note, 0, 1.5, 100 } }, bb);
                const double want = 440.0 * std::pow (2.0, (note - 69) / 12.0);
                const double got = r > 0 ? pitchOf (bb, r, 0.25, note < 50 ? 0.15 : 0.08) : 0;
                const double c = got > 0 ? 1200 * std::log2 (got / want) : 9999;
                std::printf ("    %-16s note %d: %.1f Hz (%+.0f cents)\n", name, note, got, c);
                CHECK (std::abs (std::remainder (c, 1200.0)) < 30);
            }
            juce::AudioBuffer<float> bb;
            double r = renderOne (ri["LM-1 Kit"], { { 36, 0, 0.25, 110 }, { 38, 1, 0.25, 110 } }, bb);
            CHECK (r > 0 && bb.getMagnitude (0, 0, (int) (0.4 * r)) > 0.05f && bb.getMagnitude (0, (int) (0.5 * r), (int) (0.4 * r)) > 0.05f);
            r = renderOne (ri["Bell Pad"], { { 60, 0, 16, 100 } }, bb);   // held 8 s: twice as long as it was recorded
            const float late = r > 0 ? bb.getRMSLevel (0, (int) (7.0 * r), (int) (0.4 * r)) : 0.f, early = r > 0 ? bb.getRMSLevel (0, (int) (1.0 * r), (int) (0.4 * r)) : 0.f;
            std::printf ("    Bell Pad held: %.3f at 1 s, %.3f at 7 s\n", early, late);
            CHECK (late > early * 0.4f);

            // sampling an instrument: Upright Piano, every octave, becomes "Sampled Piano" in My Instruments, in tune
            {
                roomtone::Studio sm;
                sm.newProject (dir.getChildFile ("sm.roomtone").getFullPathName().toStdString());
                const int it = sm.addInstrumentTrack ("Piano", ri["Upright Piano"]);
                roomtone::Studio::setMyInstrumentsFolder (dir.getChildFile ("My Instruments").getFullPathName().toStdString());
                roomtone::Studio::SampleSettings ss;
                ss.name = "Sampled Piano"; ss.lowNote = 48; ss.highNote = 72; ss.step = 12; ss.noteSeconds = 1.0; ss.tailSeconds = 0.5;
                std::string err;
                const auto preset = sm.sampleInstrument (it, ss, &err);
                std::printf ("  sampled an instrument: %s %s\n", preset.c_str(), err.c_str());
                CHECK (! preset.empty() && sm.regions (it).empty());   // the notes it played are gone again
                int listed = 0;
                for (auto& s : roomtone::Studio::sounds()) if (s.pack == "My Instruments" && s.name == "Sampled Piano") ++listed;
                CHECK (listed == 1);
                // My Instruments sorted by kind: from the name, or the kind chosen when it was made
                {
                    auto pd = dir.getChildFile ("My Instruments/Presets/My Instruments");
                    pd.getChildFile ("Augmented BRASS Sound 01.json").replaceWithText ("{\"name\":\"x\"}");
                    pd.getChildFile ("Night Thing.json").replaceWithText ("{\"name\":\"y\",\"type\":\"Pads\"}");
                    std::map<std::string, std::string> kind;
                    for (auto& s : roomtone::Studio::sounds()) if (s.pack == "My Instruments") kind[s.name] = s.category;
                    std::printf ("    My Instruments kinds: piano=%s brass=%s chosen=%s\n", kind["Sampled Piano"].c_str(),
                                 kind["Augmented BRASS Sound 01"].c_str(), kind["Night Thing"].c_str());
                    CHECK (kind["Sampled Piano"] == "Pianos" && kind["Augmented BRASS Sound 01"] == "Brass" && kind["Night Thing"] == "Pads");
                    pd.getChildFile ("Augmented BRASS Sound 01.json").deleteFile();
                    pd.getChildFile ("Night Thing.json").deleteFile();
                }
                juce::AudioBuffer<float> sb;
                const double r2 = renderOne (preset, { { 60, 0, 1.0, 100 } }, sb);
                const double got = r2 > 0 ? pitchOf (sb, r2, 0.2, 0.08) : 0;
                const double c = got > 0 ? 1200 * std::log2 (got / 261.63) : 9999;
                std::printf ("    Sampled Piano note 60: %.1f Hz (%+.0f cents)\n", got, c);
                CHECK (std::abs (std::remainder (c, 1200.0)) < 30);
            }

            // the same sounds in a slot of Blenda's full edition (which otherwise only hosts plugins)
            {
                std::unique_ptr<juce::AudioProcessor> bp (roomtone::makeFullBlenda());
                const int listed = roomtone::blendaPackSoundsForTests (bp.get());
                std::printf ("    in Blenda's slots: %d sounds listed\n", listed);
                CHECK (listed >= 60);
                bp->setPlayConfigDetails (0, 2, 48000, 512);
                bp->prepareToPlay (48000, 512);
                CHECK (roomtone::blendaLoadSoundForTests (bp.get(), 0, juce::File (ri["Upright Piano"])));
                juce::Thread::sleep (1500);   // its recordings load in the background
                juce::AudioBuffer<float> ob (2, 512);
                float peak = 0, silentPeak = 0;
                for (int blk = 0; blk < 94; ++blk)   // 1 s
                {
                    juce::MidiBuffer mb;
                    if (blk == 0) mb.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
                    if (blk == 60) mb.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
                    ob.clear();
                    bp->processBlock (ob, mb);
                    peak = std::max (peak, ob.getMagnitude (0, 512));
                }
                CHECK (roomtone::blendaLoadSoundForTests (bp.get(), 0, juce::File()) == false);   // not a sound: nothing changes
                std::printf ("    Upright Piano in slot 1: peak %.3f\n", peak);
                CHECK (peak > 0.02f);
                (void) silentPeak;
                bp->releaseResources();
            }
        }

        // editing the sound and the morph wheel: saved with the song, undoable, the centre = the sound itself
        {
            auto song = dir.getChildFile ("edit.roomtone");
            roomtone::Studio st;
            st.newProject (song.getFullPathName().toStdString());
            st.setTempo (120);
            const int t = st.addInstrumentTrack ("Keys", piano);
            CHECK (st.canEditSound (t) && ! st.soundEdited (t));
            CHECK (st.addMidiRegion (t, 0, 4, { { 60, 0, 1, 100 }, { 64, 0, 1, 100 }, { 67, 0, 1, 100 } }));
            auto bright = [&] (roomtone::Studio& s) {   // share of the level above 2.5 kHz
                auto out = dir.getChildFile ("edit.wav");
                s.renderTo (out.getFullPathName().toStdString());
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
                juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                double hi = 0, all = 0, lp = 0;
                const double a = std::exp (-2 * juce::MathConstants<double>::pi * 2500 / r->sampleRate);
                for (int i = 0; i < (int) (0.5 * r->sampleRate); ++i)
                {
                    const double x = b.getSample (0, i);
                    lp = lp * a + x * (1 - a);
                    hi += (x - lp) * (x - lp); all += x * x;
                }
                return all > 0 ? hi / all : 0.0;
            };
            const double plain = bright (st);
            st.beginEdit();   // a dark filter, then undo it (one step)
            CHECK (st.setSoundParam (t, "l1.f.type", 2) && st.setSoundParam (t, "l1.f.cutoff", 400));
            const double dark = bright (st);
            CHECK (st.undo() && st.soundParam (t, "l1.f.cutoff") > 1000 && std::abs (bright (st) - plain) < plain * 0.05);
            CHECK (dark < plain * 0.6);
            st.beginEdit();
            CHECK (st.setSoundParam (t, "l1.a.rel", 2.5f) && std::abs (st.soundParam (t, "l1.a.rel") - 2.5f) < 1e-4f);
            CHECK (st.soundEdited (t));
            st.beginEdit();
            CHECK (st.setSoundMorph (t, -1.f, 0.f));   // all the way to Warm
            const double warm = bright (st);
            st.beginEdit();
            CHECK (st.setSoundMorph (t, 1.f, 0.f));    // all the way to Bright
            const double brighter = bright (st);
            std::printf ("  morph wheel: highs %.4f plain, %.4f warm, %.4f bright; Warm = \"%s\"\n", plain, warm, brighter,
                         roomtone::BlendaPlugin::morphDirectionName (3));
            CHECK (warm < plain * 0.7 && brighter > plain * 1.15);
            CHECK (std::abs (st.soundParam (t, "l1.eq.high")) < 1e-4f);              // the edit value is untouched
            CHECK (st.soundParamPlaying (t, "l1.eq.high") > 8.f);                     // the wheel plays on top
            CHECK (st.undo() && st.soundMorph (t).first < -0.99f);                   // back to Warm
            CHECK (st.redo() && st.soundMorph (t).first > 0.99f);
            CHECK (st.save());
            roomtone::Studio again;
            CHECK (again.openProject (song.getFullPathName().toStdString()));
            CHECK (std::abs (again.soundParam (0, "l1.a.rel") - 2.5f) < 1e-3f && again.soundMorph (0).first > 0.99f);
            CHECK (again.soundParamPlaying (0, "l1.eq.high") > 8.f);
            CHECK (again.resetSoundEdits (0) && ! again.soundEdited (0) && std::abs (again.soundParam (0, "l1.a.rel") - 2.5f) > 0.1f);
            CHECK (again.soundMacroName (0, 0) == "Tone" && again.soundMacroUsed (0, 0));
            CHECK (! again.sampleInstruments().empty());
        }
    }

    // ---- the sampler: slices at the hits, chromatic playing, saved with the song
    {
        auto hitsFile = dir.getChildFile ("hits.wav");
        {
            const double sr = 44100;
            juce::AudioBuffer<float> b (2, (int) (2.0 * sr));
            b.clear();
            for (int h = 0; h < 4; ++h)
                for (int i = 0; i < (int) (0.3 * sr); ++i)
                {
                    const float v = 0.6f * std::exp (-i / (0.05f * (float) sr)) * (float) std::sin (2 * juce::MathConstants<double>::pi * 220 * i / sr);
                    b.setSample (0, (int) (h * 0.5 * sr) + i, v); b.setSample (1, (int) (h * 0.5 * sr) + i, v);
                }
            hitsFile.deleteFile();
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (hitsFile), sr, 2, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        roomtone::Studio st;
        auto song = dir.getChildFile ("sampler.roomtone");
        st.newProject (song.getFullPathName().toStdString());
        st.setTempo (120);
        int t = st.addSamplerTrack ("Sampler", hitsFile.getFullPathName().toStdString(), 1);
        CHECK (t >= 0 && st.trackInfo (t).instrument);
        auto info = st.samplerInfo (t);
        std::printf ("  sampler: %d slices at", (int) info.slices.size());
        for (double x : info.slices) std::printf (" %.3f", x);
        std::printf (" s\n");
        CHECK (info.slices.size() == 4);
        for (size_t i = 0; i < info.slices.size() && i < 4; ++i) CHECK (std::abs (info.slices[i] - 0.5 * (double) i) < 0.02);
        auto render = [&] (juce::AudioBuffer<float>& b, double& sr) {
            auto out = dir.getChildFile ("sampler_out.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return false;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            if (! r) return false;
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        CHECK (st.addMidiRegion (t, 0, 4, { { 37, 0, 1, 100 } }));   // pad 2 for half a second
        juce::AudioBuffer<float> b; double sr = 44100;
        CHECK (render (b, sr));
        CHECK (b.getRMSLevel (0, 0, (int) (0.2 * sr)) > 0.02f);
        // chromatic: C5 plays the recording an octave up (count rising zero crossings of the first hit)
        CHECK (st.setSamplerMode (t, 0) && st.samplerInfo (t).mode == 0);
        auto crossings = [&] () {
            int n = 0;
            for (int i = 1; i < (int) (0.1 * sr); ++i) n += b.getSample (0, i - 1) < 0 && b.getSample (0, i) >= 0;
            return n;
        };
        st.deleteRegion (st.regions (t)[0].id);
        CHECK (st.addMidiRegion (t, 0, 4, { { 60, 0, 1, 100 } }));
        CHECK (render (b, sr));
        const int at60 = crossings();
        std::printf ("  sampler across the keys: C4 %d cycles in 0.1 s (22 in the recording)\n", at60);
        const int at37 = at60 / 3;
        st.deleteRegion (st.regions (t)[0].id);
        CHECK (st.addMidiRegion (t, 0, 4, { { 72, 0, 1, 100 } }));
        CHECK (render (b, sr));
        const int at72 = crossings();
        std::printf ("  sampler across the keys: C5 %d cycles in 0.1 s (the recording is 22 at C4)\n", at72);
        CHECK (std::abs (at72 - 44) <= 2 && at37 < at72);
        CHECK (st.save());
        {
            roomtone::Studio again;
            CHECK (again.openProject (song.getFullPathName().toStdString()));
            CHECK (again.samplerInfo (0).mode == 0 && again.samplerInfo (0).file == hitsFile.getFullPathName().toStdString());
        }
        CHECK (st.setSamplerMode (t, 2) && st.samplerInfo (t).slices.size() == 16);   // 16 equal slices
        CHECK (st.undo() && st.samplerInfo (t).mode == 0);
    }

    // ---- loops: follow the song's tempo and key; lengthening repeats them
    {
        CHECK (roomtone::Studio::inputLabel ({ 0, 0 }) == "Input 1 (mono)" && roomtone::Studio::inputLabel ({ 2, 3 }) == "Inputs 3 + 4 (stereo)");
        CHECK (roomtone::Studio::setLoopsFolder (ROOMTONE_LOOPS));
        auto all = roomtone::Studio::loops();
        std::printf ("  loops: %d\n", (int) all.size());
        CHECK (all.size() >= 40);
        auto find = [&] (const char* n) { for (auto& l : all) if (l.name == n) return l; return roomtone::LoopEntry {}; };
        auto render = [&] (roomtone::Studio& st, juce::AudioBuffer<float>& b, double& sr) {
            auto out = dir.getChildFile ("loop_out.wav");
            if (! st.renderTo (out.getFullPathName().toStdString())) return false;
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
            if (! r) return false;
            sr = r->sampleRate;
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            return true;
        };
        {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("loops.roomtone").getFullPathName().toStdString());
            st.setTempo (120);
            auto drums = find ("Rock Beat - Tight Dry Kit");   // 110 bpm, 2 bars
            CHECK (drums.bpm == 110);
            int t = st.addAudioTrack ("Loop");
            CHECK (st.addLoop (t, drums, 0));
            auto r = st.regions (t)[0];
            CHECK (std::abs (r.length - 4.0) < 1e-3);           // 2 bars at 120 bpm
            CHECK (st.trimRegion (r.id, 0, 8.0));                // 4 bars: plays twice
            juce::AudioBuffer<float> b; double sr = 44100;
            CHECK (render (st, b, sr));
            const float first = b.getRMSLevel (0, 0, (int) (4 * sr)), second = b.getRMSLevel (0, (int) (4 * sr), (int) (4 * sr));
            std::printf ("  drum loop: first pass %.3f, repeat %.3f\n", first, second);
            CHECK (first > 0.01f && std::abs (second / first - 1) < 0.15f);
        }
        auto bassAt = [&] (int key, bool minor = true) -> double {
            roomtone::Studio st;
            st.newProject (dir.getChildFile ("loopkey.roomtone").getFullPathName().toStdString());
            st.setTempo (120);
            st.setKey (key, minor);
            int t = st.addAudioTrack ("Bass");
            st.addLoop (t, find ("Root Pulse Bass - Analog Fat Bass"), 0);   // A minor, 120 bpm
            juce::AudioBuffer<float> b; double sr = 44100;
            render (st, b, sr);
            // the first bar is one note (A in A minor): its period by autocorrelation (35-400 Hz)
            const int s0 = (int) (0.3 * sr), n = (int) (0.12 * sr);
            double best = -1; int bestLag = 0;
            for (int lag = (int) (sr / 400); lag < (int) (sr / 35); ++lag)
            {
                double c = 0, e1 = 0, e2 = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double a = b.getSample (0, s0 + i), d = b.getSample (0, s0 + i + lag);
                    c += a * d; e1 += a * a; e2 += d * d;
                }
                const double rr = c / std::sqrt (e1 * e2 + 1e-20);
                if (rr > best) { best = rr; bestLag = lag; }
            }
            return bestLag > 0 ? sr / bestLag : 0.0;
        };
        const double inA = bassAt (9), inB = bassAt (11), inF = bassAt (5);
        const double up = 1200 * std::log2 (inB / inA), down = 1200 * std::log2 (inF / inA);
        std::printf ("  bass loop: A minor %.1f Hz; in B minor %+.0f cents (want +200), in F minor %+.0f cents (want -400)\n", inA, up, down);
        CHECK (inA > 40);
        CHECK (std::abs (up - 200) < 25 && std::abs (down + 400) < 25);
        // a minor loop in a major song plays in the relative minor: A minor in C major stays put, in D major goes to B minor
        const double inC = bassAt (0, false), inD = bassAt (2, false);
        const double c0 = 1200 * std::log2 (inC / inA), d0 = 1200 * std::log2 (inD / inA);
        std::printf ("  bass loop: in C major %+.0f cents (want 0), in D major %+.0f cents (want +200)\n", c0, d0);
        CHECK (std::abs (c0) < 25 && std::abs (d0 - 200) < 25);
    }

    // ---- live co-editing: two copies of a song kept in step through the operations each side sends
    {
        auto live = dir.getChildFile ("live");
        live.deleteRecursively();
        auto da = live.getChildFile ("A"), db = live.getChildFile ("B");
        da.createDirectory(); db.createDirectory();
        // a recording that only A has
        auto take = da.getChildFile ("take1.wav");
        {
            juce::AudioBuffer<float> b (1, 48000);
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.2f * (float) std::sin (2 * juce::MathConstants<double>::pi * 330 * i / 48000));
            juce::WavAudioFormat wavf;
            std::unique_ptr<juce::AudioFormatWriter> w (wavf.createWriterFor (new juce::FileOutputStream (take), 48000, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        roomtone::Studio a, b;
        a.newProject (da.getChildFile ("song.roomtone").getFullPathName().toStdString());
        a.setTempo (100);
        a.addInstrumentTrack ("Keys");
        CHECK (a.save());
        da.getChildFile ("song.roomtone").copyFileTo (db.getChildFile ("song.roomtone"));   // B opens the same version
        CHECK (b.openProject (db.getChildFile ("song.roomtone").getFullPathName().toStdString()));
        roomtone::LiveSync la (a.liveState(), da, da.getChildFile ("Live media")), lb (b.liveState(), db, db.getChildFile ("Live media"));
        la.onApplied = [&] (const juce::ValueTree& t) { a.liveApplied (t); };
        lb.onApplied = [&] (const juce::ValueTree& t) { b.liveApplied (t); };
        CHECK (la.fingerprint() == lb.fingerprint());
        // the "server": what one side sends, the other applies; audio files are copied like an upload + download
        auto deliver = [&] (roomtone::LiveSync& from, roomtone::LiveSync& to) {
            const auto ops = from.takeOutgoing();
            for (auto& [tok, f] : from.takeMediaToUpload())
            {
                to.mediaFile (tok).getParentDirectory().createDirectory();
                f.copyFileTo (to.mediaFile (tok));
            }
            return ops.isEmpty() || to.applyIncoming (ops);
        };
        // A: a new audio track with the recording, louder keys, a note region
        const int vox = a.addAudioTrack ("Vocal");
        CHECK (a.addAudioRegion (vox, take.getFullPathName().toStdString(), 1.0));
        a.setTrackVolumeDb (0, -4.5f);
        CHECK (a.addMidiRegion (0, 0, 4, { { 60, 0, 1, 100 }, { 64, 1, 1, 90 } }));
        CHECK (la.hasOutgoing());
        // B can't apply it before it has the audio: it says which file it needs
        {
            roomtone::LiveSync probe (b.liveState(), db, db.getChildFile ("Nowhere"));
            juce::StringArray missing;
            auto copyOfOps = la.takeOutgoing();
            live.getChildFile ("ops1.json").replaceWithText (copyOfOps);
            CHECK (! probe.applyIncoming (copyOfOps, &missing) && missing.size() == 1);
            for (auto& [tok, f] : la.takeMediaToUpload())
            {
                lb.mediaFile (tok).getParentDirectory().createDirectory();
                f.copyFileTo (lb.mediaFile (tok));
            }
            CHECK (lb.applyIncoming (copyOfOps));
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);   // Tracktion updates its knobs from the song asynchronously
        std::printf ("  live: A sent %d changes, B applied %d; B has %d tracks, vocal region file %s\n", la.sent, lb.applied,
                     b.numTracks(), b.numTracks() > 1 && ! b.regions (1).empty() ? juce::File (b.regions (1)[0].file).getFileName().toRawUTF8() : "-");
        {
            juce::String va, vb;
            for (auto c : a.liveState()) if (c["id"].toString() == "1010") for (auto p : c) if (p["type"].toString() == "volume") va = p["volume"].toString();
            for (auto c : b.liveState()) if (c["id"].toString() == "1010") for (auto p : c) if (p["type"].toString() == "volume") vb = p["volume"].toString();
            std::printf ("  live: keys volume A %.2f dB (%s), B %.2f dB (%s)\n", a.trackInfo (0).volumeDb, va.toRawUTF8(), b.trackInfo (0).volumeDb, vb.toRawUTF8());
        }
        CHECK (b.numTracks() == 2 && b.trackInfo (1).name == "Vocal" && std::abs (b.trackInfo (0).volumeDb + 4.5f) < 0.01f);
        CHECK (b.regions (1).size() == 1 && juce::File (b.regions (1)[0].file).existsAsFile()
               && juce::File (b.regions (1)[0].file).isAChildOf (db));
        CHECK (b.regions (0).size() == 1);
        CHECK (la.fingerprint() == lb.fingerprint());
        // B answers: renames the vocal, moves the region, deletes the keys' region
        b.setTrackName (1, "Lead vocal");
        CHECK (b.moveRegion (b.regions (1)[0].id, 2.0, 1));
        CHECK (b.deleteRegion (b.regions (0)[0].id));
        CHECK (deliver (lb, la));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        CHECK (a.trackInfo (1).name == "Lead vocal" && a.regions (0).empty() && a.regions (1).size() == 1
               && std::abs (a.regions (1)[0].start - 2.0) < 1e-6);
        CHECK (la.fingerprint() == lb.fingerprint());
        // both change the same thing at once: the copies differ, and a snapshot of the newest puts them back in step
        a.setTrackVolumeDb (1, -10.f);
        b.setTrackVolumeDb (1, -2.f);
        a.setTrackName (0, "Piano");
        const auto fromA = la.takeOutgoing(), fromB = lb.takeOutgoing();
        CHECK (lb.applyIncoming (fromA) && la.applyIncoming (fromB));
        const bool differ = la.fingerprint() != lb.fingerprint();
        CHECK (lb.applySnapshot (la.snapshot()));
        std::printf ("  live: same change on both sides -> copies differ: %s; after a snapshot: %s\n", differ ? "yes" : "no",
                     la.fingerprint() == lb.fingerprint() ? "the same" : "STILL DIFFERENT");
        CHECK (differ && la.fingerprint() == lb.fingerprint() && b.trackInfo (0).name == "Piano");
        CHECK (! lb.hasOutgoing());   // applying what came in is not sent back
        CHECK (b.numTracks() == 2 && b.regions (1).size() == 1);
        // the song still plays and saves after all that
        CHECK (b.save() && b.renderTo (db.getChildFile ("mix.wav").getFullPathName().toStdString()));
    }

    // stems: one WAV per track that plays, with its own sound; muted tracks are skipped
    {
        auto tone = [&] (const char* name, double hz) {
            auto f = dir.getChildFile (name);
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 44100, 1, 16, {}, 0));
            juce::AudioBuffer<float> b (1, 44100 * 2);
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.4f * (float) std::sin (2 * juce::MathConstants<double>::pi * hz * i / 44100));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            return f;
        };
        roomtone::Studio sm;
        sm.newProject (dir.getChildFile ("stems.roomtone").getFullPathName().toStdString());
        const int a = sm.addAudioTrack ("Low"), b = sm.addAudioTrack ("High"), c = sm.addAudioTrack ("Muted");
        sm.addAudioRegion (a, tone ("stem_low.wav", 220).getFullPathName().toStdString(), 0);
        sm.addAudioRegion (b, tone ("stem_high.wav", 880).getFullPathName().toStdString(), 0);
        sm.addAudioRegion (c, tone ("stem_mute.wav", 440).getFullPathName().toStdString(), 0);
        sm.setTrackMute (c, true);
        auto sd = dir.getChildFile ("Stems");
        sd.deleteRecursively();
        const int n = sm.renderStems (sd.getFullPathName().toStdString());
        auto files = sd.findChildFiles (juce::File::findFiles, false, "*.wav");
        files.sort();
        std::printf ("  stems: %d written:", n);
        for (auto& f : files) std::printf (" \"%s\"", f.getFileName().toRawUTF8());
        std::printf ("\n");
        CHECK (n == 2 && files.size() == 2 && files[0].getFileName() == "01 Low.wav" && files[1].getFileName() == "02 High.wav");
        if (files.size() == 2)
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (files[1]));
            juce::AudioBuffer<float> buf (2, (int) r->lengthInSamples);
            r->read (&buf, 0, (int) r->lengthInSamples, 0, true, true);
            int crossings = 0;   // 880 Hz: about 880 upward crossings a second
            const int sr = (int) r->sampleRate;
            for (int i = sr / 4 + 1; i < sr / 4 + sr / 2; ++i) if (buf.getSample (0, i - 1) <= 0 && buf.getSample (0, i) > 0) ++crossings;
            std::printf ("    02 High.wav: %.0f Hz\n", crossings * 2.0);
            CHECK (std::abs (crossings * 2.0 - 880) < 30);
        }
    }

    std::printf ("%d checks, %d failed\n", checks, failed);
    return failed == 0 ? 0 : 1;
}
