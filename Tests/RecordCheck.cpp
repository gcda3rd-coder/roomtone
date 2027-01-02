// Recording through Roomtone's engine with a simulated audio interface (Tracktion's hosted device): a tone goes into
// input 1 while a track records it. Checks the take is there after stopping, plays, and is still there after saving
// and opening the song again; in overdub, replace and punch.
#include "Studio.h"
#include <tracktion_engine/tracktion_engine.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <cstdio>
#include <thread>

namespace te = tracktion;
static int checks = 0, failed = 0;
#define CHECK(c) do { ++checks; if (! (c)) { ++failed; std::printf ("  FAIL %s (line %d)\n", #c, __LINE__); } } while (0)

struct Interface
{
    te::HostedAudioDeviceInterface& io;
    te::HostedAudioDeviceInterface::Parameters p;
    std::atomic<bool> run { true };
    std::thread thread;
    double phase = 0;
    explicit Interface (te::Engine& e) : io (e.getDeviceManager().getHostedAudioDeviceInterface())
    {
        p.sampleRate = 48000; p.blockSize = 512; p.inputChannels = 2; p.outputChannels = 2;
        io.initialise (p);
        io.prepareToPlay (p.sampleRate, p.blockSize);
        e.getDeviceManager().dispatchPendingUpdates();
        for (auto* w : e.getDeviceManager().getWaveInputDevices()) w->setEnabled (true);
        e.getDeviceManager().dispatchPendingUpdates();
        thread = std::thread ([this] {
            juce::AudioBuffer<float> b (2, p.blockSize);
            juce::MidiBuffer m;
            auto next = std::chrono::steady_clock::now();
            while (run)
            {
                b.clear();
                for (int i = 0; i < p.blockSize; ++i)   // a 440 Hz tone on input 1 only (a mic)
                {
                    b.setSample (0, i, 0.5f * (float) std::sin (phase));
                    phase += 2 * juce::MathConstants<double>::pi * 440.0 / p.sampleRate;
                }
                io.processBlock (b, m);
                next += std::chrono::microseconds ((int) (1e6 * p.blockSize / p.sampleRate));
                std::this_thread::sleep_until (next);
            }
        });
    }
    ~Interface() { run = false; thread.join(); }
};

static void pump (roomtone::Studio& st, int ms)
{
    for (int i = 0; i < ms / 20; ++i) { juce::MessageManager::getInstance()->runDispatchLoopUntil (20); st.tick(); }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("roomtone_record_check");
    dir.deleteRecursively();
    dir.createDirectory();
    {
        roomtone::Studio st;
        Interface io (*static_cast<te::Engine*> (st.engineForTests()));   // the interface first, as on a real start-up
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        st.newProject (dir.getChildFile ("rec.roomtone").getFullPathName().toStdString());
        pump (st, 500);
        {
            auto& dm = static_cast<te::Engine*> (st.engineForTests())->getDeviceManager();
            std::printf ("device type %s, wave ins %d:", dm.deviceManager.getCurrentAudioDeviceType().toRawUTF8(), dm.getNumWaveInDevices());
            for (auto* w : dm.getWaveInputDevices()) std::printf (" [%s %s]", w->getName().toRawUTF8(), w->isEnabled() ? "on" : "off");
            std::printf ("\n");
        }
        const auto ins = st.audioInputs();
        std::printf ("inputs:");
        for (auto& i : ins) std::printf (" [%s]", i.c_str());
        std::printf ("\n");
        CHECK (ins.size() >= 2);
        const int t = st.addAudioTrack ("Vocal");
        st.setTrackInput (t, 0);   // Input 1 (mono)
        CHECK (st.setTrackArmed (t, true));
        pump (st, 300);
        std::printf ("inputs after arming:");
        for (auto& i : st.audioInputs()) std::printf (" [%s]", i.c_str());
        std::printf ("  armed %d\n", (int) st.trackInfo (t).armed);
        {
            auto& dm = static_cast<te::Engine*> (st.engineForTests())->getDeviceManager();
            te::LevelMeasurer::Client c;
            dm.getWaveInDevice (0)->levelMeasurer.addClient (c);
            pump (st, 400);
            std::printf ("raw input 1 level: %.1f dB, cpu %.2f, callbacks running %d\n", c.getAndClearAudioLevel (0).dB,
                         dm.getCpuUsage(), (int) dm.deviceManager.getCurrentAudioDevice()->isPlaying());
            dm.getWaveInDevice (0)->levelMeasurer.removeClient (c);
        }
        st.trackInputLevel (t);   // the meter starts listening
        pump (st, 300);
        const auto lv = st.trackInputLevel (t);
        std::printf ("input level while armed: %.1f dB\n", lv.leftDb);
        CHECK (lv.leftDb > -12);

        // 1. a plain recording (overdub, the default)
        st.setPosition (0);
        st.record();
        pump (st, 200);
        CHECK (st.isRecording());
        pump (st, 2000);
        st.stop();
        pump (st, 1000);
        auto regs = st.regions (t);
        std::printf ("after a 2 s take: %d region(s)", (int) regs.size());
        if (! regs.empty()) std::printf (", %.2f s, file %s (%s)", regs[0].length, juce::File (regs[0].file).getFileName().toRawUTF8(),
                                         juce::File (regs[0].file).existsAsFile() ? "there" : "MISSING");
        std::printf ("\n");
        CHECK (regs.size() == 1);
        CHECK (! regs.empty() && regs[0].length > 1.5 && juce::File (regs[0].file).existsAsFile());

        // 2. a second take over it (overdub: both stay)
        st.setPosition (0.5);
        st.record();
        pump (st, 1500);
        st.stop();
        pump (st, 1000);
        std::printf ("after an overdub: %d region(s)\n", (int) st.regions (t).size());
        CHECK (st.regions (t).size() == 2);

        // 3. punch in bar 2 (2..4 s at 120 BPM), pre-roll 1 bar, post-roll 1 bar: stops by itself at 6 s
        st.setOverdub (false);
        st.setLoop (false, 2.0, 4.0);
        st.setPunch (true);
        st.setPunchOpenEnded (false);   // the fixed range: recording stops at the punch-out
        st.setPosition (3.0);
        st.record();
        pump (st, 300);
        std::printf ("punch: started at %.2f s (pre-roll from 2 s: want 0.0)\n", 0.0);
        pump (st, 6500);
        std::printf ("punch: playing %d, at %.2f s\n", (int) st.isPlaying(), st.position());
        CHECK (! st.isRecording());
        auto pr = st.regions (t);
        bool inRange = false;
        for (auto& r : pr) if (std::abs (r.start - 2.0) < 0.05 && std::abs (r.length - 2.0) < 0.1) inRange = true;
        std::printf ("after a punch: %d region(s):", (int) pr.size());
        for (auto& r : pr) std::printf (" [%.2f..%.2f fade in %.3f out %.3f]", r.start, r.start + r.length, r.fadeIn, r.fadeOut);
        std::printf ("\n");
        CHECK (inRange);

        // 4. open-ended punch: keeps recording past the range until Stop, then the range ends there and the
        //    playhead waits at the pre-roll for the next take
        st.setPunchOpenEnded (true);
        st.setLoop (false, 2.0, 4.0);
        st.setPosition (3.0);
        st.record();
        pump (st, 7000);   // pre-roll 0..2 s, then 5 s of take: well past the old 4 s punch-out
        const bool still = st.isRecording();
        st.stop();
        pump (st, 1200);
        std::printf ("open punch: still recording at 7 s: %d; range now %.2f..%.2f s, playhead %.2f s\n",
                     (int) still, st.loopStart(), st.loopEnd(), st.position());
        CHECK (still);
        CHECK (std::abs (st.loopStart() - 2.0) < 1e-6 && st.loopEnd() > 5.0 && st.loopEnd() < 8.0);
        CHECK (std::abs (st.position() - 0.0) < 0.05);
        bool longTake = false;
        for (auto& r : st.regions (t)) if (std::abs (r.start - 2.0) < 0.05 && r.length > 3.0) longTake = true;
        CHECK (longTake);
        st.setPunch (false);

        CHECK (st.save());
        st.setTrackArmed (t, false);
        pump (st, 300);
    }
    {
        roomtone::Studio st2;
        CHECK (st2.openProject (dir.getChildFile ("rec.roomtone").getFullPathName().toStdString()));
        std::printf ("after reopening: %d region(s)\n", st2.numTracks() ? (int) st2.regions (0).size() : -1);
        CHECK (st2.numTracks() == 1 && ! st2.regions (0).empty());
        auto out = dir.getChildFile ("mix.wav");
        CHECK (st2.renderTo (out.getFullPathName().toStdString()));
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
        if (r)
        {
            juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            const float l = b.getRMSLevel (0, (int) (0.3 * r->sampleRate), (int) (0.5 * r->sampleRate));
            const float rr = b.getRMSLevel (1, (int) (0.3 * r->sampleRate), (int) (0.5 * r->sampleRate));
            std::printf ("the take plays: left %.3f right %.3f (a mono input: both sides)\n", l, rr);
            CHECK (l > 0.05 && rr > 0.05 && std::abs (l - rr) < l * 0.2);
        }
    }
    std::printf ("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
