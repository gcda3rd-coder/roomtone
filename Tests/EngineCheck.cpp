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
        // reopen the saved project
        roomtone::Studio again;
        CHECK (again.openProject (dir.getChildFile ("song.tracktionedit").getFullPathName().toStdString()));
        CHECK (again.numTracks() == 2);
        CHECK (std::abs (again.tempo() - 120) < 1e-6);
    }
    std::printf ("%d checks, %d failed\n", checks, failed);
    return failed == 0 ? 0 : 1;
}
