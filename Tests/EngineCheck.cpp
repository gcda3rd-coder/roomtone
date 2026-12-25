// Headless check of the studio engine: builds a short song (drums-free synth track + an audio track), mixes it,
// renders it offline and checks the result is real audio of the right length and level. Exit code 0 = pass.
#include "Studio.h"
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

    std::printf ("%d checks, %d failed\n", checks, failed);
    return failed == 0 ? 0 : 1;
}
