#include "Studio.h"
#include "UserPlugins.h"
#include "EqPlugin.h"
#include "FxPlugin.h"
#include "PadPlugin.h"
#include "HostedPlugin.h"
#include "lyricore/modules/PitchModule.h"
#include "BlendaPlugin.h"
#include "MidiClock.h"
#include "NudgePlugin.h"
#include <tracktion_engine/tracktion_engine.h>
#include <map>
#include <set>
#include <mutex>

namespace te = tracktion;
using namespace std::literals;

namespace roomtone {

namespace {
    // track colours for new tracks (own palette)
    constexpr uint32_t kPalette[] = { 0xff8a7cf0, 0xff4fc3c9, 0xfff2a65a, 0xffe8607a, 0xff7cc96b, 0xff5a9cf2,
                                      0xffd47ce0, 0xfff2d35a };

    struct Meter : te::LevelMeasurer::Client
    {
        explicit Meter (te::LevelMeasurer& m) : measurer (m) { measurer.addClient (*this); }
        ~Meter() { measurer.removeClient (*this); }
        Level read()
        {
            return { getAndClearAudioLevel (0).dB, getAndClearAudioLevel (1).dB };
        }
        te::LevelMeasurer& measurer;
    };
}

// How the audio device's channels become Roomtone inputs and outputs: every input on its own (a mic on input 1
// records as a mono track, centred), then the inputs in stereo pairs (a keyboard or stereo source); outputs in pairs.
struct RoomtoneBehaviour : te::EngineBehaviour
{
    bool isDescriptionOfWaveDevicesSupported() override { return true; }
    void describeWaveDevices (std::vector<te::WaveDeviceDescription>& out, juce::AudioIODevice& d, bool isInput) override
    {
        const auto names = isInput ? d.getInputChannelNames() : d.getOutputChannelNames();
        const int n = names.size();
        auto nameOf = [&] (int i) { return names[i].isNotEmpty() ? names[i] : juce::String ("Input ") + juce::String (i + 1); };
        if (isInput)
        {
            // a mono input feeds both sides of the track from its one channel, so a mic is heard (and recorded) in the
            // middle, not just on the left
            for (int i = 0; i < n; ++i)
                out.push_back (te::WaveDeviceDescription (nameOf (i), te::ChannelConfiguration ({ te::ChannelIndex (i, juce::AudioChannelSet::left),
                                                                                                    te::ChannelIndex (i, juce::AudioChannelSet::right) }), true));
            for (int i = 0; i + 1 < n; i += 2)
                out.push_back (te::WaveDeviceDescription::withNumChannels (nameOf (i) + " + " + nameOf (i + 1) + " (stereo)", (uint32_t) i, 2, true));
        }
        else
            for (int i = 0; i < n; i += 2)
                out.push_back (te::WaveDeviceDescription::withNumChannels (i + 1 < n ? names[i] + " + " + names[i + 1] : names[i],
                                                                          (uint32_t) i, i + 1 < n ? 2u : 1u, true));
    }
};

// tells the engine which song is open: it uses that to say which track live MIDI is going to, so the notes
// you record show while you play (without it they only appeared when you stopped)
struct RoomtoneUI : te::UIBehaviour
{
    std::function<te::Edit*()> current;
    te::Edit* getLastFocusedEdit() override { return current ? current() : nullptr; }
};

static std::atomic<bool> defaultMonitor { true };   // monitoring for tracks not set either way (Recording menu)

struct Studio::Impl : private juce::ChangeListener
{
    Studio& owner;
    te::Engine engine { "Roomtone", std::make_unique<RoomtoneUI>(), std::make_unique<RoomtoneBehaviour>() };
    std::unique_ptr<te::Edit> edit;
    juce::File file;
    std::map<uint64_t, std::unique_ptr<Meter>> meters;   // by track id
    std::unique_ptr<Meter> masterMeter;
    std::map<te::InputDevice*, std::unique_ptr<Meter>> inputMeters;
    std::map<te::InputDevice*, std::pair<juce::uint32, Level>> inputReadings;
    te::InputDeviceInstance* inputFor (te::Track*);
    void applyMonitoring();
    void applyRecordMode();   // overdub or replace, for every input
    void applyLowLatency (bool recordingNow);
    void tidyNewTakes();
    double barSeconds() const;
    std::set<uint64_t> clipsBefore;
    bool wasRecording = false;
    bool punchTake = false, openPunch = false;   // this take is a punch take (open-ended: its range was opened up)
    double lastRecPos = 0;
    // the audio inputs can be swapped for new ones when the audio device changes: their meter hooks are let go
    // without touching the (maybe gone) inputs
    void dropInputMeters() { for (auto& [d, m] : inputMeters) (void) m.release(); inputMeters.clear(); inputReadings.clear(); }
    te::LevelMeasurer* masterMeasurer = nullptr;
    std::map<std::string, std::vector<float>> peakCache;
    juce::AudioFormatManager formats;

    explicit Impl (Studio& o) : owner (o)
    {
        if (auto* ui = dynamic_cast<RoomtoneUI*> (&engine.getUIBehaviour())) ui->current = [this] { return edit.get(); };
        {   // Roomtone's swing grooves: the off-beat 1/8 or 1/16 moves up to half a step late (75% swing at full strength)
            auto& gm = engine.getGrooveTemplateManager();
            gm.useParameterizedGrooves (true);
            for (int div : { 8, 16 })
            {
                const juce::String name = "Roomtone Swing " + juce::String (div);
                if (gm.getTemplateByName (name)) continue;
                auto xml = juce::parseXML ("<GROOVETEMPLATE name=\"" + name + "\" numberOfNotes=\"2\" notesPerBeat=\"" + juce::String (div / 4)
                                           + "\" parameterized=\"1\"><SHIFT delta=\"0.0\"/><SHIFT delta=\"1.0\"/></GROOVETEMPLATE>");
                te::GrooveTemplate gt (xml.get());
                gm.updateTemplate (gm.getNumTemplates(), gt);
            }
        }
        formats.registerBasicFormats();
        engine.getPluginManager().createBuiltInType<EqPlugin>();
        engine.getPluginManager().createBuiltInType<FxPlugin>();
        engine.getPluginManager().createBuiltInType<BlendaPlugin>();
        engine.getPluginManager().createBuiltInType<PadPlugin>();
        engine.getPluginManager().createBuiltInType<BlendaFullPlugin>();
        engine.getPluginManager().createBuiltInType<LivePlayPlugin>();
        engine.getPluginManager().createBuiltInType<NudgePlugin>();
        auto& dm = engine.getDeviceManager();
        (void) dm.createVirtualMidiDevice (kKeyboardName);   // fails harmlessly once it exists (it is remembered)
        dm.rescanMidiDeviceList();                            // the list is rebuilt on the next message-loop tick
        dm.addChangeListener (&deviceWatch);
    }

    mutable juce::AudioDeviceManager::LevelMeter::Ptr inputMeter;

    // after the audio device changes (settings, unplugging), armed audio tracks are armed again on the new inputs
    struct DeviceWatch : juce::ChangeListener
    {
        explicit DeviceWatch (Impl& o) : owner (o) {}
        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            owner.dropInputMeters();
            juce::Timer::callAfterDelay (300, [this, alive = std::weak_ptr<int> (owner.alive)] { if (! alive.expired()) { owner.rearm(); owner.applyChannelRouting(); } });
        }
        Impl& owner;
    };
    std::shared_ptr<int> alive = std::make_shared<int> (0);
    DeviceWatch deviceWatch { *this };
    void rearm()
    {
        if (! edit) return;
        auto tracks = te::getAudioTracks (*edit);
        for (int i = 0; i < tracks.size(); ++i)
            if ((bool) tracks[i]->state.getProperty ("roomtoneArmed", false) && ! isInstrument (tracks[i]))
                owner.setTrackArmed (i, true);
    }

    static constexpr const char* kKeyboardName = "Roomtone keyboard";
    int live = -1;
    // notes played into tracks while recording (for the live view): from Tracktion's key-change dispatcher
    struct LiveMidi : te::MidiInputDevice::MidiKeyChangeDispatcher::Listener
    {
        Impl& impl;
        juce::SharedResourcePointer<te::MidiInputDevice::MidiKeyChangeDispatcher> dispatcher;
        std::map<int, std::vector<Studio::LiveNote>> notes;
        explicit LiveMidi (Impl& i) : impl (i) { dispatcher->listeners.add (this); }
        ~LiveMidi() override { dispatcher->listeners.remove (this); }
        void midiKeyStateChanged (te::AudioTrack* at, const juce::Array<int>& on, const juce::Array<int>& vels, const juce::Array<int>& off) override
        {
            if (! impl.edit || ! impl.edit->getTransport().isRecording() || at == nullptr || &at->edit != impl.edit.get()) return;
            if (! (bool) at->state.getProperty ("roomtoneArmed", false)) return;
            int idx = -1;
            for (int i = 0; i < impl.owner.numTracks(); ++i) if (impl.track (i) == at) { idx = i; break; }
            if (idx < 0) return;
            const double now = impl.edit->getTransport().getPosition().inSeconds();
            auto& v = notes[idx];
            for (int k = 0; k < off.size(); ++k)
                for (auto it = v.rbegin(); it != v.rend(); ++it)
                    if (it->pitch == off[k] && it->end < 0) { it->end = juce::jmax (it->start + 0.02, now); break; }
            for (int k = 0; k < on.size(); ++k)
                v.push_back ({ on[k], k < vels.size() ? vels[k] : 100, now, -1.0 });
        }
    };
    std::unique_ptr<LiveMidi> liveMidi;
    double recordStart = 0;
    int routedInputs = -1;   // MIDI inputs when live play was routed (re-route when one is added)

    int midiInputCount() const
    {
        int n = 0;
        for (auto* in : edit->getAllInputDevices())
        {
            auto t = in->getInputDevice().getDeviceType();
            n += t == te::InputDevice::physicalMidiDevice || t == te::InputDevice::virtualMidiDevice;
        }
        return n;
    }

    // the per-channel inputs "Roomtune ch 1..16": each passes one MIDI channel from every MIDI port
    static juce::String channelDeviceName (int ch) { return "Roomtune ch " + juce::String (ch); }
    static int channelOf (te::InputDevice& d)
    {
        const auto n = d.getName();
        return n.startsWith ("Roomtune ch ") ? n.fromLastOccurrenceOf (" ", false, false).getIntValue() : 0;
    }
    te::VirtualMidiInputDevice* channelDevice (int ch, bool make)
    {
        auto& dm = engine.getDeviceManager();
        auto find = [&]() -> te::VirtualMidiInputDevice* {
            for (auto& d : dm.getMidiInDevices())
                if (d->getName() == channelDeviceName (ch)) return dynamic_cast<te::VirtualMidiInputDevice*> (d.get());
            return nullptr; };
        auto* v = find();
        if (! v && make) { dm.createVirtualMidiDevice (channelDeviceName (ch)); v = find(); }
        if (! v) return nullptr;
        juce::StringArray ids;   // listens to every physical MIDI port
        for (auto& d : dm.getMidiInDevices())
            if (dynamic_cast<te::PhysicalMidiInputDevice*> (d.get())) ids.add (d->getDeviceID());
        if (v->getMIDIInputSourceDevices() != ids) v->setMIDIInputSourceDevices (ids);
        for (int c = 1; c <= 16; ++c) if (v->isChannelAllowed (c) != (c == ch)) v->setChannelAllowed (c, c == ch);
        if (! v->isEnabled()) v->setEnabled (true);
        if (v->getMonitorMode() != te::InputDevice::MonitorMode::on) v->setMonitorMode (te::InputDevice::MonitorMode::on);
        return v;
    }
    void applyChannelRouting();
    int channelRetries = 0;

    te::VirtualMidiInputDevice* keyboard() const
    {
        for (auto& d : engine.getDeviceManager().getMidiInDevices())
            if (d->getName() == kKeyboardName)
                return dynamic_cast<te::VirtualMidiInputDevice*> (d.get());
        return nullptr;
    }

    // a track's effects chain, or the master's (track Studio::masterTrack)
    // one region's own effects: the effect calls take a key (clipKey) in place of a track index
    std::map<int, uint64_t> clipKeys;
    te::PluginList* plugins (int ti) const
    {
        if (ti == Studio::masterTrack) return &edit->getMasterPluginList();
        if (ti <= Studio::firstClipKey)
        {
            auto it = clipKeys.find (ti);
            if (it == clipKeys.end()) return nullptr;
            auto* c = clip (it->second);
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) return a->getPluginList();
            if (auto* t = c ? dynamic_cast<te::AudioTrack*> (c->getTrack()) : nullptr) return &t->pluginList;   // a MIDI clip's: on its track, marked with the clip
            return nullptr;
        }
        auto* t = track (ti);
        return t ? &t->pluginList : nullptr;
    }

    // a MIDI clip's own effects live in its track's chain, marked "roomtoneClip"; the track's list leaves them out
    std::vector<FxPlugin*> effects (te::PluginList* l, uint64_t onlyClip = 0) const
    {
        std::vector<FxPlugin*> v;
        if (l) for (auto* p : *l) if (auto* f = dynamic_cast<FxPlugin*> (p)) if (f->clipId() == onlyClip) v.push_back (f);
        return v;
    }
    uint64_t midiClipOf (int ti) const
    {
        if (ti > Studio::firstClipKey) return 0;
        auto it = clipKeys.find (ti);
        if (it == clipKeys.end()) return 0;
        return dynamic_cast<te::MidiClip*> (clip (it->second)) ? it->second : 0;
    }
    std::vector<FxPlugin*> effectsOf (int ti) const { return effects (plugins (ti), midiClipOf (ti)); }
    std::vector<FxPlugin*> effects (te::AudioTrack* t) const { return effects (t ? &t->pluginList : nullptr); }

    FxPlugin* effect (int ti, int index) const
    {
        auto v = effectsOf (ti);
        return juce::isPositiveAndBelow (index, (int) v.size()) ? v[(size_t) index] : nullptr;
    }

    int volumeIndex (te::AudioTrack* t) const
    {
        for (int i = 0; i < t->pluginList.size(); ++i)
            if (dynamic_cast<te::VolumeAndPanPlugin*> (t->pluginList[i])) return i;
        return t->pluginList.size();
    }

    // loops with a key move to the song's key, the shorter way round
    void retuneLoops()
    {
        const int key = edit->pitchSequence.getPitch (0)->getPitch() % 12;
        const bool songMinor = edit->pitchSequence.getPitch (0)->getScale() == te::Scale::minor;
        for (auto* t : te::getAudioTracks (*edit))
            for (auto* c : t->getClips())
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                    if (w->state.hasProperty ("roomtoneLoopRoot"))
                    {
                        // a minor loop in a major song goes to the relative minor (A minor in C major), and the other way round
                        int target = key;
                        if (w->state.hasProperty ("roomtoneLoopMinor") && (bool) w->state["roomtoneLoopMinor"] != songMinor)
                            target = songMinor ? key + 3 : key + 9;
                        int d = ((target - (int) w->state["roomtoneLoopRoot"]) % 12 + 12) % 12;
                        if (d > 6) d -= 12;
                        w->setPitchChange ((float) d);
                    }
    }

    bool isInstrument (te::AudioTrack* t) const
    {
        return t && (t->pluginList.getPluginsOfType<te::FourOscPlugin>().size() > 0 || blenda (t) != nullptr || pads (t) != nullptr
                     || fullBlenda (t) != nullptr || vstInstrument (t) != nullptr);
    }

    // one of your VST3 / AU instruments right on the track (no Blenda)
    te::ExternalPlugin* vstInstrument (te::AudioTrack* t) const
    {
        if (t) for (auto* p : t->pluginList) if (auto* e = dynamic_cast<te::ExternalPlugin*> (p)) if (e->isSynth() || (bool) e->state["roomtoneInstrument"]) return e;
        return nullptr;
    }

    // takes the track's instrument away (before another goes in)
    void removeInstruments (te::AudioTrack* t)
    {
        juce::Array<te::Plugin*> gone;
        for (auto* p : t->pluginList)
            if (dynamic_cast<te::FourOscPlugin*> (p) || dynamic_cast<BlendaPlugin*> (p) || dynamic_cast<BlendaFullPlugin*> (p)
                || (dynamic_cast<te::ExternalPlugin*> (p) && p == vstInstrument (t)))
                gone.add (p);
        for (auto* p : gone)
        {
            juce::AudioProcessor* proc = nullptr;
            if (auto* e = dynamic_cast<te::ExternalPlugin*> (p)) proc = e->getAudioPluginInstance();
            else if (auto* f = dynamic_cast<BlendaFullPlugin*> (p)) proc = f->processor();
            if (proc != nullptr && owner.onPluginClosing) owner.onPluginClosing (proc);
            p->deleteFromParent();
        }
    }

    BlendaFullPlugin* fullBlenda (te::AudioTrack* t) const
    {
        if (t) for (auto* p : t->pluginList) if (auto* b = dynamic_cast<BlendaFullPlugin*> (p)) return b;
        return nullptr;
    }

    PadPlugin* pads (te::AudioTrack* t) const
    {
        if (t) for (auto* p : t->pluginList) if (auto* b = dynamic_cast<PadPlugin*> (p)) return b;
        return nullptr;
    }

    // sampling from an input: the audio device's callback copies the chosen channels into a buffer made
    // beforehand (up to 5 minutes), so nothing is allocated while recording
    struct Capture : juce::AudioIODeviceCallback
    {
        std::vector<float> l, r;
        std::atomic<int> written { 0 };
        std::atomic<bool> on { false };
        std::atomic<float> level { 0 };
        int chA = 0, chB = -1;   // indexes among the device's active inputs
        double rate = 48000;
        void audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut, int n,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            for (int c = 0; c < nOut; ++c) if (out[c]) juce::FloatVectorOperations::clear (out[c], n);   // this callback plays nothing
            if (! on.load() || chA >= nIn || ! in[chA]) return;
            const int w = written.load();
            const int k = juce::jmin (n, (int) l.size() - w);
            float pk = 0;
            for (int i = 0; i < k; ++i)
            {
                const float a = in[chA][i], b = chB >= 0 && chB < nIn && in[chB] ? in[chB][i] : a;
                l[(size_t) (w + i)] = a; r[(size_t) (w + i)] = b;
                pk = juce::jmax (pk, std::abs (a), std::abs (b));
            }
            written = w + juce::jmax (0, k);
            level = juce::jmax (pk, level.load() * 0.9f);
        }
        void audioDeviceAboutToStart (juce::AudioIODevice* d) override { rate = d->getCurrentSampleRate(); }
        void audioDeviceStopped() override {}
    };
    std::unique_ptr<Capture> capture;

    BlendaPlugin* blenda (te::AudioTrack* t) const
    {
        if (t) for (auto* p : t->pluginList) if (auto* b = dynamic_cast<BlendaPlugin*> (p)) return b;
        return nullptr;
    }

    EqPlugin* eq (te::AudioTrack* t, bool create) const
    {
        if (! t) return nullptr;
        for (auto* p : t->pluginList)
            if (auto* e = dynamic_cast<EqPlugin*> (p))
                return e;
        if (! create) return nullptr;
        auto p = edit->getPluginCache().createNewPlugin (EqPlugin::xmlTypeName, {});
        int at = 0;   // after an instrument, before volume/pan
        for (int i = 0; i < t->pluginList.size(); ++i)
            if (dynamic_cast<te::VolumeAndPanPlugin*> (t->pluginList[i])) { at = i; break; }
            else at = i + 1;
        t->pluginList.insertPlugin (p, at, nullptr);
        return dynamic_cast<EqPlugin*> (p.get());
    }
    EqPlugin* eqAt (int ti, bool create) const
    {
        if (ti != Studio::masterTrack) return eq (track (ti), create);
        auto& l = edit->getMasterPluginList();
        for (auto* p : l) if (auto* e = dynamic_cast<EqPlugin*> (p)) return e;
        if (! create) return nullptr;
        auto p = edit->getPluginCache().createNewPlugin (EqPlugin::xmlTypeName, {});
        l.insertPlugin (p, 0, nullptr);   // first on the master
        return dynamic_cast<EqPlugin*> (p.get());
    }
    // the MIDI clock follower: a listener on each physical MIDI input, and a timer that acts on what came in
    MidiClockFollower clock;
    std::atomic<bool> following { false };
    struct ClockListen : te::PhysicalMidiInputDevice::Listener
    {
        Impl* o = nullptr; std::string name; te::PhysicalMidiInputDevice* dev = nullptr;
        bool mpc = false;
        void handleIncomingMidiMessage (const juce::MidiMessage& m) override
        {
            const auto st = m.getRawDataSize() > 0 ? m.getRawData()[0] : 0;
            if (st == 0xf8 || st == 0xfa || st == 0xfb || st == 0xfc || st == 0xf2)
            {
                if (o->following) o->clock.handle (m, juce::Time::getMillisecondCounterHiRes() * 0.001, name);
            }
            else if (mpc && o->autoChannels && m.isNoteOn())   // a channel no track has yet: a track gets made for it
            {
                const unsigned bit = 1u << (unsigned) (m.getChannel() - 1);
                if ((o->claimedChannels.load() & bit) == 0) o->newChannels.fetch_or (bit);
            }
        }
    };
    std::vector<std::unique_ptr<ClockListen>> clockListens;
    std::atomic<bool> autoChannels { false };
    std::atomic<unsigned> claimedChannels { 0 }, newChannels { 0 };   // bit c-1 = channel c
    struct ClockTimer : juce::Timer { Studio* s = nullptr; int tick = 0; void timerCallback() override { s->applyMidiClock(); } } clockTimer;
    void listenForClock (bool on)
    {
        for (auto& l : clockListens) if (l->dev) l->dev->removeListener (l.get());
        clockListens.clear();
        if (! on) return;
        for (auto& d : engine.getDeviceManager().getMidiInDevices())
            if (auto* p = dynamic_cast<te::PhysicalMidiInputDevice*> (d.get()))
            {
                auto l = std::make_unique<ClockListen>();
                l->o = this; l->name = p->getName().toStdString(); l->dev = p;
                l->mpc = owner.isMpcPort (l->name);
                p->addListener (l.get());
                clockListens.push_back (std::move (l));
            }
    }

    ~Impl() override { clockTimer.stopTimer(); listenForClock (false); engine.getDeviceManager().removeChangeListener (&deviceWatch); alive.reset(); close(); }

    void close()
    {
        if (edit && owner.onPluginClosing) owner.onPluginClosing (nullptr);
        live = -1;
        meters.clear();
        dropInputMeters();
        masterMeter.reset();
        masterMeasurer = nullptr;
        if (edit)
        {
            edit->getUndoManager().removeChangeListener (this);
            edit->getTransport().stop (false, true);
        }
        edit.reset();
    }

    void opened()
    {
        edit->getAutomationRecordManager().setWritingAutomation (false);   // drawing only, until writing is switched on
        edit->getUndoManager().addChangeListener (this);
        edit->editFileRetriever = [this] { return file; };
        for (auto* t : te::getAudioTracks (*edit))   // songs made before the EQ get one
            eq (t, true);
        applyLowLatency (false);   // plug-ins left off by a recording that didn't finish: back on
        edit->getUndoManager().clearUndoHistory();
        edit->resetChangedStatus();
        syncKey();
    }

    void syncKey()
    {
        auto& p = *edit->pitchSequence.getPitch (0);
        setFxSongKey (p.getPitch() % 12, p.getScale() == te::Scale::minor);
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        if (edit) syncKey();   // undo can change the key
        if (owner.onChange)
            owner.onChange();
    }

    juce::UndoManager& undo() { return edit->getUndoManager(); }

    te::AudioTrack* track (int i) const
    {
        auto tracks = te::getAudioTracks (*edit);
        return juce::isPositiveAndBelow (i, tracks.size()) ? tracks[i] : nullptr;
    }

    int indexOf (te::Track* t) const { return te::getAudioTracks (*edit).indexOf (dynamic_cast<te::AudioTrack*> (t)); }

    te::Clip* clip (uint64_t id) const
    {
        for (auto* t : te::getAudioTracks (*edit))
            for (auto* c : t->getClips())
                if (c->itemID.getRawID() == id)
                    return c;
        return nullptr;
    }

    te::TimePosition tp (double s) const { return te::TimePosition::fromSeconds (juce::jmax (0.0, s)); }
};

Studio::Studio() : impl (std::make_unique<Impl> (*this)) {}
Studio::~Studio() = default;

// ---------------------------------------------------------------- songs

void Studio::newProject (const std::string& path)
{
    impl->close();
    impl->file = juce::File (path);
    impl->edit = te::createEmptyEdit (impl->engine, impl->file);
    for (auto* t : te::getAudioTracks (*impl->edit))   // a new song starts with no tracks; the user adds them
        impl->edit->deleteTrack (t);
    impl->opened();
}

bool Studio::openProject (const std::string& path)
{
    juce::File f (path);
    if (! f.existsAsFile())
        return false;
    auto e = te::loadEditFromFile (impl->engine, f);
    if (! e)
        return false;
    impl->close();
    impl->file = f;
    impl->edit = std::move (e);
    impl->opened();
    impl->applyChannelRouting();   // tracks with a MIDI channel get their input back
    return true;
}

bool Studio::save()
{
    if (! impl->edit)
        return false;
    te::EditFileOperations (*impl->edit).save (false, true, false);
    return impl->file.existsAsFile();
}

bool Studio::saveAs (const std::string& path)
{
    if (! impl->edit)
        return false;
    impl->file = juce::File (path);
    return save();
}

std::string Studio::projectPath() const { return impl->file.getFullPathName().toStdString(); }
bool Studio::hasChanges() const { return impl->edit && impl->edit->hasChangedSinceSaved(); }

void Studio::setSongTag (const std::string& key, const std::string& value)
{
    if (! impl->edit) return;
    const juce::Identifier id ("roomtoneTag_" + juce::String (key));
    if (value.empty()) impl->edit->state.removeProperty (id, nullptr);
    else impl->edit->state.setProperty (id, juce::String (value), nullptr);
}

std::string Studio::songTag (const std::string& key) const
{
    return impl->edit ? impl->edit->state.getProperty ("roomtoneTag_" + juce::String (key)).toString().toStdString() : std::string();
}

void Studio::setTempo (double bpm)
{
    beginEdit();
    impl->edit->tempoSequence.getTempos()[0]->setBpm (juce::jlimit (20.0, 400.0, bpm));
}

double Studio::tempo() const { return impl->edit->tempoSequence.getTempos()[0]->getBpm(); }

static const SampleAnalysis* analysisIfDone (const std::string& file);

bool Studio::detectKey (int& root, bool& minor)
{
    // Krumhansl-Kessler key profiles (how strongly each note of the scale belongs to a key)
    static const double maj[12] { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double mnr[12] { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    double w[12] {};
    double amount = 0;
    auto addKey = [&] (int r, bool m, double weight) {   // a key found in some audio: its profile, as notes
        for (int i = 0; i < 12; ++i) w[(r + i) % 12] += weight * ((m ? mnr : maj)[i] - 2.0);
        amount += weight * 4;
    };
    for (int t = 0; t < numTracks(); ++t)
    {
        if (trackInfo (t).mute || trackIsDrums (t)) continue;
        for (auto& rg : regions (t))
        {
            if (rg.midi)
                for (auto& n : regionNotes (rg.id))
                {
                    const double d = juce::jlimit (0.05, 4.0, n.lengthBeats);
                    w[((n.pitch % 12) + 12) % 12] += d;
                    amount += d;
                }
            else if (! rg.file.empty())
                if (auto* a = analysisIfDone (rg.file))
                {
                    if (a->keyRoot >= 0) addKey (a->keyRoot, a->minor, juce::jlimit (0.5, 8.0, rg.length / 2.0));
                    else if (a->note >= 0) { w[a->note % 12] += 0.5; amount += 0.5; }
                }
        }
        if (isPadTrack (t))
            for (int p = 0; p < 64; ++p)
            {
                const auto ps = pad (t, p);
                if (ps.file.empty()) continue;
                const auto* a = analysisIfDone (ps.file);
                if (! a) continue;
                const int shift = (int) std::lround (ps.pitch);
                if (a->keyRoot >= 0) addKey (((a->keyRoot + shift) % 12 + 12) % 12, a->minor, 1.0);
                else if (a->note >= 0) { w[((a->note + shift) % 12 + 12) % 12] += 0.5; amount += 0.5; }
            }
    }
    if (amount < 6) return false;   // too little to tell
    double mean = 0; for (double x : w) mean += x / 12;
    double best = -2, second = -2; int br = 0; bool bm = false;
    for (int r = 0; r < 12; ++r)
        for (int m = 0; m < 2; ++m)
        {
            const double* prof = m ? mnr : maj;
            double pm = 0; for (int i = 0; i < 12; ++i) pm += prof[i] / 12;
            double num = 0, da = 0, db = 0;
            for (int i = 0; i < 12; ++i)
            {
                const double a = w[(r + i) % 12] - mean, b = prof[i] - pm;
                num += a * b; da += a * a; db += b * b;
            }
            const double c = da > 0 && db > 0 ? num / std::sqrt (da * db) : -1;
            if (c > best) { second = best; best = c; br = r; bm = m == 1; }
            else if (c > second) second = c;
        }
    if (best < 0.5) return false;   // nothing fits well
    root = br;
    minor = bm;
    return true;
}

void Studio::setKey (int root, bool minor)
{
    beginEdit();
    auto& p = *impl->edit->pitchSequence.getPitch (0);
    p.setPitch (60 + (((root % 12) + 12) % 12));
    p.setScaleID (minor ? te::Scale::minor : te::Scale::major);
    impl->retuneLoops();
    impl->syncKey();
}

int Studio::keyRoot() const { return impl->edit->pitchSequence.getPitch (0)->getPitch() % 12; }
bool Studio::keyMinor() const { return impl->edit->pitchSequence.getPitch (0)->getScale() == te::Scale::minor; }

void Studio::setTimeSignature (int num, int den)
{
    beginEdit();
    impl->edit->tempoSequence.getTimeSigs()[0]->setStringTimeSig (juce::String (num) + "/" + juce::String (den));
}

int Studio::timeSigNumerator() const { return impl->edit->tempoSequence.getTimeSigs()[0]->numerator; }
int Studio::timeSigDenominator() const { return impl->edit->tempoSequence.getTimeSigs()[0]->denominator; }

double Studio::beatsToSeconds (double b) const
{
    return impl->edit->tempoSequence.toTime (te::BeatPosition::fromBeats (b)).inSeconds();
}

double Studio::secondsToBeats (double s) const
{
    return impl->edit->tempoSequence.toBeats (impl->tp (s)).inBeats();
}

// ---------------------------------------------------------------- tracks

int Studio::addAudioTrack (const std::string& name)
{
    beginEdit();
    auto n = te::getAudioTracks (*impl->edit).size();
    impl->edit->ensureNumberOfAudioTracks (n + 1);
    auto* t = impl->track (n);
    t->setName (name);
    t->setColour (juce::Colour (kPalette[n % (int) std::size (kPalette)]));
    impl->eq (t, true);
    return n;
}

int Studio::addBusTrack (const std::string& name)
{
    const int n = addAudioTrack (name);
    if (auto* t = impl->track (n))
    {
        t->state.setProperty ("roomtoneBus", true, &impl->edit->getUndoManager());
        t->setColour (juce::Colour (0xff9aa4b2));
    }
    return n;
}

void Studio::setTrackNudgeMs (int ti, double ms)
{
    auto* t = impl->track (ti);
    if (! t) return;
    ms = juce::jlimit (-NudgePlugin::kMaxMs, NudgePlugin::kMaxMs, std::round (ms * 10.0) / 10.0);
    auto* n = t->pluginList.findFirstPluginOfType<NudgePlugin>();
    if (! n && ms == 0) return;
    beginEdit();
    if (! n)
    {
        juce::ValueTree v (te::IDs::PLUGIN);
        v.setProperty (te::IDs::type, NudgePlugin::xmlTypeName, nullptr);
        v.setProperty ("nudgeMs", ms, nullptr);
        if (auto p = impl->edit->getPluginCache().createNewPlugin (v))
            t->pluginList.insertPlugin (p, impl->volumeIndex (t), nullptr);   // last, before volume/pan
        impl->edit->restartPlayback();
        return;
    }
    n->setNudgeMs (ms, &impl->edit->getUndoManager());
}

double Studio::trackNudgeMs (int ti) const
{
    auto* t = impl->track (ti);
    auto* n = t ? t->pluginList.findFirstPluginOfType<NudgePlugin>() : nullptr;
    return n ? n->nudgeMs() : 0.0;
}

bool Studio::isBus (int ti) const
{
    auto* t = impl->track (ti);
    return t && (bool) t->state.getProperty ("roomtoneBus", false);
}

bool Studio::setTrackOutput (int ti, int bus)
{
    auto* t = impl->track (ti);
    if (! t) return false;
    if (bus < 0)
    {
        beginEdit();
        t->getOutput().setOutputToDefaultDevice (false);
        return true;
    }
    auto* b = impl->track (bus);
    if (! b || b == t || ! isBus (bus) || b->getOutput().feedsInto (t)) return false;   // no loops
    beginEdit();
    t->getOutput().setOutputToTrack (b);
    return true;
}

int Studio::trackOutput (int ti) const
{
    auto* t = impl->track (ti);
    if (! t) return -1;
    if (auto* d = t->getOutput().getDestinationTrack())
    {
        auto all = te::getAudioTracks (*impl->edit);
        return all.indexOf (d);
    }
    return -1;
}

namespace {
    std::string& soundsDir() { static std::string d; return d; }
    struct Pack { std::string dir, name; };
    std::vector<Pack>& packs() { static std::vector<Pack> p; return p; }

    // the kind of instrument, from its name: My Instruments are sorted into the same kinds of menus as Roomtone's
    std::string instrumentType (const juce::String& name)
    {
        static const std::vector<std::pair<const char*, std::vector<const char*>>> kinds {   // Roomtone's own types, + a few
            { "Woodwinds", { "bassoon", "flute", "clarinet", "oboe", "sax", "woodwind", "recorder", "piccolo", "pan pipe" } },
            { "Brass", { "brass", "trumpet", "trombone", "tuba", "horn", "cornet", "flugel" } },
            { "Keys", { "rhodes", "wurli", "e-piano", "epiano", "electric piano", "ep ", "organ", "hammond", "clav", "harpsichord", "celesta", "keys" } },
            { "Pianos", { "piano", "grand", "upright" } },
            { "Basses", { "bass", "808", "sub " } },
            { "Guitars", { "guitar", "gtr", "strat", "acoustic" } },
            { "Strings", { "string", "violin", "viola", "cello", "orchestra", "contrabass" } },
            { "Choirs & Vocals", { "choir", "vocal", "voice", "vox", "aah", "ooh" } },
            { "Mallets & Bells", { "bell", "mallet", "marimba", "vibraphone", "vibes", "xylo", "glock", "kalimba", "music box" } },
            { "Plucked", { "pluck", "harp", "koto", "pizz", "sitar", "banjo", "mandolin", "ukulele" } },
            { "Pads", { "pad", "atmos", "ambient", "texture", "drone", "swell" } },
            { "Drums", { "drum", "kick", "snare", "perc", "hat", "tom", "cymbal", "conga", "shaker", "kit" } },
            { "FX", { "fx", "sweep", "riser", "noise", "impact" } },
            { "Synths", { "synth", "lead", "solo", "saw", "square", "analog", "poly", "arp", "juno", "moog", "wave" } } };
        auto n = name.toLowerCase() + " ";
        for (auto& [kind, words] : kinds)
            for (auto* w : words)
                if (n.contains (w)) return kind;
        return "Other";
    }

    void addSoundsIn (const juce::File& d, const std::string& pack, std::vector<SoundInfo>& out)
    {
        auto cats = d.findChildFiles (juce::File::findDirectories, false);
        cats.sort();
        for (auto& c : cats)
        {
            auto files = c.findChildFiles (juce::File::findFiles, false, "*.json");
            files.sort();
            const bool mine = c.getFileName() == "My Instruments";
            for (auto& f : files)
            {
                auto cat = c.getFileName();
                if (mine)   // sorted by kind: the one chosen when it was made, else from its name
                {
                    auto t = juce::JSON::parse (f)["type"].toString();
                    cat = t.isNotEmpty() && t != "My Instruments" ? t : juce::String (instrumentType (f.getFileNameWithoutExtension()));
                }
                out.push_back ({ f.getFileNameWithoutExtension().toStdString(), cat.toStdString(), f.getFullPathName().toStdString(), pack });
            }
        }
    }
}

bool Studio::addSoundPack (const std::string& dir, const std::string& name)
{
    juce::File d (dir);
    if (! d.getChildFile ("Presets").isDirectory()) return false;
    for (auto& p : packs()) if (p.dir == dir) return true;
    BlendaLibrary::get().addFolder (d.getChildFile ("Instruments").getFullPathName().toStdString());
    addBlendaSoundPack (name, d.getChildFile ("Presets"), d.getChildFile ("Instruments"));   // and in Blenda's slots
    packs().push_back ({ dir, name });
    return true;
}

bool Studio::addHiddenSoundPack (const std::string& dir)
{
    juce::File d (dir);
    if (! d.getChildFile ("Instruments").isDirectory()) return false;
    BlendaLibrary::get().addFolder (d.getChildFile ("Instruments").getFullPathName().toStdString());
    return true;
}

namespace { bool& listBlenda() { static bool b = true; return b; } }
void Studio::setListBlendaSounds (bool on) { listBlenda() = on; }

std::vector<std::string> Studio::soundPacks()
{
    std::vector<std::string> out;
    for (auto& p : packs()) out.push_back (p.dir);
    return out;
}

bool Studio::setSoundsFolder (const std::string& dir)
{
    if (! juce::File (dir).isDirectory()) return false;
    soundsDir() = dir;
    return true;
}

std::vector<SoundInfo> Studio::sounds()
{
    std::vector<SoundInfo> out;
    juce::File d (soundsDir());
    if (listBlenda() && ! soundsDir().empty() && d.isDirectory()) addSoundsIn (d, {}, out);
    for (auto& p : packs()) addSoundsIn (juce::File (p.dir).getChildFile ("Presets"), p.name, out);
    return out;
}

namespace {
    std::string& loopsDir() { static std::string d; return d; }
    std::string& transitionsDir() { static std::string d; return d; }
}

bool Studio::setTransitionsFolder (const std::string& dir)
{
    if (! juce::File (dir).getChildFile ("transitions.json").existsAsFile()) return false;
    transitionsDir() = dir;
    return true;
}

bool Studio::setLoopsFolder (const std::string& dir)
{
    if (! juce::File (dir).getChildFile ("loops.json").existsAsFile()) return false;
    loopsDir() = dir;
    return true;
}

std::vector<LoopEntry> Studio::loops()
{
    std::vector<LoopEntry> out;
    for (auto [dirName, file, isTransition] : { std::tuple { loopsDir(), "loops.json", false },
                                                std::tuple { transitionsDir(), "transitions.json", true } })
    {
        if (dirName.empty()) continue;
        juce::File d (dirName);
        auto json = juce::JSON::parse (d.getChildFile (file));
        if (auto* arr = json.getArray())
            for (auto& v : *arr)
            {
                LoopEntry e;
                e.name = v["name"].toString().toStdString();
                e.category = v["category"].toString().toStdString();
                e.path = d.getChildFile (v["file"].toString()).getFullPathName().toStdString();
                e.bpm = v.getProperty ("bpm", 0.0);
                e.beats = v.getProperty ("beats", 0.0);
                e.root = v.getProperty ("root", -1);
                e.minor = v.getProperty ("minor", false);
                e.transition = isTransition;
                e.oneShot = v.getProperty ("oneShot", false);
                e.endsOnDrop = v.getProperty ("endsOnDrop", false);
                e.seconds = v.getProperty ("seconds", 0.0);
                out.push_back (e);
            }
    }
    return out;
}

bool Studio::addLoop (int ti, const LoopEntry& l, double start)
{
    if (l.oneShot) return addAudioRegion (ti, l.path, juce::jmax (0.0, start));   // plays as it is
    auto* t = impl->track (ti);
    juce::File f (l.path);
    if (! t || ! f.existsAsFile() || l.bpm <= 0 || l.beats <= 0) return false;
    beginEdit();
    const double len = beatsToSeconds (secondsToBeats (start) + l.beats) - start;   // the loop's beats at the song's tempo
    auto clip = t->insertWaveClip (juce::String (l.name), f, { { impl->tp (start), impl->tp (start + len) }, {} }, false);
    if (! clip) return false;
    auto& li = clip->getLoopInfo();
    li.setBpm (l.bpm, clip->getAudioFile().getInfo());
    li.setNumBeats (l.beats);
    if (l.root >= 0) li.setRootNote (60 + l.root);
    clip->setTimeStretchMode (te::TimeStretcher::signalsmithDefault);
    clip->setAutoTempo (true);
    if (! l.transition)
        clip->setLoopRangeBeats ({ te::BeatPosition(), te::BeatPosition::fromBeats (l.beats) });   // repeats when lengthened
    if (l.root >= 0)   // follows the song's key: Roomtone sets the shift itself (nearest way, at most 6 semitones)
    {
        clip->state.setProperty ("roomtoneLoopRoot", l.root, nullptr);
        clip->state.setProperty ("roomtoneLoopMinor", l.minor, nullptr);
        impl->retuneLoops();
    }
    return true;
}

bool Studio::setSampleLibrary (const std::string& dir) { return BlendaLibrary::get().setFolder (dir); }
std::string Studio::sampleLibrary() { return BlendaLibrary::get().folder(); }

int Studio::addInstrumentTrack (const std::string& name, const std::string& soundPath)
{
    auto i = addAudioTrack (name);
    auto* t = impl->track (i);
    std::string path = soundPath;
    if (path.empty())   // no sound chosen: a piano if there is one, else the first sound
    {
        auto all = sounds();
        for (auto& s : all) if (path.empty() && juce::String (s.category).containsIgnoreCase ("piano")) path = s.path;
        if (path.empty() && ! all.empty()) path = all.front().path;
    }
    if (! path.empty())
    {
        juce::ValueTree v (te::IDs::PLUGIN);
        v.setProperty (te::IDs::type, BlendaPlugin::xmlTypeName, nullptr);
        auto p = impl->edit->getPluginCache().createNewPlugin (v);
        if (auto* b = dynamic_cast<BlendaPlugin*> (p.get()))
        {
            t->pluginList.insertPlugin (p, 0, nullptr);   // before the EQ
            if (b->loadPresetFile (path, nullptr))
                return i;
            b->deleteFromParent();
        }
    }
    // no Blenda sounds found: Tracktion's built-in synth
    if (auto synth = dynamic_cast<te::FourOscPlugin*> (impl->edit->getPluginCache()
                         .createNewPlugin (te::FourOscPlugin::xmlTypeName, {}).get()))
        t->pluginList.insertPlugin (*synth, 0, nullptr);
    return i;
}

bool Studio::setTrackSound (int ti, const std::string& path)
{
    auto* t = impl->track (ti);
    if (! t) return false;
    beginEdit();
    auto* b = impl->blenda (t);
    if (! b)   // a track with another instrument (Tracktion's synth, Blenda's full edition, a VST3): swap it for this sound
    {
        impl->removeInstruments (t);
        juce::ValueTree v (te::IDs::PLUGIN);
        v.setProperty (te::IDs::type, BlendaPlugin::xmlTypeName, nullptr);
        auto p = impl->edit->getPluginCache().createNewPlugin (v);
        b = dynamic_cast<BlendaPlugin*> (p.get());
        if (! b) return false;
        t->pluginList.insertPlugin (p, 0, nullptr);
    }
    return b->loadPresetFile (path, &impl->undo());
}

namespace {
    BlendaPlugin* editable (BlendaPlugin* b) { return b && ! b->isSampler() ? b : nullptr; }
}
bool Studio::canEditSound (int t) const { return editable (impl->blenda (impl->track (t))) != nullptr; }
float Studio::soundParam (int t, const std::string& id) const
{
    auto* b = editable (impl->blenda (impl->track (t)));
    return b ? b->param (id) : 0.f;
}
float Studio::soundParamPlaying (int t, const std::string& id) const
{
    auto* b = editable (impl->blenda (impl->track (t)));
    return b ? b->playedParam (id) : 0.f;
}
bool Studio::setSoundParam (int t, const std::string& id, float v)
{
    auto* b = editable (impl->blenda (impl->track (t)));
    return b && b->setParam (id, v, &impl->undo());
}
std::string Studio::soundLayerSource (int t, int l) const
{
    auto* b = editable (impl->blenda (impl->track (t)));
    return b ? b->layerSource (l) : std::string();
}
bool Studio::setSoundLayerSource (int t, int l, const std::string& src)
{
    auto* b = editable (impl->blenda (impl->track (t)));
    if (! b) return false;
    beginEdit();
    return b->setLayerSource (l, src, &impl->undo());
}
std::string Studio::soundMacroName (int t, int m) const
{
    auto* b = editable (impl->blenda (impl->track (t)));
    return b ? b->macroName (m) : std::string();
}
bool Studio::soundMacroUsed (int t, int m) const
{
    auto* b = editable (impl->blenda (impl->track (t)));
    return b && b->macroUsed (m);
}
std::pair<float, float> Studio::soundMorph (int t) const
{
    auto* b = editable (impl->blenda (impl->track (t)));
    if (! b) return { 0.f, 0.f };
    auto m = b->morph();
    return { m.x, m.y };
}
bool Studio::setSoundMorph (int t, float x, float y)
{
    auto* b = editable (impl->blenda (impl->track (t)));
    if (! b) return false;
    b->setMorph (x, y, &impl->undo());
    return true;
}
bool Studio::soundEdited (int t) const
{
    auto* b = editable (impl->blenda (impl->track (t)));
    return b && b->edited();
}
bool Studio::resetSoundEdits (int t)
{
    auto* b = editable (impl->blenda (impl->track (t)));
    if (! b) return false;
    beginEdit();
    return b->resetEdits (&impl->undo());
}
std::vector<std::string> Studio::sampleInstruments()
{
    std::vector<std::string> out;
    auto& bank = BlendaLibrary::get().bank;
    for (int i = 0; i < bank.numInstruments(); ++i) out.push_back (bank.instrument (i).name);
    return out;
}

int Studio::addSamplerTrack (const std::string& name, const std::string& path, int mode)
{
    if (! juce::File (path).existsAsFile()) return -1;
    const int i = addAudioTrack (name);
    auto* t = impl->track (i);
    juce::ValueTree v (te::IDs::PLUGIN);
    v.setProperty (te::IDs::type, BlendaPlugin::xmlTypeName, nullptr);
    auto p = impl->edit->getPluginCache().createNewPlugin (v);
    auto* b = dynamic_cast<BlendaPlugin*> (p.get());
    if (! b) return i;
    t->pluginList.insertPlugin (p, 0, nullptr);
    b->setSampler (path, mode, nullptr);
    return i;
}

bool Studio::setSamplerMode (int ti, int mode)
{
    auto* b = impl->blenda (impl->track (ti));
    if (! b || ! b->isSampler()) return false;
    beginEdit();
    return b->setSamplerMode (juce::jlimit (0, 2, mode), &impl->undo());
}

bool Studio::setSamplerFile (int ti, const std::string& path)
{
    auto* b = impl->blenda (impl->track (ti));
    if (! b || ! b->isSampler()) return false;
    beginEdit();
    return b->setSampler (path, b->samplerMode(), &impl->undo());
}

bool Studio::setSamplerTune (int ti, int semis)
{
    auto* b = impl->blenda (impl->track (ti));
    if (! b || ! b->isSampler()) return false;
    beginEdit();
    return b->setSamplerTune (semis, &impl->undo());
}

namespace {
std::map<std::string, SampleAnalysis>& analysisCache() { static std::map<std::string, SampleAnalysis> c; return c; }
std::mutex& analysisLock() { static std::mutex m; return m; }
std::string analysisKey (const std::string& file) { return file + "|" + std::to_string (juce::File (file).getLastModificationTime().toMilliseconds()); }
}

const SampleAnalysis& Studio::analysis (const std::string& file)
{
    std::lock_guard<std::mutex> l (analysisLock());
    auto& cache = analysisCache();
    const auto key = analysisKey (file);
    auto it = cache.find (key);
    if (it == cache.end()) it = cache.emplace (key, analyseSample (file)).first;
    return it->second;
}

// only if it was worked out already (the key detector uses this: it never stops to analyse a long recording)
static const SampleAnalysis* analysisIfDone (const std::string& file)
{
    std::lock_guard<std::mutex> l (analysisLock());
    auto& cache = analysisCache();
    auto it = cache.find (analysisKey (file));
    return it == cache.end() ? nullptr : &it->second;
}

bool Studio::warpRegion (uint64_t id, double bpm, double beats)
{
    auto* w = dynamic_cast<te::WaveAudioClip*> (impl->clip (id));
    if (! w) return false;
    beginEdit();
    if (bpm <= 0)
    {
        w->setAutoTempo (false);
        w->state.removeProperty ("roomtoneBpm", nullptr);
        return true;
    }
    const auto start = w->getPosition().getStart().inSeconds();
    auto& li = w->getLoopInfo();
    li.setBpm (bpm, w->getAudioFile().getInfo());
    li.setNumBeats (beats);
    w->setTimeStretchMode (te::TimeStretcher::signalsmithDefault);
    w->setAutoTempo (true);
    w->state.setProperty ("roomtoneBpm", bpm, nullptr);
    const double len = beatsToSeconds (secondsToBeats (start) + beats) - start;   // its beats at the song's tempo
    w->setPosition ({ { impl->tp (start), impl->tp (start + len) }, {} });
    return true;
}

void Studio::setRegionAnalysis (uint64_t id, const SampleAnalysis& a)
{
    auto* c = impl->clip (id);
    if (! c) return;
    c->state.setProperty ("roomtoneKeyRoot", a.keyRoot, nullptr);
    c->state.setProperty ("roomtoneKeyMinor", a.minor, nullptr);
    c->state.setProperty ("roomtoneNote", a.note, nullptr);
}

Studio::SamplerInfo Studio::samplerInfo (int ti) const
{
    SamplerInfo s;
    auto* b = impl->blenda (impl->track (ti));
    if (! b || ! b->isSampler()) return s;
    s.file = b->samplerFile().toStdString();
    s.tune = b->samplerTune();
    s.analysis = analysis (s.file);
    s.mode = b->samplerMode();
    s.length = b->samplerLength();
    s.slices = b->sliceStarts();
    return s;
}

bool Studio::setTrackPluginInstrument (int ti, const std::string& id)
{
    auto* t = impl->track (ti);
    auto desc = userplugins::find (juce::String (id));
    if (! t || ! desc) return false;
    beginEdit();
    impl->removeInstruments (t);
    impl->engine.getPluginManager().knownPluginList.addType (*desc);
    auto v = te::ExternalPlugin::create (impl->engine, *desc);
    v.setProperty ("roomtoneInstrument", true, nullptr);
    auto p = impl->edit->getPluginCache().createNewPlugin (v);
    if (! p) return false;
    t->pluginList.insertPlugin (p, 0, nullptr);
    return true;
}

bool Studio::isPluginInstrumentTrack (int ti) const { return impl->vstInstrument (impl->track (ti)) != nullptr; }

std::string Studio::trackSound (int ti) const
{
    if (auto* e = impl->vstInstrument (impl->track (ti))) return e->getName().toStdString();
    auto* b = impl->blenda (impl->track (ti));
    if (! b)
        if (auto* f = impl->fullBlenda (impl->track (ti))) return f->soundName().toStdString();
    return b ? b->soundName().toStdString() : std::string();
}

int Studio::addFullBlendaTrack (const std::string& name)
{
    const int i = addAudioTrack (name);
    auto* t = impl->track (i);
    if (! t) return -1;
    juce::ValueTree v (te::IDs::PLUGIN);
    v.setProperty (te::IDs::type, BlendaFullPlugin::xmlTypeName, nullptr);
    auto p = impl->edit->getPluginCache().createNewPlugin (v);
    if (! p) return -1;
    t->pluginList.insertPlugin (p, 0, nullptr);
    return i;
}

bool Studio::isFullBlendaTrack (int ti) const { return impl->fullBlenda (impl->track (ti)) != nullptr; }

void Studio::setTrackIsDrums (int ti, bool d)
{
    if (auto* t = impl->track (ti)) t->state.setProperty ("roomtoneDrums", d, nullptr);
}

bool Studio::trackIsDrums (int ti) const
{
    auto* t = impl->track (ti);
    return t && (bool) t->state.getProperty ("roomtoneDrums", false);
}

bool Studio::openInFullBlenda (int ti)
{
    auto* t = impl->track (ti);
    auto* b = impl->blenda (t);
    if (! t || ! b || b->isSampler()) return false;
    beginEdit();
    juce::ValueTree v (te::IDs::PLUGIN);
    v.setProperty (te::IDs::type, BlendaFullPlugin::xmlTypeName, nullptr);
    auto p = impl->edit->getPluginCache().createNewPlugin (v);
    auto* f = dynamic_cast<BlendaFullPlugin*> (p.get());
    if (! f) return false;
    const int at = t->pluginList.indexOf (b);
    t->pluginList.insertPlugin (p, juce::jmax (0, at), nullptr);
    b->deleteFromParent();
    return true;
}

juce::AudioProcessor* Studio::hostedEdition (int ti, int fx)
{
    if (fx < 0)
    {
        if (auto* e = impl->vstInstrument (impl->track (ti))) return e->getAudioPluginInstance();
        auto* f = impl->fullBlenda (impl->track (ti));
        return f ? f->processor() : nullptr;
    }
    auto* e = impl->effect (ti, fx);
    return e ? e->hostedProcessor() : nullptr;
}

void Studio::deleteTrack (int ti)
{
    if (auto* t = impl->track (ti))
    {
        beginEdit();
        impl->meters.erase (t->itemID.getRawID());
        impl->edit->deleteTrack (t);
    }
}

int Studio::duplicateTrack (int ti)
{
    auto* t = impl->track (ti);
    if (! t) return -1;
    beginEdit();
    auto copy = impl->edit->copyTrack (t, te::TrackInsertPoint (t->getParentTrack(), t));
    if (! copy) return -1;
    copy->setName (t->getName() + " copy");
    return impl->indexOf (copy.get());
}

int Studio::numTracks() const { return impl->edit ? te::getAudioTracks (*impl->edit).size() : 0; }

TrackInfo Studio::trackInfo (int ti) const
{
    TrackInfo info;
    auto* t = impl->track (ti);
    if (! t)
        return info;
    info.name = t->getName().toStdString();
    info.colour = t->getColour().getARGB();
    if (info.colour == 0)
        info.colour = kPalette[ti % (int) std::size (kPalette)];
    info.instrument = impl->isInstrument (t);
    if (auto vp = t->getVolumePlugin())
        info.volumeDb = vp->getVolumeDb(), info.pan = vp->getPan();
    info.mute = t->isMuted (false);
    info.solo = t->isSolo (false);
    for (auto* in : impl->edit->getAllInputDevices())
        if (in->isRecordingEnabled (t->itemID))
            info.armed = true;
    info.bus = isBus (ti);
    info.output = trackOutput (ti);
    return info;
}

void Studio::setTrackName (int ti, const std::string& n)
{
    if (auto* t = impl->track (ti)) { beginEdit(); t->setName (n); }
}

void Studio::setTrackColour (int ti, uint32_t c)
{
    if (auto* t = impl->track (ti)) { beginEdit(); t->setColour (juce::Colour (c)); }
}

// a fader or pan move as an undo step (Tracktion's parameters don't put these through the song's undo)
struct FaderAction : juce::UndoableAction
{
    FaderAction (te::VolumeAndPanPlugin* p, bool isPan, float from, float to) : plugin (p), pan (isPan), a (from), b (to) {}
    void set (float v) { if (auto* p = plugin.get()) { if (pan) p->setPan (v); else p->setVolumeDb (v); } }
    bool perform() override { set (b); return true; }
    bool undo() override { set (a); return true; }
    int getSizeInUnits() override { return 16; }
    juce::UndoableAction* createCoalescedAction (juce::UndoableAction* next) override
    {   // a fader drag is one step
        if (auto* n = dynamic_cast<FaderAction*> (next))
            if (n->plugin == plugin && n->pan == pan) return new FaderAction (plugin.get(), pan, a, n->b);
        return nullptr;
    }
    juce::ReferenceCountedObjectPtr<te::VolumeAndPanPlugin> plugin;
    bool pan;
    float a, b;
};

void Studio::setTrackVolumeDb (int ti, float db)
{
    if (auto* t = impl->track (ti))
        if (auto vp = t->getVolumePlugin())
            impl->undo().perform (new FaderAction (vp, false, vp->getVolumeDb(), juce::jlimit (-100.0f, 12.0f, db)));
}

void Studio::setTrackPan (int ti, float pan)
{
    if (auto* t = impl->track (ti))
        if (auto vp = t->getVolumePlugin())
            impl->undo().perform (new FaderAction (vp, true, vp->getPan(), juce::jlimit (-1.0f, 1.0f, pan)));
}

void Studio::setTrackMute (int ti, bool m)
{
    if (auto* t = impl->track (ti)) { beginEdit(); t->setMute (m); }
}

void Studio::setTrackSolo (int ti, bool s)
{
    if (auto* t = impl->track (ti)) { beginEdit(); t->setSolo (s); }
}

bool Studio::setTrackArmed (int ti, bool armed)
{
    auto* t = impl->track (ti);
    if (! t || (armed && isBus (ti)))   // a bus records nothing itself
        return false;
    impl->edit->getTransport().ensureContextAllocated();
    const auto wanted = impl->isInstrument (t) ? te::InputDevice::physicalMidiDevice : te::InputDevice::waveDevice;
    t->state.setProperty ("roomtoneArmed", armed, nullptr);   // re-armed when the audio device changes
    if (armed && impl->isInstrument (t) && impl->live != ti)
        setLiveTrack (ti);   // you hear what you play on the armed instrument
    struct Then { Impl& i; ~Then() { i.applyMonitoring(); } } then { *impl };
    bool any = false;
    // an audio track records from its chosen input (or the first one); clear any other audio input first
    te::InputDeviceInstance* chosen = nullptr;
    if (wanted == te::InputDevice::waveDevice)
    {
        std::vector<te::InputDeviceInstance*> waves;
        for (auto* in : impl->edit->getAllInputDevices())
            if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice && in->getInputDevice().isEnabled()) waves.push_back (in);
        const int want = (int) t->state.getProperty ("roomtoneInput", 0);
        if (! waves.empty()) chosen = waves[(size_t) juce::jlimit (0, (int) waves.size() - 1, want)];
        if (armed)
            for (auto* in : waves)
                if (in != chosen && in->isRecordingEnabled (t->itemID))
                {
                    in->setRecordingEnabled (t->itemID, false);
                    (void) in->removeTarget (t->itemID, &impl->undo());
                }
    }
    for (auto* in : impl->edit->getAllInputDevices())
    {
        if (armed && chosen && in != chosen) continue;
        const auto type = in->getInputDevice().getDeviceType();
        const bool midi = type == te::InputDevice::physicalMidiDevice || type == te::InputDevice::virtualMidiDevice;
        if (wanted == te::InputDevice::waveDevice ? type != te::InputDevice::waveDevice : ! midi)
            continue;
        if (midi && armed)   // a track with a MIDI channel records from that channel's input; others from the rest
        {
            const int myCh = (int) t->state.getProperty ("roomtoneMidiChannel", 0), devCh = Impl::channelOf (in->getInputDevice());
            if (myCh > 0 ? devCh != myCh : devCh > 0) continue;
        }
        if (armed)
        {
            auto r = in->setTarget (t->itemID, false, &impl->undo());
            if (! r)
                continue;
            in->setRecordingEnabled (t->itemID, true);
            any = true;
            if (wanted == te::InputDevice::waveDevice)
                return true;   // one audio input per track
        }
        else if (in->isRecordingEnabled (t->itemID))
        {
            in->setRecordingEnabled (t->itemID, false);
            if (! midi || impl->live != ti)   // keep the live-play route
                (void) in->removeTarget (t->itemID, &impl->undo());
        }
    }
    return armed ? any : true;
}

std::string Studio::inputLabel (const std::vector<int>& deviceChannels)
{
    std::vector<int> u (deviceChannels);
    std::sort (u.begin(), u.end());
    u.erase (std::unique (u.begin(), u.end()), u.end());
    if (u.empty()) return "Input";
    if (u.size() == 1) return "Input " + std::to_string (u[0] + 1) + " (mono)";
    std::string s = "Inputs ";
    for (size_t i = 0; i < u.size(); ++i) s += (i ? " + " : "") + std::to_string (u[i] + 1);
    return s + (u.size() == 2 ? " (stereo)" : "");
}

std::vector<std::string> Studio::audioInputs() const
{
    std::vector<std::string> out;
    if (! impl->edit) return out;
    impl->edit->getTransport().ensureContextAllocated();   // the inputs belong to the playback context
    for (auto* in : impl->edit->getAllInputDevices())
        if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice && in->getInputDevice().isEnabled())
        {
            std::vector<int> chans;
            if (auto* w = dynamic_cast<te::WaveInputDevice*> (&in->getInputDevice()))
                for (auto& c : w->getChannels()) chans.push_back (c.indexInDevice);
            out.push_back (chans.empty() ? in->getInputDevice().getName().toStdString() : inputLabel (chans));
        }
    return out;
}

te::InputDeviceInstance* Studio::Impl::inputFor (te::Track* t)
{
    if (! t || ! edit) return nullptr;
    std::vector<te::InputDeviceInstance*> waves;
    for (auto* in : edit->getAllInputDevices())
        if (in->getInputDevice().getDeviceType() == te::InputDevice::waveDevice && in->getInputDevice().isEnabled()) waves.push_back (in);
    if (waves.empty()) return nullptr;
    return waves[(size_t) juce::jlimit (0, (int) waves.size() - 1, (int) t->state.getProperty ("roomtoneInput", 0))];
}

void Studio::Impl::applyMonitoring()
{
    if (! edit) return;
    // each audio input: heard through its armed tracks unless every armed track using it has monitoring off
    std::map<te::InputDevice*, bool> want;
    for (int i = 0; i < owner.numTracks(); ++i)
    {
        auto* t = track (i);
        if (! t || isInstrument (t) || ! (bool) t->state.getProperty ("roomtoneArmed", false)) continue;
        if (auto* in = inputFor (t))
        {
            auto& w = want[&in->getInputDevice()];
            w = w || (bool) t->state.getProperty ("roomtoneMonitor", defaultMonitor.load());
        }
    }
    // MIDI keyboards: heard through the armed / live instrument track, unless its monitoring is off
    {
        bool anyInst = false, hear = false;
        for (int i = 0; i < owner.numTracks(); ++i)
        {
            auto* t = track (i);
            if (! t || ! isInstrument (t)) continue;
            if (! (bool) t->state.getProperty ("roomtoneArmed", false) && i != live) continue;
            anyInst = true;
            hear = hear || (bool) t->state.getProperty ("roomtoneMonitor", defaultMonitor.load());
        }
        const auto mm = ! anyInst || hear ? te::InputDevice::MonitorMode::on : te::InputDevice::MonitorMode::off;
        for (auto& d : engine.getDeviceManager().getMidiInDevices())
            if (channelOf (*d) == 0 && d->getMonitorMode() != mm) d->setMonitorMode (mm);   // the channel inputs are always heard
    }
    for (auto* in : edit->getAllInputDevices())
    {
        auto& d = in->getInputDevice();
        if (d.getDeviceType() != te::InputDevice::waveDevice) continue;
        const auto it = want.find (&d);
        const auto mode = it == want.end() || it->second ? te::InputDevice::MonitorMode::automatic : te::InputDevice::MonitorMode::off;
        if (d.getMonitorMode() != mode) d.setMonitorMode (mode);
    }
}

void Studio::setDefaultMonitoring (bool on) { defaultMonitor = on; }
bool Studio::defaultMonitoring() { return defaultMonitor.load(); }

bool Studio::trackMonitoring (int ti) const
{
    auto* t = impl->track (ti);
    return t ? (bool) t->state.getProperty ("roomtoneMonitor", defaultMonitor.load()) : defaultMonitor.load();
}

std::vector<Studio::LiveNote> Studio::liveRecordedNotes (int ti) const
{
    if (! impl->liveMidi || ! isRecording()) return {};
    auto it = impl->liveMidi->notes.find (ti);
    return it == impl->liveMidi->notes.end() ? std::vector<LiveNote> {} : it->second;
}
double Studio::recordStartedAt() const { return impl->recordStart; }

void Studio::setTrackMonitoring (int ti, bool on)
{
    auto* t = impl->track (ti);
    if (! t) return;
    t->state.setProperty ("roomtoneMonitor", on, nullptr);
    impl->applyMonitoring();
}

Level Studio::trackInputLevel (int ti)
{
    auto* t = impl->track (ti);
    if (! t || impl->isInstrument (t)) return {};
    auto* in = impl->inputFor (t);
    if (! in) return {};
    auto& m = impl->inputMeters[&in->getInputDevice()];
    if (! m) m = std::make_unique<Meter> (in->getInputDevice().levelMeasurer);
    auto l = m->read();
    // several tracks may share one input: keep the reading for the others in this tick
    auto& last = impl->inputReadings[&in->getInputDevice()];
    const auto now = juce::Time::getMillisecondCounter();
    if (now - last.first < 15) return last.second;
    last = { now, l };
    return l;
}

int Studio::trackInput (int ti) const
{
    auto* t = impl->track (ti);
    return t ? (int) t->state.getProperty ("roomtoneInput", 0) : 0;
}

void Studio::setTrackInput (int ti, int input)
{
    auto* t = impl->track (ti);
    if (! t) return;
    const bool wasArmed = trackInfo (ti).armed;
    t->state.setProperty ("roomtoneInput", juce::jmax (0, input), nullptr);
    if (wasArmed) setTrackArmed (ti, true);
}

float Studio::inputLevel() const
{
    if (! impl->inputMeter) impl->inputMeter = impl->engine.getDeviceManager().deviceManager.getInputLevelGetter();
    return impl->inputMeter ? (float) impl->inputMeter->getCurrentLevel() : 0.0f;
}

void Studio::playTestSound() { impl->engine.getDeviceManager().deviceManager.playTestSound(); }

std::string Studio::audioDeviceSummary() const
{
    auto& dm = impl->engine.getDeviceManager().deviceManager;
    auto* d = dm.getCurrentAudioDevice();
    if (! d) return "No audio device is open. Pick one below.";
    auto setup = dm.getAudioDeviceSetup();
    juce::String s = dm.getCurrentAudioDeviceType() + ": out " + (setup.outputDeviceName.isEmpty() ? "(none)" : setup.outputDeviceName)
                   + ", in " + (setup.inputDeviceName.isEmpty() ? "(none)" : setup.inputDeviceName)
                   + ", " + juce::String ((int) d->getCurrentSampleRate()) + " Hz, " + juce::String (d->getCurrentBufferSizeSamples()) + " samples ("
                   + juce::String (1000.0 * d->getCurrentBufferSizeSamples() / juce::jmax (1.0, d->getCurrentSampleRate()), 1) + " ms)"
                   + ", " + juce::String (d->getActiveInputChannels().countNumberOfSetBits()) + " input channels on";
    return s.toStdString();
}

bool Studio::setLiveTrack (int ti)
{
    auto* t = impl->track (ti);
    if (ti >= 0 && ! impl->isInstrument (t))
        return false;
    impl->edit->getTransport().ensureContextAllocated();
    for (auto* in : impl->edit->getAllInputDevices())
    {
        const auto type = in->getInputDevice().getDeviceType();
        if (type != te::InputDevice::physicalMidiDevice && type != te::InputDevice::virtualMidiDevice)
            continue;
        if (Impl::channelOf (in->getInputDevice()) > 0) continue;   // the per-channel inputs keep their own tracks
        for (auto id : in->getTargets())   // one instrument at a time, unless a track is armed to record
            if (! in->isRecordingEnabled (id))
                (void) in->removeTarget (id, nullptr);
        if (t)
            (void) in->setTarget (t->itemID, false, nullptr);
    }
    impl->live = t ? ti : -1;
    impl->routedInputs = impl->midiInputCount();
    impl->applyMonitoring();   // MIDI keyboards heard through it (unless its monitoring is off)
    return true;
}

int Studio::liveTrack() const { return impl->live; }

void Studio::playNote (int pitch, int velocity)
{
    if (impl->live >= 0 && impl->midiInputCount() != impl->routedInputs)
        setLiveTrack (impl->live);
    if (auto* kb = impl->keyboard())
    {
        auto m = velocity > 0 ? juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, pitch), (juce::uint8) juce::jlimit (1, 127, velocity))
                              : juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, pitch));
        m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
        kb->handleIncomingMidiMessage (m, kb->getMPESourceID());
    }
}

std::vector<std::string> Studio::midiInputs() const
{
    std::vector<std::string> out;
    for (auto& d : impl->engine.getDeviceManager().getMidiInDevices())
        out.push_back (d->getName().toStdString());
    return out;
}

Level Studio::trackLevel (int ti)
{
    auto* t = impl->track (ti);
    if (! t)
        return {};
    auto* lm = t->getLevelMeterPlugin();
    if (! lm)
        return {};
    auto& m = impl->meters[t->itemID.getRawID()];
    if (! m || &m->measurer != &lm->measurer)
        m = std::make_unique<Meter> (lm->measurer);
    return m->read();
}

Level Studio::masterLevel()
{
    auto* ctx = impl->edit->getCurrentPlaybackContext();
    if (! ctx)
        return {};
    if (impl->masterMeasurer != &ctx->masterLevels)
    {
        impl->masterMeter = std::make_unique<Meter> (ctx->masterLevels);
        impl->masterMeasurer = &ctx->masterLevels;
    }
    return impl->masterMeter->read();
}

void Studio::setMasterVolumeDb (float db)
{
    if (auto vp = impl->edit->getMasterVolumePlugin())
        impl->undo().perform (new FaderAction (vp.get(), false, vp->getVolumeDb(), juce::jlimit (-100.0f, 12.0f, db)));
}

float Studio::masterVolumeDb() const
{
    auto vp = impl->edit->getMasterVolumePlugin();
    return vp ? vp->getVolumeDb() : 0.0f;
}

// ---------------------------------------------------------------- EQ

fx::EqBand Studio::trackEqBand (int ti, int b) const
{
    auto* e = impl->eqAt (ti, false);
    return e ? e->band (b) : fx::EqBand {};
}

void Studio::setTrackEqBand (int ti, int b, const fx::EqBand& band)
{
    if (auto* e = impl->eqAt (ti, true))
        e->setBand (b, band, &impl->undo());
}

double Studio::trackEqResponseDb (int ti, double f) const
{
    auto* e = impl->eqAt (ti, false);
    return e ? e->responseDb (f) : 0.0;
}

double Studio::trackEqBandResponseDb (int ti, int b, double f) const
{
    auto* e = impl->eqAt (ti, false);
    return e ? e->bandResponseDb (b, f) : 0.0;
}

double Studio::trackEqRecentAudio (int ti, float* out, int n) const
{
    if (auto* e = impl->eqAt (ti, false))
        return e->recentAudio (out, n);
    std::fill (out, out + n, 0.0f);
    return 48000;
}

// ---------------------------------------------------------------- effects

std::vector<EffectInfo> Studio::trackEffects (int ti) const
{
    std::vector<EffectInfo> out;
    for (auto* f : impl->effectsOf (ti))
        out.push_back ({ f->kind().id, f->getName().toStdString(), ! f->isEnabled() });
    return out;
}

std::vector<Studio::UserPlugin> Studio::userPlugins()
{
    std::vector<UserPlugin> out;
    for (const auto& d : userplugins::all())
        if (! d.name.equalsIgnoreCase ("Roomtone"))
            out.push_back ({ userplugins::idOf (d).toStdString(), d.name.toStdString(), d.manufacturerName.toStdString(),
                             d.pluginFormatName.toStdString(), d.isInstrument });
    return out;
}
void Studio::scanUserPlugins (std::function<void()> done) { userplugins::scan (std::move (done)); }
bool Studio::scanningUserPlugins() { return userplugins::scanning(); }
std::string Studio::userPluginScanStatus() { return userplugins::status().toStdString(); }
void Studio::addUserPluginFolder (const std::string& path) { userplugins::addFolder (juce::File (path)); }

int Studio::addTrackEffect (int ti, const std::string& kindIn)
{
    auto* list = impl->plugins (ti);
    std::string kind = kindIn;
    std::optional<juce::PluginDescription> desc;
    if (kind.rfind ("plugin:", 0) == 0)
    {
        desc = userplugins::find (juce::String (kind.substr (7)));
        if (! desc) return -1;
        kind = "plugin";
    }
    else if (kind == "plugin") return -1;
    if (! list || ! fxKind (kind)) return -1;
    beginEdit();
    juce::ValueTree v (te::IDs::PLUGIN);
    v.setProperty (te::IDs::type, FxPlugin::xmlTypeName, nullptr);
    v.setProperty ("fxKind", juce::String (kind), nullptr);
    const auto midiClip = impl->midiClipOf (ti);
    if (midiClip) v.setProperty ("roomtoneClip", juce::String ((juce::int64) midiClip), nullptr);
    if (desc)
    {
        v.setProperty ("pluginDesc", desc->createXml()->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()), nullptr);
        v.setProperty ("pluginName", desc->name, nullptr);
    }
    auto p = impl->edit->getPluginCache().createNewPlugin (v);
    if (! p) return -1;
    auto* t = midiClip ? dynamic_cast<te::AudioTrack*> (impl->clip (midiClip)->getTrack()) : impl->track (ti);
    list->insertPlugin (p, t ? impl->volumeIndex (t) : list->size(), nullptr);   // last in the chain, before volume/pan (undo: the song's)
    if (auto* f = dynamic_cast<FxPlugin*> (p.get())) if (midiClip) f->syncClipRange();
    // the master fader comes after mastering: from its new-song -3 dB to 0 dB, so the ceiling is the export's peak
    if (ti == masterTrack && kind == "master" && std::abs (masterVolumeDb() + 3.0f) < 0.05f)
        setMasterVolumeDb (0.0f);
    return (int) impl->effectsOf (ti).size() - 1;
}

int Studio::clipEffectsKey (uint64_t region)
{
    auto* c = impl->clip (region);
    if (! dynamic_cast<te::AudioClipBase*> (c) && ! dynamic_cast<te::MidiClip*> (c)) return 0;
    for (auto& [k, id] : impl->clipKeys) if (id == region) return k;
    const int k = firstClipKey - (int) impl->clipKeys.size();
    impl->clipKeys[k] = region;
    return k;
}

int Studio::numClipEffects (uint64_t region) const
{
    auto* c = impl->clip (region);
    if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) return (int) impl->effects (a->getPluginList()).size();
    if (auto* t = c ? dynamic_cast<te::AudioTrack*> (c->getTrack()) : nullptr) return (int) impl->effects (&t->pluginList, region).size();
    return 0;
}

bool Studio::removeTrackEffect (int ti, int index)
{
    auto* f = impl->effect (ti, index);
    if (! f) return false;
    beginEdit();
    f->deleteFromParent();
    return true;
}

bool Studio::moveTrackEffect (int ti, int from, int to)
{
    auto* t = impl->plugins (ti);
    auto v = impl->effectsOf (ti);
    if (! t || ! juce::isPositiveAndBelow (from, (int) v.size()) || ! juce::isPositiveAndBelow (to, (int) v.size()) || from == to)
        return false;
    beginEdit();
    auto& list = t->state;
    const int a = list.indexOf (v[(size_t) from]->state), b = list.indexOf (v[(size_t) to]->state);
    if (a < 0 || b < 0) return false;
    list.moveChild (a, b, &impl->undo());
    return true;
}

bool Studio::setTrackEffectBypassed (int ti, int index, bool b)
{
    auto* f = impl->effect (ti, index);
    if (! f) return false;
    beginEdit();
    f->setEnabled (! b);
    return true;
}

double Studio::effectParam (int ti, int index, const std::string& id) const
{
    auto* f = impl->effect (ti, index);
    return f ? f->param (id) : 0.0;
}

void Studio::setEffectParam (int ti, int index, const std::string& id, double v)
{
    if (auto* f = impl->effect (ti, index))
        f->setParam (id, v, &impl->undo());
}

bool Studio::setEffectSidechain (int ti, int index, int src)
{
    auto* f = impl->effect (ti, index);
    if (! f || ! f->canSidechain() || src == ti) return false;
    beginEdit();
    if (auto* t = impl->track (src))
    {
        f->setSidechainSourceID (t->itemID);
        if (f->getNumWires() == 0) f->guessSidechainRouting();
    }
    else
        f->setSidechainSourceID ({});
    impl->edit->restartPlayback();
    return true;
}

int Studio::effectSidechain (int ti, int index) const
{
    auto* f = impl->effect (ti, index);
    if (! f || ! f->getSidechainSourceID().isValid()) return -1;
    auto tracks = te::getAudioTracks (*impl->edit);
    for (int i = 0; i < tracks.size(); ++i)
        if (tracks[i]->itemID == f->getSidechainSourceID()) return i;
    return -1;
}

double Studio::effectMeterDb (int ti, int index, int band) const
{
    auto* f = impl->effect (ti, index);
    return f ? f->meterDb (band) : 0.0;
}

// ---------------------------------------------------------------- regions

bool Studio::addAudioRegion (int ti, const std::string& path, double start)
{
    auto* t = impl->track (ti);
    juce::File f (path);
    if (! t || ! f.existsAsFile())
        return false;
    te::AudioFile af (impl->engine, f);
    if (! af.isValid())
        return false;
    beginEdit();
    auto clip = t->insertWaveClip (f.getFileNameWithoutExtension(), f,
                                   { { impl->tp (start), impl->tp (start + af.getLength()) }, {} }, false);
    return clip != nullptr;
}

void Studio::setTrackSwing (int ti, int percent, int gridDiv)
{
    auto* t = impl->track (ti);
    if (! t) return;
    beginEdit();
    t->state.setProperty ("roomtoneSwing", juce::jlimit (50, 75, percent), &impl->edit->getUndoManager());
    t->state.setProperty ("roomtoneSwingGrid", gridDiv == 8 ? 8 : 16, &impl->edit->getUndoManager());
    syncSwing();
}

int Studio::trackSwing (int ti) const
{
    auto* t = impl->track (ti);
    return t ? juce::jlimit (50, 75, (int) t->state.getProperty ("roomtoneSwing", 50)) : 50;
}

int Studio::trackSwingGrid (int ti) const
{
    auto* t = impl->track (ti);
    return t && (int) t->state.getProperty ("roomtoneSwingGrid", 16) == 8 ? 8 : 16;
}

void Studio::syncSwing()
{
    for (int ti = 0; ti < numTracks(); ++ti)
        if (auto* t = impl->track (ti))
        {
            const int sw = trackSwing (ti);
            const juce::String name = sw > 50 ? "Roomtone Swing " + juce::String (trackSwingGrid (ti)) : juce::String();
            const float strength = (sw - 50) / 25.0f;
            for (auto* c : t->getClips())
                if (auto* m = dynamic_cast<te::MidiClip*> (c))
                {
                    if (m->getGrooveTemplate() != name) m->setGrooveTemplate (name);
                    if (name.isNotEmpty() && std::abs (m->getGrooveStrength() - strength) > 0.001f) m->setGrooveStrength (strength);
                }
        }
}

bool Studio::addMidiRegion (int ti, double startBeat, double lenBeats, const std::vector<Note>& notes)
{
    auto* t = impl->track (ti);
    if (! t)
        return false;
    beginEdit();
    auto& ts = impl->edit->tempoSequence;
    auto range = te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (startBeat)),
                                ts.toTime (te::BeatPosition::fromBeats (startBeat + lenBeats)));
    auto clip = t->insertMIDIClip (range, nullptr);
    if (! clip)
        return false;
    auto& seq = clip->getSequence();
    for (auto& n : notes)
        seq.addNote (n.pitch, te::BeatPosition::fromBeats (n.startBeat), te::BeatDuration::fromBeats (n.lengthBeats),
                     n.velocity, 0, &impl->undo());
    return true;
}

std::vector<Region> Studio::regions (int ti) const
{
    std::vector<Region> out;
    auto* t = impl->track (ti);
    if (! t)
        return out;
    for (auto* c : t->getClips())
    {
        Region r;
        r.id = c->itemID.getRawID();
        r.track = ti;
        r.name = c->getName().toStdString();
        auto pos = c->getPosition();
        r.start = pos.getStart().inSeconds();
        r.length = pos.getLength().inSeconds();
        r.offset = pos.getOffset().inSeconds();
        r.midi = dynamic_cast<te::MidiClip*> (c) != nullptr;
        if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
        {
            r.file = w->getOriginalFile().getFullPathName().toStdString();
            r.gainDb = w->getGainDB();
            r.fadeIn = w->getFadeIn().inSeconds();
            r.fadeOut = w->getFadeOut().inSeconds();
            r.reversed = w->getIsReversed();
            r.transpose = w->getPitchChange();
            r.keyRoot = (int) w->state.getProperty ("roomtoneKeyRoot", -1);
            r.minor = (bool) w->state.getProperty ("roomtoneKeyMinor", false);
            r.note = (int) w->state.getProperty ("roomtoneNote", -1);
            r.bpm = (double) w->state.getProperty ("roomtoneBpm", 0.0);
            if (w->getAutoTempo() && w->getLoopInfo().getNumBeats() > 0)
            {
                auto info = w->getAudioFile().getInfo();
                const double loopBpm = w->getLoopInfo().getBpm (info);
                if (loopBpm > 0)
                {
                    r.rate = tempo() / loopBpm;
                    r.loopLength = w->getLoopInfo().getNumBeats() * 60.0 / loopBpm;
                }
            }
        }
        else if (auto* m = dynamic_cast<te::MidiClip*> (c))
            r.gainDb = m->getVolumeDb();
        out.push_back (r);
    }
    return out;
}

namespace {
    // MIDI note beats are stored from the clip's content start (its start minus the offset); the API uses the
    // region's start, so a trimmed region still lines up
    double offsetBeats (te::Clip& c)
    {
        auto& ts = c.edit.tempoSequence;
        auto pos = c.getPosition();
        return ts.toBeats (pos.getStart()).inBeats() - ts.toBeats (pos.getStart() - pos.getOffset()).inBeats();
    }

    std::vector<te::MidiNote*> sortedNotes (te::MidiClip& m)
    {
        std::vector<te::MidiNote*> v (m.getSequence().getNotes().begin(), m.getSequence().getNotes().end());
        std::stable_sort (v.begin(), v.end(), [] (auto* a, auto* b) {
            return a->getStartBeat() < b->getStartBeat()
                   || (a->getStartBeat() == b->getStartBeat() && a->getNoteNumber() < b->getNoteNumber()); });
        return v;
    }
}

std::vector<Note> Studio::regionNotes (uint64_t id) const
{
    std::vector<Note> out;
    if (auto* m = dynamic_cast<te::MidiClip*> (impl->clip (id)))
    {
        const double off = offsetBeats (*m);
        for (auto* n : sortedNotes (*m))
            out.push_back ({ n->getNoteNumber(), n->getStartBeat().inBeats() - off, n->getLengthBeats().inBeats(),
                             n->getVelocity() });
    }
    return out;
}

int Studio::addNote (uint64_t id, const Note& n)
{
    auto* m = dynamic_cast<te::MidiClip*> (impl->clip (id));
    if (! m || n.lengthBeats <= 0)
        return -1;
    beginEdit();
    auto* added = m->getSequence().addNote (juce::jlimit (0, 127, n.pitch),
                                            te::BeatPosition::fromBeats (juce::jmax (0.0, n.startBeat) + offsetBeats (*m)),
                                            te::BeatDuration::fromBeats (n.lengthBeats), juce::jlimit (1, 127, n.velocity), 0,
                                            &impl->undo());
    auto v = sortedNotes (*m);
    return (int) (std::find (v.begin(), v.end(), added) - v.begin());
}

bool Studio::setNote (uint64_t id, int index, const Note& n)
{
    auto* m = dynamic_cast<te::MidiClip*> (impl->clip (id));
    if (! m) return false;
    auto v = sortedNotes (*m);
    if (! juce::isPositiveAndBelow (index, (int) v.size()) || n.lengthBeats <= 0) return false;
    auto* note = v[(size_t) index];
    auto* um = &impl->undo();
    note->setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, n.startBeat) + offsetBeats (*m)),
                             te::BeatDuration::fromBeats (n.lengthBeats), um);
    note->setNoteNumber (juce::jlimit (0, 127, n.pitch), um);
    note->setVelocity (juce::jlimit (1, 127, n.velocity), um);
    return true;
}

bool Studio::removeNote (uint64_t id, int index)
{
    auto* m = dynamic_cast<te::MidiClip*> (impl->clip (id));
    if (! m) return false;
    auto v = sortedNotes (*m);
    if (! juce::isPositiveAndBelow (index, (int) v.size())) return false;
    beginEdit();
    m->getSequence().removeNote (*v[(size_t) index], &impl->undo());
    return true;
}

namespace {
LivePlayPlugin* livePlayOf (te::AudioTrack* t)
{
    if (t) for (auto* p : t->pluginList) if (auto* l = dynamic_cast<LivePlayPlugin*> (p)) return l;
    return nullptr;
}
}

static LivePlayPlugin* ensureLivePlay (te::Edit& edit, te::AudioTrack* t)
{
    if (auto* l = livePlayOf (t)) return l;
    auto p = edit.getPluginCache().createNewPlugin (LivePlayPlugin::xmlTypeName, {});
    if (! p) return nullptr;
    t->pluginList.insertPlugin (p, 0, nullptr);   // first: it changes the notes before the instrument hears them
    return dynamic_cast<LivePlayPlugin*> (p.get());
}

bool Studio::setNoteRepeat (int ti, int r)
{
    auto* t = impl->track (ti);
    if (! t || ! impl->isInstrument (t)) return false;
    beginEdit();
    auto* l = ensureLivePlay (*impl->edit, t);
    if (! l) return false;
    l->setRepeat (r, &impl->undo());
    return true;
}

bool Studio::setChordType (int ti, int c)
{
    auto* t = impl->track (ti);
    if (! t || ! impl->isInstrument (t)) return false;
    beginEdit();
    auto* l = ensureLivePlay (*impl->edit, t);
    if (! l) return false;
    l->setChord (c, &impl->undo());
    return true;
}

int Studio::noteRepeat (int ti) const { auto* l = livePlayOf (impl->track (ti)); return l ? l->repeat() : 0; }
int Studio::chordType (int ti) const { auto* l = livePlayOf (impl->track (ti)); return l ? l->chord() : 0; }

bool Studio::bakeLivePlay (uint64_t id)
{
    auto* m = dynamic_cast<te::MidiClip*> (impl->clip (id));
    if (! m) return false;
    auto* l = livePlayOf (dynamic_cast<te::AudioTrack*> (m->getTrack()));
    if (! l || (l->repeat() == 0 && l->chord() == 0)) return false;
    beginEdit();
    const auto notes = regionNotes (id);
    const double step = l->repeat() > 0 ? divisions()[(size_t) l->repeat() - 1].beats : 0.0;
    std::vector<Note> out;
    for (auto& n : notes)
    {
        const auto chord = l->chordFor (n.pitch);
        if (step <= 0)
            for (int c : chord) out.push_back ({ c, n.startBeat, n.lengthBeats, n.velocity });
        else
        {
            // the first at once, then on the grid while the key is held
            std::vector<double> at { n.startBeat };
            for (double b = (std::floor (n.startBeat / step + 1e-6) + 1) * step; b < n.startBeat + n.lengthBeats - 1e-6; b += step) at.push_back (b);
            for (double a : at)
                for (int c : chord) out.push_back ({ c, a, step * l->gate(), n.velocity });
        }
    }
    auto& seq = m->getSequence();
    seq.clear (&impl->undo());
    const double off = offsetBeats (*m);
    for (auto& n : out)
        seq.addNote (juce::jlimit (0, 127, n.pitch), te::BeatPosition::fromBeats (juce::jmax (0.0, n.startBeat) + off),
                     te::BeatDuration::fromBeats (n.lengthBeats), juce::jlimit (1, 127, n.velocity), 0, &impl->undo());
    l->setRepeat (0, &impl->undo());
    l->setChord (0, &impl->undo());
    return true;
}

bool Studio::quantizeNotes (uint64_t id, double grid)
{
    auto* m = dynamic_cast<te::MidiClip*> (impl->clip (id));
    if (! m || grid <= 0) return false;
    beginEdit();
    const double off = offsetBeats (*m);
    for (auto* n : sortedNotes (*m))
    {
        const double rel = n->getStartBeat().inBeats() - off;
        const double q = std::round (rel / grid) * grid;
        n->setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, q) + off), n->getLengthBeats(), &impl->undo());
    }
    return true;
}

bool Studio::moveRegion (uint64_t id, double newStart, int newTrack)
{
    auto* c = impl->clip (id);
    if (! c)
        return false;
    beginEdit();
    if (auto* dest = impl->track (newTrack); dest && dest != c->getTrack())
        if (! c->moveTo (*dest))
            return false;
    c->setStart (impl->tp (newStart), false, true);
    return true;
}

bool Studio::trimRegion (uint64_t id, double newStart, double newLength)
{
    auto* c = impl->clip (id);
    if (! c || newLength <= 0.01)
        return false;
    beginEdit();
    auto pos = c->getPosition();
    auto shift = impl->tp (newStart) - pos.getStart();
    auto offset = pos.getOffset() + shift;
    if (offset < te::TimeDuration())   // can't start before the source does
        return false;
    c->setPosition ({ { impl->tp (newStart), te::TimeDuration::fromSeconds (newLength) }, offset });
    return true;
}

bool Studio::splitRegion (uint64_t id, double at)
{
    auto* c = impl->clip (id);
    if (! c)
        return false;
    auto pos = c->getPosition();
    if (at <= pos.getStart().inSeconds() + 0.01 || at >= pos.getEnd().inSeconds() - 0.01)
        return false;
    auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack());
    if (! ct)
        return false;
    beginEdit();
    return ct->splitClip (*c, impl->tp (at)) != nullptr;
}

bool Studio::duplicateRegion (uint64_t id)
{
    auto* c = impl->clip (id);
    if (! c)
        return false;
    auto* ct = dynamic_cast<te::ClipTrack*> (c->getTrack());
    if (! ct)
        return false;
    beginEdit();
    auto state = c->state.createCopy();
    te::EditItemID::remapIDs (state, nullptr, *impl->edit);
    auto copy = ct->insertClipWithState (state);
    if (! copy)
        return false;
    copy->setStart (c->getPosition().getEnd(), false, true);
    return true;
}

uint64_t Studio::copyRegion (uint64_t id, double start, int ti)
{
    auto* c = impl->clip (id);
    auto* dest = impl->track (ti);
    if (! c || ! dest) return 0;
    beginEdit();
    auto state = c->state.createCopy();
    te::EditItemID::remapIDs (state, nullptr, *impl->edit);
    auto copy = dest->insertClipWithState (state);
    if (! copy) return 0;
    copy->setStart (impl->tp (juce::jmax (0.0, start)), false, true);
    return copy->itemID.getRawID();
}

bool Studio::deleteRegion (uint64_t id)
{
    auto* c = impl->clip (id);
    if (! c)
        return false;
    beginEdit();
    c->removeFromParent();
    return true;
}

bool Studio::setRegionGain (uint64_t id, float db)
{
    auto* c = impl->clip (id);
    beginEdit();
    if (auto* w = dynamic_cast<te::WaveAudioClip*> (c)) { w->setGainDB (juce::jlimit (-60.0f, 24.0f, db)); return true; }
    if (auto* m = dynamic_cast<te::MidiClip*> (c)) { m->setVolumeDb (juce::jlimit (-60.0f, 0.0f, db)); return true; }
    return false;
}

bool Studio::setRegionFades (uint64_t id, double in, double out)
{
    auto* w = dynamic_cast<te::WaveAudioClip*> (impl->clip (id));
    if (! w) return false;
    const double len = w->getPosition().getLength().inSeconds();
    in = juce::jlimit (0.0, len, in);
    out = juce::jlimit (0.0, len - in, out);
    beginEdit();
    w->setFadeIn (te::TimeDuration::fromSeconds (in));
    w->setFadeOut (te::TimeDuration::fromSeconds (out));
    return true;
}

bool Studio::setRegionReversed (uint64_t id, bool r)
{
    auto* w = dynamic_cast<te::WaveAudioClip*> (impl->clip (id));
    if (! w) return false;
    beginEdit();
    w->setIsReversed (r);
    return true;
}

bool Studio::setRegionTranspose (uint64_t id, float semis)
{
    auto* c = impl->clip (id);
    semis = juce::jlimit (-24.0f, 24.0f, std::round (semis * 100) / 100);
    if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
    {
        beginEdit();
        if (semis != 0 && w->getTimeStretchMode() == te::TimeStretcher::disabled)
            w->setTimeStretchMode (te::TimeStretcher::signalsmithDefault);
        w->setPitchChange (semis);
        return true;
    }
    if (auto* m = dynamic_cast<te::MidiClip*> (c))   // MIDI: move every note by the (whole) change
    {
        const int by = (int) std::round (semis);
        if (by == 0) return true;
        beginEdit();
        for (auto* n : m->getSequence().getNotes())
            n->setNoteNumber (juce::jlimit (0, 127, n->getNoteNumber() + by), &impl->undo());
        return true;
    }
    return false;
}

double Studio::lengthSeconds() const { return impl->edit->getLength().inSeconds(); }

const std::vector<float>& Studio::peaks (const std::string& path, int pps)
{
    auto key = path + "@" + std::to_string (pps);
    auto it = impl->peakCache.find (key);
    if (it != impl->peakCache.end())
        return it->second;
    auto& out = impl->peakCache[key];
    std::unique_ptr<juce::AudioFormatReader> r (impl->formats.createReaderFor (juce::File (path)));
    if (! r || r->sampleRate <= 0)
        return out;
    const int hop = juce::jmax (1, (int) (r->sampleRate / pps));
    const auto total = r->lengthInSamples;
    out.reserve ((size_t) (total / hop + 1));
    juce::AudioBuffer<float> buf ((int) r->numChannels, hop * 256);
    for (juce::int64 pos = 0; pos < total; pos += buf.getNumSamples())
    {
        const int n = (int) juce::jmin ((juce::int64) buf.getNumSamples(), total - pos);
        r->read (&buf, 0, n, pos, true, true);
        for (int i = 0; i < n; i += hop)
        {
            float m = 0;
            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                m = juce::jmax (m, buf.getMagnitude (ch, i, juce::jmin (hop, n - i)));
            out.push_back (juce::jmin (1.0f, m));
        }
    }
    return out;
}

// ---------------------------------------------------------------- transport

void Studio::play()
{
    syncSwing();
    auto& tr = impl->edit->getTransport();
    tr.ensureContextAllocated();
    tr.play (false);
}

void Studio::stop() { impl->edit->getTransport().stop (false, false); }

bool Studio::overdub() const { return ! impl->edit || (bool) impl->edit->state.getProperty ("roomtoneOverdub", true); }

void Studio::setOverdub (bool on)
{
    if (! impl->edit) return;
    impl->edit->state.setProperty ("roomtoneOverdub", on, nullptr);
    impl->applyRecordMode();
}

void Studio::Impl::applyRecordMode()
{
    if (! edit) return;
    const bool on = (bool) edit->state.getProperty ("roomtoneOverdub", true);
    auto& dm = engine.getDeviceManager();
    for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
        if (auto* w = dm.getWaveInDevice (i))
        {
            const auto mode = te::WaveInputDevice::getMergeModes()[on ? 0 : 1];
            if (w->getMergeMode() != mode) w->setMergeMode (mode);
        }
    for (auto& m : dm.getMidiInDevices())
        if (m)
        {
            m->mergeRecordings = on;
            m->replaceExistingClips = ! on;
        }
}

bool Studio::punch() const { return impl->edit && impl->edit->recordingPunchInOut; }
bool Studio::punchOpenEnded() const { return ! impl->edit || (bool) impl->edit->state.getProperty ("roomtonePunchOpen", true); }
void Studio::setPunchOpenEnded (bool on) { if (impl->edit) impl->edit->state.setProperty ("roomtonePunchOpen", on, nullptr); }

void Studio::finishPunchTake (double stoppedAt)
{
    if (! impl->edit || ! impl->punchTake) return;
    auto& tr = impl->edit->getTransport();
    const double a = loopStart();
    if (impl->openPunch)   // the range now ends where you stopped (at least a beat long)
        tr.setLoopRange ({ impl->tp (a), impl->tp (juce::jmax (a + beatsToSeconds (1), stoppedAt)) });
    impl->punchTake = impl->openPunch = false;
    if (! isPlaying()) setPosition (juce::jmax (0.0, a - preRoll() * impl->barSeconds()));   // ready for the next take
}

void Studio::setPunch (bool on)
{
    if (! impl->edit) return;
    auto& tr = impl->edit->getTransport();
    if (on)
    {
        tr.looping = false;   // punch and loop recording can't both be on
        if (! (loopEnd() > loopStart() + 0.05))   // no range yet: 2 bars from the playhead's bar
        {
            const double bar = beatsToSeconds (timeSigNumerator() * 4.0 / timeSigDenominator());
            const double a = std::floor (position() / bar) * bar;
            tr.setLoopRange ({ impl->tp (a), impl->tp (a + 2 * bar) });
        }
    }
    impl->edit->recordingPunchInOut = on;
}
double Studio::preRoll() const { return impl->edit ? (double) impl->edit->state.getProperty ("roomtonePreRoll", 1.0) : 1.0; }
void Studio::setPreRoll (double b) { if (impl->edit) impl->edit->state.setProperty ("roomtonePreRoll", juce::jlimit (0.0, 4.0, b), nullptr); }
double Studio::postRoll() const { return impl->edit ? (double) impl->edit->state.getProperty ("roomtonePostRoll", 1.0) : 1.0; }
void Studio::setPostRoll (double b) { if (impl->edit) impl->edit->state.setProperty ("roomtonePostRoll", juce::jlimit (0.0, 4.0, b), nullptr); }
bool Studio::autoCrossfade() const { return ! impl->edit || (bool) impl->edit->state.getProperty ("roomtoneAutoXfade", true); }
void Studio::setAutoCrossfade (bool on) { if (impl->edit) impl->edit->state.setProperty ("roomtoneAutoXfade", on, nullptr); }
bool Studio::lowLatencyMonitoring() const { return ! impl->edit || (bool) impl->edit->state.getProperty ("roomtoneLowLatency", true); }
void Studio::setLowLatencyMonitoring (bool on)
{
    if (! impl->edit) return;
    impl->edit->state.setProperty ("roomtoneLowLatency", on, nullptr);
    impl->applyLowLatency (impl->edit->getTransport().isRecording());
}

void Studio::Impl::applyLowLatency (bool active)
{
    if (! edit) return;
    // switches plug-ins that delay the sound off on armed tracks while recording (and back on after). It never touches
    // the audio device (Tracktion's own low-latency mode changes the buffer size, which reopens the device and loses
    // the recording). Done before recording starts and after it stops, so the take isn't interrupted.
    const bool want = active && (bool) edit->state.getProperty ("roomtoneLowLatency", true);
    for (int i = 0; i < owner.numTracks(); ++i)
        if (auto* t = track (i))
            for (auto* p : t->pluginList.getPlugins())
            {
                const bool bypassedByUs = (bool) p->state.getProperty ("roomtoneLLOff", false);
                if (want && (bool) t->state.getProperty ("roomtoneArmed", false) && p->isEnabled() && p->getLatencySeconds() > 0.0005)
                {
                    p->state.setProperty ("roomtoneLLOff", true, nullptr);
                    p->setEnabled (false);
                }
                else if (! want && bypassedByUs)
                {
                    p->state.removeProperty ("roomtoneLLOff", nullptr);
                    p->setEnabled (true);
                }
            }
}

double Studio::Impl::barSeconds() const
{
    auto& ts = edit->tempoSequence;
    const auto* sig = ts.getTimeSig (0);
    const double beats = sig ? sig->numerator * 4.0 / juce::jmax (1, sig->denominator.get()) : 4.0;
    return ts.toTime (te::BeatPosition::fromBeats (beats)).inSeconds();
}

void Studio::tidyNewRecordings (const std::vector<uint64_t>& before)
{
    impl->clipsBefore = std::set<uint64_t> (before.begin(), before.end());
    impl->tidyNewTakes();
}

void Studio::tick()
{
    if (! impl->edit) return;
    auto& tr = impl->edit->getTransport();
    const bool rec = tr.isRecording();
    if (rec) impl->lastRecPos = position();
    if (rec && punch() && ! impl->openPunch && position() > loopEnd() + postRoll() * impl->barSeconds())
        tr.stop (false, false);
    if (impl->wasRecording && ! tr.isRecording())
    {
        impl->applyLowLatency (false);
        impl->tidyNewTakes();
        finishPunchTake (impl->lastRecPos);
    }
    impl->wasRecording = tr.isRecording();
}

void Studio::Impl::tidyNewTakes()
{
    if (! edit || ! (bool) edit->state.getProperty ("roomtoneAutoXfade", true)) { clipsBefore.clear(); return; }
    const bool replace = ! (bool) edit->state.getProperty ("roomtoneOverdub", true) || edit->recordingPunchInOut;
    const auto xf = te::TimeDuration::fromSeconds (0.010), edge = te::TimeDuration::fromSeconds (0.004);
    for (auto* t : te::getAudioTracks (*edit))
        for (auto* c : t->getClips())
        {
            auto* n = dynamic_cast<te::WaveAudioClip*> (c);
            if (! n || clipsBefore.count (n->itemID.getRawID())) continue;
            // a new recording: no click at either end
            n->setFadeIn (std::max (n->getFadeIn(), edge));
            n->setFadeOut (std::max (n->getFadeOut(), edge));
            if (! replace) continue;
            const auto ns = n->getPosition().getStart(), ne = n->getPosition().getEnd();
            for (auto* o : t->getClips())
            {
                auto* w = dynamic_cast<te::WaveAudioClip*> (o);
                if (! w || w == n || ! clipsBefore.count (w->itemID.getRawID())) continue;
                auto pos = w->getPosition();
                const double srcLen = w->getSourceLength().inSeconds();
                // the older take that stops where the new one starts: it carries on 10 ms, fading out while the new one fades in
                if (std::abs ((pos.getEnd() - ns).inSeconds()) < 0.002
                    && (srcLen <= 0 || (pos.getOffset() + pos.getLength() + xf).inSeconds() <= srcLen))
                {
                    w->setEnd (ns + xf, false);
                    w->setFadeOut (xf);
                    n->setFadeIn (xf);
                }
                // the older take that starts where the new one stops: it starts 10 ms sooner, fading in under the new one's fade out
                else if (std::abs ((pos.getStart() - ne).inSeconds()) < 0.002 && pos.getOffset() >= xf)
                {
                    w->setPosition ({ { pos.getStart() - xf, pos.getEnd() }, pos.getOffset() - xf });
                    w->setFadeIn (xf);
                    n->setFadeOut (xf);
                }
            }
        }
    clipsBefore.clear();
}

void Studio::record()
{
    syncSwing();
    impl->applyRecordMode();
    // which recordings were already there (what's new afterwards gets tidied: fades and crossfades)
    impl->clipsBefore.clear();
    for (auto* t : te::getAudioTracks (*impl->edit))
        for (auto* c : t->getClips()) impl->clipsBefore.insert (c->itemID.getRawID());
    if (punch() && ! isPlaying())   // start a little before the punch range: the pre-roll
        setPosition (juce::jmax (0.0, loopStart() - preRoll() * impl->barSeconds()));
    impl->punchTake = punch();
    impl->openPunch = punch() && punchOpenEnded();
    if (impl->openPunch)   // nothing cuts the take off: the punch-out goes far away until you stop
        impl->edit->getTransport().setLoopRange ({ impl->tp (loopStart()), impl->tp (loopStart() + 6 * 3600.0) });
    impl->applyLowLatency (true);
    impl->wasRecording = true;
    if (! impl->liveMidi) impl->liveMidi = std::make_unique<Impl::LiveMidi> (*impl);
    impl->liveMidi->notes.clear();
    // count-in: the engine plays the click for these beats first (from before bar 1 if need be), then records
    {
        const int beatsPerBar = impl->edit->tempoSequence.getTimeSig (0) ? impl->edit->tempoSequence.getTimeSig (0)->numerator.get() : 4;
        impl->edit->state.setProperty ("roomtoneCountInBeats", countInBars() * beatsPerBar, nullptr);
    }
    auto& tr = impl->edit->getTransport();
    tr.ensureContextAllocated();
    tr.record (false);
    impl->recordStart = position();
}

void Studio::Impl::applyChannelRouting()
{
    if (! edit) return;
    std::array<std::vector<te::AudioTrack*>, 17> on;
    bool any = false;
    for (auto* t : te::getAudioTracks (*edit))
        if (const int ch = (int) t->state.getProperty ("roomtoneMidiChannel", 0); ch >= 1 && ch <= 16 && isInstrument (t))
        { on[(size_t) ch].push_back (t); any = true; }
    {
        unsigned bits = 0;
        for (int ch = 1; ch <= 16; ++ch) if (! on[(size_t) ch].empty()) bits |= 1u << (unsigned) (ch - 1);
        claimedChannels = bits;
    }
    if (! any && ! channelDevice (1, false)) return;   // never used: don't make the inputs
    edit->getTransport().ensureContextAllocated();
    int made = 0;
    for (int ch = 1; ch <= 16; ++ch) made += channelDevice (ch, any) != nullptr;
    edit->getTransport().ensureContextAllocated();
    int inEdit = 0;
    for (auto* in : edit->getAllInputDevices()) inEdit += channelOf (in->getInputDevice()) > 0;
    if (any && (made < 16 || inEdit < 16) && channelRetries++ < 20)   // the engine adds new inputs a moment later: again then
        juce::Timer::callAfterDelay (250, [this, alive = std::weak_ptr<int> (alive)] { if (! alive.expired()) applyChannelRouting(); });
    if (made == 16 && inEdit == 16) channelRetries = 0;
    for (auto* in : edit->getAllInputDevices())
    {
        auto& d = in->getInputDevice();
        const int ch = channelOf (d);
        if (ch > 0)   // channel N's input plays exactly its tracks
        {
            for (auto id : in->getTargets())
                if (std::find_if (on[(size_t) ch].begin(), on[(size_t) ch].end(), [id] (te::AudioTrack* t) { return t->itemID == id; }) == on[(size_t) ch].end())
                {
                    in->setRecordingEnabled (id, false);
                    (void) in->removeTarget (id, nullptr);
                }
            for (auto* t : on[(size_t) ch]) (void) in->setTarget (t->itemID, false, nullptr);
        }
        else if (auto* m = dynamic_cast<te::PhysicalMidiInputDevice*> (&d))   // the ports themselves: not the claimed channels
            for (int c = 1; c <= 16; ++c)
                if (m->isChannelAllowed (c) != on[(size_t) c].empty()) m->setChannelAllowed (c, on[(size_t) c].empty());
    }
}

void Studio::setTrackMidiChannel (int ti, int ch)
{
    auto* t = impl->track (ti);
    if (! t || ! impl->isInstrument (t)) return;
    t->state.setProperty ("roomtoneMidiChannel", juce::jlimit (0, 16, ch), nullptr);
    impl->applyChannelRouting();
    if ((bool) t->state.getProperty ("roomtoneArmed", false)) { setTrackArmed (ti, false); setTrackArmed (ti, true); }
}

int Studio::trackMidiChannel (int ti) const
{
    auto* t = impl->track (ti);
    return t ? (int) t->state.getProperty ("roomtoneMidiChannel", 0) : 0;
}

void Studio::giveTracksMidiChannels()
{
    int ch = 1;
    for (int ti = 0; ti < numTracks() && ch <= 16; ++ti)
        if (impl->isInstrument (impl->track (ti)))
            impl->track (ti)->state.setProperty ("roomtoneMidiChannel", ch++, nullptr);
    impl->applyChannelRouting();
}

std::vector<int> Studio::tracksOnMidiChannel (int ch) const
{
    std::vector<int> out;
    if (! impl->edit) return out;
    auto all = te::getAudioTracks (*impl->edit);
    for (auto* in : impl->edit->getAllInputDevices())
        if (Impl::channelOf (in->getInputDevice()) == ch)
            for (auto id : in->getTargets())
                for (int i = 0; i < all.size(); ++i) if (all[i]->itemID == id) out.push_back (i);
    std::sort (out.begin(), out.end());
    return out;
}

void Studio::setFollowMidiClock (bool on)
{
    impl->following = on;
    impl->clock.reset();
    const bool listen = impl->following || impl->autoChannels;
    impl->listenForClock (listen);
    impl->clockTimer.s = this;
    if (listen) impl->clockTimer.startTimer (20); else impl->clockTimer.stopTimer();
}

bool Studio::isMpcPort (const std::string& name) const
{
    return juce::String (name).containsIgnoreCase ("MPC");
}

void Studio::setAutoMpcChannels (bool on)
{
    impl->autoChannels = on;
    impl->newChannels = 0;
    impl->applyChannelRouting();
    setFollowMidiClock (impl->following);   // starts or stops the listener and timer as needed
}

bool Studio::autoMpcChannels() const { return impl->autoChannels; }

void Studio::handleAutoChannelNote (int channel, const std::string& from)
{
    if (! impl->autoChannels || ! isMpcPort (from) || channel < 1 || channel > 16) return;
    const unsigned bit = 1u << (unsigned) (channel - 1);
    if ((impl->claimedChannels.load() & bit) == 0) impl->newChannels.fetch_or (bit);
}

bool Studio::followMidiClock() const { return impl->following; }
double Studio::midiClockTempo() const
{
    return impl->clock.clockRunning (juce::Time::getMillisecondCounterHiRes() * 0.001) ? impl->clock.tempo() : 0.0;
}
std::string Studio::midiClockSource() const { return impl->clock.source(); }

void Studio::handleClockMessage (const juce::MidiMessage& m, double seconds, const std::string& from)
{
    impl->clock.handle (m, seconds, from);
}

void Studio::applyMidiClock()
{
    if (! impl->edit) return;
    if (const unsigned fresh = impl->newChannels.exchange (0); fresh != 0)   // MPC channels that just started playing
        for (int ch = 1; ch <= 16; ++ch)
            if ((fresh & (1u << (unsigned) (ch - 1))) && (impl->claimedChannels.load() & (1u << (unsigned) (ch - 1))) == 0)
            {
                const int t = addInstrumentTrack ("MPC ch " + std::to_string (ch));
                if (t < 0) continue;
                setTrackMidiChannel (t, ch);
                if (onAutoTrack) onAutoTrack (t, ch);
            }
    if (! impl->following) return;
    if (impl->following && ++impl->clockTimer.tick % 100 == 0)   // every 2 s: MIDI devices plugged in since
        if ((int) impl->clockListens.size() != (int) impl->engine.getDeviceManager().getMidiInDevices().size())
            impl->listenForClock (true);
    const double b = impl->clock.tempo();
    if (b >= 20 && b <= 400 && std::abs (b - tempo()) >= 0.1)   // the other machine leads the tempo (not an undo step)
        impl->edit->tempoSequence.getTempos()[0]->setBpm (b);
    const auto c = impl->clock.take();
    if (c.stop && isPlaying()) stop();
    if (c.songPositionBeats >= 0) setPosition (beatsToSeconds (c.songPositionBeats));
    if (c.start) { setPosition (0); if (! isPlaying()) play(); }
    else if (c.cont && ! isPlaying()) play();
}

bool Studio::isPlaying() const { return impl->edit && impl->edit->getTransport().isPlaying(); }
bool Studio::isRecording() const { return impl->edit && impl->edit->getTransport().isRecording(); }
double Studio::position() const { return impl->edit->getTransport().getPosition().inSeconds(); }
void Studio::setPosition (double s) { impl->edit->getTransport().setPosition (impl->tp (s)); }

void Studio::setLoop (bool on, double a, double b)
{
    auto& tr = impl->edit->getTransport();
    if (b > a + 0.01)
        tr.setLoopRange ({ impl->tp (a), impl->tp (b) });
    if (on) impl->edit->recordingPunchInOut = false;   // looping turns punch off (they can't both be on)
    tr.looping = on;
}

bool Studio::looping() const { return impl->edit->getTransport().looping; }
double Studio::loopStart() const { return impl->edit->getTransport().getLoopRange().getStart().inSeconds(); }
double Studio::loopEnd() const { return impl->edit->getTransport().getLoopRange().getEnd().inSeconds(); }
void Studio::setMetronome (bool on) { impl->edit->clickTrackEnabled = on; }
bool Studio::metronome() const { return impl->edit->clickTrackEnabled; }
void Studio::setMetronomeRecordingOnly (bool on) { impl->edit->clickTrackRecordingOnly = on; }
bool Studio::metronomeRecordingOnly() const { return impl->edit->clickTrackRecordingOnly; }
void Studio::setMetronomeVolume (float v) { impl->edit->setClickTrackVolume (juce::jlimit (0.0f, 1.0f, v)); }
float Studio::metronomeVolume() const { return impl->edit->getClickTrackVolume(); }
static std::atomic<int> gCountInBars { 0 };
void Studio::setCountInBars (int b) { gCountInBars = juce::jlimit (0, 8, b); }
int Studio::countInBars() { return gCountInBars.load(); }

// ---------------------------------------------------------------- undo

juce::ValueTree Studio::liveState() { return impl->edit ? impl->edit->state : juce::ValueTree(); }
void Studio::liveApplied (const juce::ValueTree& changed)
{
    if (! impl->edit) return;
    // Tracktion's plug-in knobs read the song when they're made; after a change from elsewhere they catch up here
    auto refresh = [] (te::Plugin& p) { for (auto* ap : p.getAutomatableParameters()) ap->updateFromAttachedValue(); };
    for (auto v = changed; v.isValid(); v = v.getParent())
        if (v.hasType (te::IDs::PLUGIN))
        {
            if (auto p = impl->edit->getPluginCache().getPluginFor (v)) refresh (*p);
            return;
        }
    // a whole track or the whole song: every plug-in in it
    std::function<void (const juce::ValueTree&)> all = [&] (const juce::ValueTree& t) {
        for (auto c : t)
        {
            if (c.hasType (te::IDs::PLUGIN)) { if (auto p = impl->edit->getPluginCache().getPluginFor (c)) refresh (*p); }
            else all (c);
        }
    };
    all (changed);
}

std::string Studio::songFolder() const { return impl->file.getParentDirectory().getFullPathName().toStdString(); }

bool Studio::undo() { return impl->edit && impl->undo().undo(); }
bool Studio::redo() { return impl->edit && impl->undo().redo(); }
bool Studio::canUndo() const { return impl->edit && impl->edit->getUndoManager().canUndo(); }
bool Studio::canRedo() const { return impl->edit && impl->edit->getUndoManager().canRedo(); }
void Studio::beginEdit() { if (impl->edit) impl->undo().beginNewTransaction(); }

bool Studio::renderToOgg (const std::string& oggPath, double* seconds)
{
    auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("mix", ".wav", false);
    if (! renderTo (wav.getFullPathName().toStdString())) return false;
    juce::WavAudioFormat wf;
    std::unique_ptr<juce::AudioFormatReader> r (wf.createReaderFor (wav.createInputStream().release(), true));
    bool ok = false;
    if (r)
    {
        if (seconds) *seconds = (double) r->lengthInSamples / r->sampleRate;
        juce::File out (oggPath);
        out.deleteFile();
        juce::OggVorbisAudioFormat ogg;
        if (auto os = out.createOutputStream())
        {
            // quality 4 of 0-10 (about 128 kbit/s): about 1 MB a minute, transparent for listening
            std::unique_ptr<juce::AudioFormatWriter> w (ogg.createWriterFor (os.get(), r->sampleRate, juce::jmin (2u, r->numChannels), 16, {}, 4));
            if (w)
            {
                os.release();
                ok = w->writeFromAudioReader (*r, 0, r->lengthInSamples);
            }
        }
    }
    r.reset();
    wav.deleteFile();
    return ok && juce::File (oggPath).getSize() > 0;
}

bool Studio::renderTo (const std::string& wav)
{
    syncSwing();
    juce::File out (wav);
    out.deleteFile();
    // reversed or transposed audio plays from a prepared copy, made in the background: wait for those first
    // (the preparing needs the message loop, so keep it running while waiting; at most 2 minutes)
    const auto until = juce::Time::getMillisecondCounter() + 120000u;
    for (;;)
    {
        bool ready = true;
        for (auto* t : te::getAudioTracks (*impl->edit))
            for (auto* c : t->getClips())
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                    if (! w->getPlaybackFile().isValid()) ready = false;
        if (ready || juce::Time::getMillisecondCounter() > until) break;
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
            mm->runDispatchLoopUntil (50);
    }
    // the song plus the longest effect tail (reverb, echoes), so the mix doesn't stop dead
    double tail = 0;
    for (auto* t : te::getAudioTracks (*impl->edit))
        for (auto* p : t->pluginList)
            if (p->isEnabled()) tail = juce::jmax (tail, p->getTailLength());
    for (auto* p : impl->edit->getMasterPluginList())
        if (p->isEnabled()) tail = juce::jmax (tail, p->getTailLength());
    tail = juce::jlimit (0.0, 10.0, tail);
    const te::TimeRange range (te::TimePosition(), te::TimePosition::fromSeconds (impl->edit->getLength().inSeconds() + tail));
    // what you hear: muted tracks left out, and with any track soloed only the soloed ones
    auto all = te::getAllTracks (*impl->edit);
    bool anySolo = false;
    for (auto* t : all) if (auto* a = dynamic_cast<te::AudioTrack*> (t)) anySolo = anySolo || a->isSolo (true);
    juce::Array<te::Track*> heard;
    for (auto* t : all)
    {
        if (auto* a = dynamic_cast<te::AudioTrack*> (t))
            if (a->isMuted (true) || (anySolo && ! a->isSolo (true) && ! a->isSoloIsolate (true))) continue;
        heard.add (t);
    }
    return te::Renderer::renderToFile ({}, out, *impl->edit, range, te::toBitSet (heard), true, true, {}, false)
           && out.existsAsFile();
}

int Studio::renderStems (const std::string& folder, bool withMaster, std::function<void (int, int)> progress)
{
    syncSwing();
    juce::File dir (folder);
    if (! dir.createDirectory()) return 0;
    // as for the mix: reversed or transposed audio plays from a prepared copy; wait for those (at most 2 minutes)
    const auto until = juce::Time::getMillisecondCounter() + 120000u;
    for (;;)
    {
        bool ready = true;
        for (auto* t : te::getAudioTracks (*impl->edit))
            for (auto* c : t->getClips())
                if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
                    if (! w->getPlaybackFile().isValid()) ready = false;
        if (ready || juce::Time::getMillisecondCounter() > until) break;
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
            mm->runDispatchLoopUntil (50);
    }
    // the master's effects off for the stems (they'd squash each stem on its own), put back after
    std::vector<std::pair<te::Plugin*, bool>> master;
    if (! withMaster)
        for (auto* p : impl->edit->getMasterPluginList()) { master.push_back ({ p, p->isEnabled() }); p->setEnabled (false); }
    auto tracks = te::getAudioTracks (*impl->edit);
    int done = 0, n = 0;
    for (auto* t : tracks)
    {
        ++n;
        if (progress) progress (n, tracks.size());
        if (t->isMuted (false) || t->getClips().isEmpty()) continue;
        juce::String name = juce::File::createLegalFileName (t->getName()).trim();
        if (name.isEmpty()) name = "Track";
        auto out = dir.getChildFile (juce::String (n).paddedLeft ('0', 2) + " " + name + ".wav");
        out.deleteFile();
        juce::Array<te::Track*> one { t };
        double tail = 0;
        for (auto* p : t->pluginList) if (p->isEnabled()) tail = juce::jmax (tail, p->getTailLength());
        const te::TimeRange range (te::TimePosition(), te::TimePosition::fromSeconds (impl->edit->getLength().inSeconds() + juce::jlimit (0.0, 10.0, tail)));
        if (te::Renderer::renderToFile ({}, out, *impl->edit, range, te::toBitSet (one), true, true, {}, false) && out.existsAsFile()) ++done;
    }
    for (auto& [p, on] : master) p->setEnabled (on);
    return done;
}

juce::AudioDeviceManager& Studio::audioDevices() { return impl->engine.getDeviceManager().deviceManager; }
void* Studio::engineForTests() { return &impl->engine; }

} // namespace roomtone

namespace roomtone {

std::vector<std::string> Studio::autoMix()
{
    std::vector<std::string> out;
    auto tracks = te::getAudioTracks (*impl->edit);
    if (tracks.isEmpty()) return out;
    const double len = impl->edit->getLength().inSeconds();
    if (len <= 0.05) return out;
    // measure without the master's processing
    std::vector<te::Plugin*> masterOn;
    for (auto* p : impl->edit->getMasterPluginList()) if (p->isEnabled()) { masterOn.push_back (p); p->setEnabled (false); }
    enum Role { drums, bass, vocal, other };
    struct M { int index; Role role; double rmsDb; };
    std::vector<M> ms;
    auto has = [] (const juce::String& s, std::initializer_list<const char*> words) {
        for (auto* w : words) if (s.containsIgnoreCase (w)) return true;
        return false;
    };
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("roomtone_automix.wav");
    for (int i = 0; i < tracks.size(); ++i)
    {
        auto* t = tracks[i];
        if (t->isMuted (false) || t->getClips().isEmpty()) continue;
        const auto name = t->getName();
        auto info = trackInfo (i);
        Role role = other;
        if (has (name, { "drum", "beat", "kick", "snare", "hat", "perc" })) role = drums;
        else if (has (name, { "bass", "808" })) role = bass;
        else if (has (name, { "vocal", "vox", "voice", "sing", "rap", "verse", "chorus", "hook", "adlib" })) role = vocal;
        else if (! info.instrument)
            for (auto* f : impl->effects (t))
                if (f->kind().id == "autopitch" || f->kind().id == "voiceclean" || f->kind().id == "rider") role = vocal;
        tmp.deleteFile();
        juce::Array<te::Track*> one; one.add (t);
        if (! te::Renderer::renderToFile ({}, tmp, *impl->edit, { te::TimePosition(), te::TimePosition::fromSeconds (len) },
                                          te::toBitSet (one), true, true, {}, false)) continue;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (tmp));
        if (! r) continue;
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        const int fr = juce::jmax (64, (int) (0.05 * r->sampleRate));   // loudness where it plays: 50 ms frames within 30 dB of its loudest
        r.reset();
        std::vector<double> p;
        for (int at = 0; at + fr <= b.getNumSamples(); at += fr)
        {
            double e = 0;
            for (int c = 0; c < b.getNumChannels(); ++c) { auto x = b.getRMSLevel (c, at, fr); e += x * x; }
            p.push_back (e / juce::jmax (1, b.getNumChannels()));
        }
        double mx = 0; for (auto v : p) mx = juce::jmax (mx, v);
        if (mx < 1e-10) continue;
        double sum = 0; int n = 0;
        for (auto v : p) if (v > mx * 1e-3) { sum += v; ++n; }
        ms.push_back ({ i, role, 10 * std::log10 (sum / n) });
    }
    tmp.deleteFile();
    for (auto* p : masterOn) p->setEnabled (true);
    int others = 0;
    for (auto& m : ms) if (m.role == other) ++others;
    beginEdit();
    int side = 0;
    for (auto& m : ms)
    {
        double target = m.role == drums ? -17 : m.role == bass ? -19 : m.role == vocal ? -16 : -21 - 1.5 * std::log2 (juce::jmax (1, others));
        const float now = trackInfo (m.index).volumeDb;
        const float vol = (float) juce::jlimit (-40.0, 6.0, now + target - m.rmsDb);
        float pan = 0;
        if (m.role == other && others > 1)
        {
            static const float spread[] = { -0.35f, 0.35f, -0.2f, 0.2f, -0.5f, 0.5f };
            pan = spread[side++ % 6];
        }
        setTrackVolumeDb (m.index, vol);
        setTrackPan (m.index, pan);
        static const char* roles[] = { "drums", "bass", "vocal", "part" };
        out.push_back (trackInfo (m.index).name + " (" + roles[m.role] + "): " + juce::String (vol, 1).toStdString() + " dB, "
                       + (pan == 0 ? std::string ("centre") : (pan < 0 ? "left " : "right ") + std::to_string ((int) std::lround (std::abs (pan) * 100)) + "%"));
    }
    return out;
}

int Studio::audioToMidi (uint64_t id, const std::string& soundPath)
{
    Region reg; bool found = false;
    for (int t = 0; t < numTracks() && ! found; ++t)
        for (auto& r : regions (t)) if (r.id == id) { reg = r; found = true; break; }
    if (! found || reg.midi || reg.file.empty()) return -1;
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (reg.file)));
    if (! rd) return -1;
    const double sr = rd->sampleRate, rate = reg.rate > 0 ? reg.rate : 1.0;
    const double srcLen = reg.loopLength > 0 ? reg.loopLength : reg.length * rate;
    const juce::int64 from = (juce::int64) (reg.offset * sr), count = juce::jmin ((juce::int64) (srcLen * sr), rd->lengthInSamples - from);
    if (count < (juce::int64) (0.1 * sr) || count > (juce::int64) (600 * sr)) return -1;
    juce::AudioBuffer<float> b ((int) rd->numChannels, (int) count);
    rd->read (&b, 0, (int) count, from, true, true);
    std::vector<float> x ((size_t) count);
    for (int i = 0; i < (int) count; ++i)
    {
        float v = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) v += b.getSample (c, i);
        x[(size_t) i] = v / (float) b.getNumChannels();
    }
    // a pitch (MIDI note, or -1) and a level every 10 ms
    const int window = sr > 50000 ? 4096 : 2048, hop = (int) (0.01 * sr);
    lyricore::modules::PitchDetector det;
    det.prepare (window);
    std::vector<int> note; std::vector<float> level;
    float peak = 1e-9f;
    for (int at = 0; at + window <= (int) count; at += hop)
    {
        float clarity = 0, e = 0;
        for (int i = 0; i < window; ++i) e += x[(size_t) (at + i)] * x[(size_t) (at + i)];
        const float rms = std::sqrt (e / (float) window);
        const float hz = det.detect (x.data() + at, window, sr, 55, 1400, clarity);
        note.push_back (hz > 0 ? (int) std::lround (69 + 12 * std::log2 (hz / 440.0)) : -1);
        level.push_back (rms);
        peak = juce::jmax (peak, rms);
    }
    for (size_t i = 0; i < note.size(); ++i)   // quiet frames (breaths, bleed) are no note
        if (level[i] < peak * 0.03f) note[i] = -1;
    // smooth over 5 frames (a majority), so a wobble at a note's edge doesn't split it
    std::vector<int> sm (note);
    for (size_t i = 2; i + 2 < note.size(); ++i)
    {
        std::map<int, int> votes;
        for (size_t k = i - 2; k <= i + 2; ++k) ++votes[note[k]];
        int best = note[i], bestN = 0;
        for (auto& [n, c] : votes) if (c > bestN) { best = n; bestN = c; }
        sm[i] = bestN >= 3 ? best : note[i];
    }
    // runs of the same note, at least 60 ms long, become notes (times relative to the region, in beats)
    std::vector<Note> notes;
    const double startBeat = secondsToBeats (reg.start);
    auto beatAt = [&] (size_t frame) { return secondsToBeats (reg.start + (frame * hop + window / 2) / sr / rate) - startBeat; };
    for (size_t i = 0; i < sm.size();)
    {
        size_t j = i;
        while (j < sm.size() && sm[j] == sm[i]) ++j;
        if (sm[i] >= 24 && sm[i] <= 108 && (j - i) * hop >= 0.06 * sr)
        {
            float lv = 0;
            for (size_t k = i; k < j; ++k) lv = juce::jmax (lv, level[k]);
            const int vel = juce::jlimit (30, 127, (int) (127 * std::pow (lv / peak, 0.5f)));
            notes.push_back ({ sm[i], beatAt (i), juce::jmax (0.05, beatAt (j) - beatAt (i)), vel });
        }
        i = j;
    }
    if (notes.empty()) return -1;
    beginEdit();
    const int t = soundPath.empty() ? addFullBlendaTrack (reg.name + " (MIDI)") : addInstrumentTrack (reg.name + " (MIDI)", soundPath);
    if (t < 0) return -1;
    addMidiRegion (t, startBeat, secondsToBeats (reg.start + reg.length) - startBeat, notes);
    return t;
}

} // namespace roomtone

namespace roomtone {

static juce::File samplesFolder (const juce::File& song)
{
    auto d = song.getParentDirectory().getChildFile ("Samples");
    d.createDirectory();
    return d;
}

// silence trimmed off both ends (below -50 dB of the loudest), with a few ms kept and short fades
static bool trimAndSave (juce::AudioBuffer<float>& b, double rate, const juce::File& out)
{
    const int n = b.getNumSamples();
    if (n <= 0) return false;
    const float pk = b.getMagnitude (0, n);
    if (pk < 1e-5f) return false;
    const float thr = pk * 0.0032f;
    int a = 0, z = n - 1;
    auto loud = [&] (int i) { for (int c = 0; c < b.getNumChannels(); ++c) if (std::abs (b.getSample (c, i)) > thr) return true; return false; };
    while (a < n && ! loud (a)) ++a;
    while (z > a && ! loud (z)) --z;
    a = juce::jmax (0, a - (int) (0.005 * rate));
    z = juce::jmin (n - 1, z + (int) (0.05 * rate));
    const int len = z - a + 1;
    juce::AudioBuffer<float> t (b.getNumChannels(), len);
    for (int c = 0; c < b.getNumChannels(); ++c) t.copyFrom (c, 0, b, c, a, len);
    const int f = juce::jmin (len / 4, (int) (0.003 * rate));
    if (f > 0) { t.applyGainRamp (0, f, 0, 1); t.applyGainRamp (len - f, f, 1, 0); }
    out.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (out), rate, (unsigned) t.getNumChannels(), 24, {}, 0));
    return w && w->writeFromAudioSampleBuffer (t, 0, len);
}

int Studio::addPadTrack (const std::string& name)
{
    const int i = addAudioTrack (name);
    auto* t = impl->track (i);
    if (! t) return -1;
    juce::ValueTree v (te::IDs::PLUGIN);
    v.setProperty (te::IDs::type, PadPlugin::xmlTypeName, nullptr);
    auto p = impl->edit->getPluginCache().createNewPlugin (v);
    if (! p) return -1;
    t->pluginList.insertPlugin (p, 0, nullptr);   // first, before the EQ
    return i;
}

bool Studio::isPadTrack (int ti) const { return impl->pads (impl->track (ti)) != nullptr; }

PadSettings Studio::pad (int ti, int p) const
{
    auto* pl = impl->pads (impl->track (ti));
    return pl ? pl->pad (p) : PadSettings {};
}

bool Studio::setPad (int ti, int p, const PadSettings& s)
{
    auto* pl = impl->pads (impl->track (ti));
    if (! pl || ! juce::isPositiveAndBelow (p, PadPlugin::kPads)) return false;
    pl->setPad (p, s, &impl->undo());
    return true;
}

bool Studio::loadPad (int ti, int p, const std::string& file)
{
    juce::File f (file);
    if (! f.existsAsFile()) return false;
    beginEdit();
    PadSettings s;
    s.file = file;
    s.name = f.getFileNameWithoutExtension().toStdString();
    if (! setPad (ti, p, s)) return false;
    if (f.getSize() < 40 * 1024 * 1024) analysis (file);   // its tempo and key, ready for the pad screen and the song's key
    return padSeconds (ti, p) > 0;
}

bool Studio::clearPad (int ti, int p) { beginEdit(); return setPad (ti, p, {}); }

bool Studio::copyPad (int ti, int from, int to)
{
    if (! juce::isPositiveAndBelow (from, PadPlugin::kPads) || from == to) return false;
    beginEdit();
    return setPad (ti, to, pad (ti, from));
}

double Studio::padSeconds (int ti, int p) const
{
    auto* pl = impl->pads (impl->track (ti));
    return pl && juce::isPositiveAndBelow (p, PadPlugin::kPads) ? pl->padSeconds (p) : 0.0;
}

std::vector<float> Studio::padPeaks (int ti, int p) const
{
    auto* pl = impl->pads (impl->track (ti));
    if (! pl || ! juce::isPositiveAndBelow (p, PadPlugin::kPads)) return {};
    auto* v = pl->padPeaks (p);
    return v ? *v : std::vector<float> {};
}

int Studio::padLastPlayed (int ti) const
{
    auto* pl = impl->pads (impl->track (ti));
    return pl ? pl->lastPlayed() : -1;
}

int Studio::chopToPads (int ti, const std::string& file, int first, int mode)
{
    if (! isPadTrack (ti)) return 0;
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (file)));
    if (! r || r->lengthInSamples < 64) return 0;
    const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 120));
    std::vector<int> at;
    if (mode == 0)
    {
        juce::AudioBuffer<float> b ((int) r->numChannels, n);
        r->read (&b, 0, n, 0, true, true);
        std::vector<float> mono ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            float v = 0;
            for (int c = 0; c < b.getNumChannels(); ++c) v += b.getSample (c, i);
            mono[(size_t) i] = v / (float) b.getNumChannels();
        }
        at = findAudioHits (mono, r->sampleRate);
    }
    else
    {
        const int parts = mode == 1 ? 8 : 16;
        for (int i = 0; i < parts; ++i) at.push_back ((int) ((juce::int64) n * i / parts));
    }
    beginEdit();
    const auto name = juce::File (file).getFileNameWithoutExtension().toStdString();
    int made = 0;
    for (size_t i = 0; i < at.size() && first + (int) i < PadPlugin::kPads; ++i)
    {
        PadSettings s;
        s.file = file;
        s.name = name + " " + std::to_string (i + 1);
        s.start = (double) at[i] / n;
        s.end = i + 1 < at.size() ? (double) at[i + 1] / n : 1.0;
        s.choke = 0;
        setPad (ti, first + (int) i, s);
        ++made;
    }
    return made;
}

namespace {
bool readMono (const std::string& file, juce::AudioBuffer<float>& b, std::vector<float>& mono, double& sr)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (file)));
    if (! r || r->lengthInSamples < 64) return false;
    const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 120));
    b.setSize ((int) r->numChannels, n);
    r->read (&b, 0, n, 0, true, true);
    mono.assign ((size_t) n, 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < n; ++i) mono[(size_t) i] += b.getSample (c, i) / (float) b.getNumChannels();
    sr = r->sampleRate;
    return true;
}
}

int Studio::countHits (const std::string& file)
{
    juce::AudioBuffer<float> b; std::vector<float> mono; double sr = 0;
    return readMono (file, b, mono, sr) ? (int) findAudioHits (mono, sr).size() : 0;
}

std::string Studio::oneShotFrom (const std::string& file, int hit)
{
    juce::AudioBuffer<float> b; std::vector<float> mono; double sr = 0;
    if (! readMono (file, b, mono, sr)) return {};
    auto at = findAudioHits (mono, sr);
    if (at.empty()) at.push_back (0);
    hit = juce::jlimit (0, (int) at.size() - 1, hit);
    const int n = b.getNumSamples();
    const int from = juce::jmax (0, at[(size_t) hit] - (int) (sr * 0.002));   // 2 ms before, to keep the attack
    int to = hit + 1 < (int) at.size() ? at[(size_t) hit + 1] : n;
    to = juce::jmin (to, from + (int) (sr * 4.0));                              // 4 s at most
    // the end: where it has died away (below -50 dB of its peak for 20 ms), else the next hit
    float peak = 0;
    for (int i = from; i < to; ++i) peak = juce::jmax (peak, std::abs (mono[(size_t) i]));
    const float quiet = peak * 0.003f;
    const int hold = (int) (sr * 0.02);
    int run = 0;
    for (int i = from + (int) (sr * 0.03); i < to; ++i)
    {
        run = std::abs (mono[(size_t) i]) < quiet ? run + 1 : 0;
        if (run > hold) { to = i; break; }
    }
    const int len = to - from;
    if (len < (int) (sr * 0.01)) return {};
    juce::AudioBuffer<float> out (b.getNumChannels(), len);
    for (int c = 0; c < b.getNumChannels(); ++c) out.copyFrom (c, 0, b, c, from, len);
    const int fade = juce::jmin (len / 4, (int) (sr * 0.03));
    out.applyGainRamp (len - fade, fade, 1.0f, 0.0f);
    auto dir = juce::File (juce::String (songFolder())).getChildFile ("Samples");
    dir.createDirectory();
    auto dest = dir.getNonexistentChildFile (juce::File (file).getFileNameWithoutExtension() + " hit " + juce::String (hit + 1), ".wav", false);
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (dest.createOutputStream().release(), sr, (unsigned) out.getNumChannels(), 24, {}, 0));
    if (! w || ! w->writeFromAudioSampleBuffer (out, 0, len)) return {};
    return dest.getFullPathName().toStdString();
}

bool Studio::startSampling (int input)
{
    auto& dm = impl->engine.getDeviceManager().deviceManager;
    auto* d = dm.getCurrentAudioDevice();
    if (! d || isSampling()) return false;
    // which of the device's active inputs this Roomtone input is
    std::vector<te::WaveInputDevice*> ins;
    for (int i = 0; i < impl->engine.getDeviceManager().getNumWaveInDevices(); ++i)
        if (auto* w = impl->engine.getDeviceManager().getWaveInDevice (i)) if (w->isEnabled()) ins.push_back (w);
    int first = 0, count = 1;
    if (juce::isPositiveAndBelow (input, (int) ins.size()))
    {
        auto rg = ins[(size_t) input]->deviceDescription.getDeviceChannelRange();
        first = (int) rg.first; count = (int) (rg.second - rg.first);
    }
    auto active = d->getActiveInputChannels();
    auto indexAmongActive = [&] (int ch) { int k = 0; for (int i = 0; i < ch; ++i) k += active[i] ? 1 : 0; return active[ch] ? k : -1; };
    auto c = std::make_unique<Impl::Capture>();
    c->chA = indexAmongActive (first);
    c->chB = count > 1 ? indexAmongActive (first + 1) : -1;
    if (c->chA < 0) return false;
    c->rate = d->getCurrentSampleRate();
    const size_t cap = (size_t) (c->rate * 300);
    c->l.assign (cap, 0.0f); c->r.assign (cap, 0.0f);
    c->on = true;
    impl->capture = std::move (c);
    dm.addAudioCallback (impl->capture.get());
    return true;
}

bool Studio::isSampling() const { return impl->capture && impl->capture->on.load(); }
float Studio::samplingLevel() const { return impl->capture ? impl->capture->level.load() : 0.0f; }

std::string Studio::stopSampling (int ti, int p)
{
    if (! impl->capture) return {};
    impl->capture->on = false;
    impl->engine.getDeviceManager().deviceManager.removeAudioCallback (impl->capture.get());
    auto c = std::move (impl->capture);
    const int n = c->written.load();
    if (n < (int) (0.02 * c->rate)) return {};
    juce::AudioBuffer<float> b (c->chB >= 0 ? 2 : 1, n);
    b.copyFrom (0, 0, c->l.data(), n);
    if (c->chB >= 0) b.copyFrom (1, 0, c->r.data(), n);
    auto out = samplesFolder (impl->file).getNonexistentChildFile ("Sample", ".wav", false);
    if (! trimAndSave (b, c->rate, out)) return {};
    if (isPadTrack (ti)) loadPad (ti, p, out.getFullPathName().toStdString());
    return out.getFullPathName().toStdString();
}

std::string Studio::resampleSong (int ti, int p)
{
    auto tmp = samplesFolder (impl->file).getNonexistentChildFile ("Resample", ".wav", false);
    if (! renderTo (tmp.getFullPathName().toStdString())) return {};
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    juce::AudioBuffer<float> b;
    double rate = 48000;
    {
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (tmp));
        if (! r) return {};
        rate = r->sampleRate;
        const bool loopOn = looping() && loopEnd() > loopStart() + 0.05;
        const juce::int64 a = loopOn ? (juce::int64) (loopStart() * rate) : 0;
        const juce::int64 z = loopOn ? std::min<juce::int64> (r->lengthInSamples, (juce::int64) (loopEnd() * rate)) : r->lengthInSamples;
        const int n = (int) std::clamp<juce::int64> (z - a, 0, (juce::int64) (rate * 120));
        b.setSize ((int) r->numChannels, n);
        r->read (&b, 0, n, a, true, true);
    }
    if (! trimAndSave (b, rate, tmp)) { tmp.deleteFile(); return {}; }
    if (isPadTrack (ti)) loadPad (ti, p, tmp.getFullPathName().toStdString());
    return tmp.getFullPathName().toStdString();
}

} // namespace roomtone

namespace roomtone {

static const char* kPackPrefix = "roomtonepack:";

// a WAV/AIFF as a temporary FLAC (same sound, about half the size); empty if it can't be read
static juce::File toFlac (const juce::File& src)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (src));
    if (! r || r->numChannels > 8) return {};
    auto out = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("pack", ".flac", false);
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::OutputStream> os (out.createOutputStream().release());
    if (! os) return {};
    const int bits = juce::jlimit (16, 24, (int) r->bitsPerSample);   // FLAC has no float: 24-bit keeps it clean
    std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os.get(), r->sampleRate, r->numChannels, bits, {}, 5));
    if (! w) return {};
    os.release();
    if (! w->writeFromAudioReader (*r, 0, r->lengthInSamples)) { w.reset(); out.deleteFile(); return {}; }
    return out;
}

bool Studio::exportPack (const std::string& packPath, int* packed, bool compact)
{
    if (! save()) return false;
    auto xml = juce::XmlDocument::parse (impl->file);
    if (! xml) return false;
    // every attribute that names an audio file that exists: that file goes in the pack
    std::map<juce::String, juce::String> inPack;   // absolute path -> name in the pack
    std::set<juce::String> used;
    std::function<void (juce::XmlElement&)> walk = [&] (juce::XmlElement& e) {
        for (int i = 0; i < e.getNumAttributes(); ++i)
        {
            const auto v = e.getAttributeValue (i);
            if (v.length() < 4 || v.length() > 1024 || v.startsWith (kPackPrefix)) continue;
            juce::File f = juce::File::isAbsolutePath (v) ? juce::File (v) : impl->file.getParentDirectory().getChildFile (v);
            // a bare name counts only if it's an audio file next to the song (a sound kept beside it)
            if (! f.existsAsFile() || ! f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) continue;
            auto key = f.getFullPathName();
            if (! inPack.count (key))
            {
                const auto ext = compact && f.hasFileExtension ("wav;aif;aiff") ? juce::String (".flac") : f.getFileExtension();
                juce::String name = f.getFileNameWithoutExtension() + ext;
                for (int k = 2; used.count (name.toLowerCase()); ++k) name = f.getFileNameWithoutExtension() + " " + juce::String (k) + ext;
                used.insert (name.toLowerCase());
                inPack[key] = name;
            }
            e.setAttribute (e.getAttributeName (i), kPackPrefix + inPack[key]);
        }
        for (auto* c : e.getChildIterator()) walk (*c);
    };
    walk (*xml);
    juce::ZipFile::Builder zip;
    auto songText = std::make_unique<juce::MemoryOutputStream>();
    *songText << xml->toString();
    auto tmpSong = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("pack", ".roomtone", false);
    tmpSong.replaceWithText (xml->toString());
    zip.addFile (tmpSong, 9, "song.roomtone");
    std::vector<juce::File> temps;
    for (auto& [abs, name] : inPack)
    {
        juce::File src (abs);
        if (compact && name.endsWithIgnoreCase (".flac") && ! src.hasFileExtension ("flac"))
        {
            auto f = toFlac (src);
            if (f == juce::File()) { for (auto& t : temps) t.deleteFile(); tmpSong.deleteFile(); return false; }
            temps.push_back (f);
            zip.addFile (f, 0, "Audio/" + name);   // FLAC is compressed already
        }
        else
            zip.addFile (src, compact && src.hasFileExtension ("flac;ogg;mp3") ? 0 : 6, "Audio/" + name);
    }
    juce::File out (packPath);
    out.deleteFile();
    bool ok = false;
    {
        juce::FileOutputStream os (out);
        ok = os.openedOk() && zip.writeToStream (os, nullptr);
    }
    tmpSong.deleteFile();
    for (auto& t : temps) t.deleteFile();
    if (packed) *packed = (int) inPack.size();
    return ok && out.existsAsFile();
}

std::string Studio::importPack (const std::string& packPath, const std::string& destFolder)
{
    juce::File pack (packPath);
    juce::ZipFile zip (pack);
    if (zip.getIndexOfFileName ("song.roomtone") < 0) return {};
    auto folder = juce::File (destFolder).getNonexistentChildFile (pack.getFileNameWithoutExtension(), "", false);
    if (! folder.createDirectory()) return {};
    if (zip.uncompressTo (folder, true).failed()) return {};
    auto song = folder.getChildFile ("song.roomtone");
    auto xml = juce::XmlDocument::parse (song);
    if (! xml) return {};
    std::function<void (juce::XmlElement&)> walk = [&] (juce::XmlElement& e) {
        for (int i = 0; i < e.getNumAttributes(); ++i)
        {
            const auto v = e.getAttributeValue (i);
            if (v.startsWith (kPackPrefix))
                e.setAttribute (e.getAttributeName (i), folder.getChildFile ("Audio").getChildFile (v.substring ((int) strlen (kPackPrefix))).getFullPathName());
        }
        for (auto* c : e.getChildIterator()) walk (*c);
    };
    walk (*xml);
    auto named = folder.getChildFile (pack.getFileNameWithoutExtension() + ".roomtone");
    named.replaceWithText (xml->toString());
    song.deleteFile();
    return openProject (named.getFullPathName().toStdString()) ? named.getFullPathName().toStdString() : std::string();
}


// ============================================================================ automation

namespace {
    const juce::Identifier kShownAuto ("roomtoneShownAuto");
    float toNorm (juce::Range<float> r, float v) { return r.getLength() > 0 ? juce::jlimit (0.0f, 1.0f, (v - r.getStart()) / r.getLength()) : 0.0f; }
    float fromNorm (juce::Range<float> r, float n) { return r.getStart() + r.getLength() * n; }

    te::AutomatableParameter* findParam (te::AudioTrack* t, const std::string& id)
    {
        if (! t) return nullptr;
        const juce::String s (id);
        if (s == "volume" || s == "pan")
            if (auto vp = t->getVolumePlugin())
                return s == "volume" ? vp->volParam.get() : vp->panParam.get();
        const auto item = s.upToFirstOccurrenceOf ("|", false, false);
        const auto pid = s.fromFirstOccurrenceOf ("|", false, false);
        for (auto* p : t->pluginList)
            if (p->itemID.toString() == item)
                return p->getAutomatableParameterByID (pid).get();
        return nullptr;
    }
}

std::vector<Studio::AutoParam> Studio::automationParams (int ti) const
{
    std::vector<AutoParam> out;
    auto* t = impl->track (ti);
    if (! t) return out;
    if (auto vp = t->getVolumePlugin())
    {
        out.push_back ({ "volume", "Volume", "Track", vp->volParam->hasAutomationPoints() });
        out.push_back ({ "pan", "Pan", "Track", vp->panParam->hasAutomationPoints() });
    }
    for (auto* p : t->pluginList)
    {
        if (dynamic_cast<te::VolumeAndPanPlugin*> (p) || dynamic_cast<te::LevelMeterPlugin*> (p)) continue;
        for (auto* ap : p->getAutomatableParameters())
            out.push_back ({ (p->itemID.toString() + "|" + ap->paramID).toStdString(), ap->getParameterName().toStdString(),
                             p->getName().toStdString(), ap->hasAutomationPoints() });
    }
    return out;
}

std::vector<Studio::AutoPoint> Studio::automation (int ti, const std::string& id) const
{
    std::vector<AutoPoint> out;
    if (auto* ap = findParam (impl->track (ti), id))
    {
        auto& c = ap->getCurve();
        const auto range = ap->getValueRange();
        for (int i = 0; i < c.getNumPoints(); ++i)
            out.push_back ({ c.getPointTime (i).inSeconds(), toNorm (range, c.getPointValue (i)) });
    }
    return out;
}

int Studio::addAutomationPoint (int ti, const std::string& id, double time, float value)
{
    auto* ap = findParam (impl->track (ti), id);
    if (! ap) return -1;
    impl->undo().beginNewTransaction();
    auto& c = ap->getCurve();
    if (c.getNumPoints() == 0 && time > 0.01)   // the curve starts where the knob is now
        c.addPoint (te::TimePosition(), ap->getCurrentValue(), 0.0f, &impl->undo());
    const float v = fromNorm (ap->getValueRange(), juce::jlimit (0.0f, 1.0f, value));
    return c.addPoint (te::TimePosition::fromSeconds (juce::jmax (0.0, time)), v, 0.0f, &impl->undo());
}

int Studio::moveAutomationPoint (int ti, const std::string& id, int index, double time, float value)
{
    auto* ap = findParam (impl->track (ti), id);
    if (! ap || ! juce::isPositiveAndBelow (index, ap->getCurve().getNumPoints())) return -1;
    const float v = fromNorm (ap->getValueRange(), juce::jlimit (0.0f, 1.0f, value));
    return ap->getCurve().movePoint (*ap, index, te::TimePosition::fromSeconds (juce::jmax (0.0, time)), v, false, &impl->undo());
}

void Studio::removeAutomationPoint (int ti, const std::string& id, int index)
{
    auto* ap = findParam (impl->track (ti), id);
    if (! ap || ! juce::isPositiveAndBelow (index, ap->getCurve().getNumPoints())) return;
    impl->undo().beginNewTransaction();
    ap->getCurve().removePoint (index, &impl->undo());
}

void Studio::clearAutomation (int ti, const std::string& id)
{
    if (auto* ap = findParam (impl->track (ti), id))
    {
        impl->undo().beginNewTransaction();
        ap->getCurve().clear (&impl->undo());
    }
}

float Studio::automationValue (int ti, const std::string& id) const
{
    auto* ap = findParam (impl->track (ti), id);
    return ap ? toNorm (ap->getValueRange(), ap->getCurrentValue()) : 0.0f;
}

std::string Studio::automationText (int ti, const std::string& id, float value) const
{
    auto* ap = findParam (impl->track (ti), id);
    if (! ap) return {};
    const float v = fromNorm (ap->getValueRange(), juce::jlimit (0.0f, 1.0f, value));
    if (id == "volume") return (juce::String (te::volumeFaderPositionToDB (v), 1) + " dB").toStdString();
    if (id == "pan") return std::abs (v) < 0.01f ? "Centre" : ((v < 0 ? "L " : "R ") + juce::String (juce::roundToInt (std::abs (v) * 100))).toStdString();
    return (ap->valueToString (v) + " " + ap->getLabel()).trim().toStdString();
}

void Studio::showAutomation (int ti, const std::string& id)
{
    if (auto* t = impl->track (ti)) t->state.setProperty (kShownAuto, juce::String (id), nullptr);
}

std::string Studio::shownAutomation (int ti) const
{
    auto* t = impl->track (ti);
    return t ? t->state[kShownAuto].toString().toStdString() : std::string();
}

void Studio::setAutomationWrite (bool on) { impl->edit->getAutomationRecordManager().setWritingAutomation (on); }
bool Studio::automationWrite() const { return impl->edit->getAutomationRecordManager().isWritingAutomation(); }


// ============================================================================ sampling an instrument

namespace { std::string& myInstDir() { static std::string d; return d; } }
void Studio::setMyInstrumentsFolder (const std::string& d) { myInstDir() = d; }
std::string Studio::myInstrumentsFolder() { return myInstDir(); }

std::string Studio::sampleInstrument (int ti, const SampleSettings& set, std::string* error)
{
    auto fail = [error] (const std::string& e) { if (error) *error = e; return std::string(); };
    auto* t = impl->track (ti);
    if (! t || ! trackInfo (ti).instrument) return fail ("Pick an instrument track to sample.");
    if (myInstDir().empty()) return fail ("No folder for My Instruments.");
    const auto name = juce::File::createLegalFileName (juce::String (set.name).trim()).toStdString();
    if (name.empty()) return fail ("Give the instrument a name.");
    const int layers = juce::jlimit (1, 3, set.layers), step = juce::jlimit (1, 12, set.step);
    std::vector<int> notes;
    for (int n = juce::jlimit (0, 127, set.lowNote); n <= juce::jlimit (0, 127, set.highNote); n += step) notes.push_back (n);
    if (notes.empty()) return fail ("No notes to sample.");
    static const int vels[3][3] = { { 100, 0, 0 }, { 64, 120, 0 }, { 45, 90, 127 } };
    const double slot = juce::jlimit (0.2, 20.0, set.noteSeconds) + juce::jlimit (0.0, 20.0, set.tailSeconds);
    const int count = (int) notes.size() * layers;

    // play them after the end of the song, render that stretch of this track alone, then take the clip away again
    auto& ts = impl->edit->tempoSequence;
    const double t0 = std::ceil (impl->edit->getLength().inSeconds()) + 4.0, t1 = t0 + count * slot + 1.0;
    auto clip = t->insertMIDIClip ({ te::TimePosition::fromSeconds (t0), te::TimePosition::fromSeconds (t1) }, nullptr);
    if (! clip) return fail ("Couldn't add the notes.");
    const auto b0 = ts.toBeats (te::TimePosition::fromSeconds (t0)).inBeats();
    for (int l = 0; l < layers; ++l)
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const double at = t0 + (l * (double) notes.size() + (double) i) * slot;
            const double sb = ts.toBeats (te::TimePosition::fromSeconds (at)).inBeats() - b0;
            const double eb = ts.toBeats (te::TimePosition::fromSeconds (at + set.noteSeconds)).inBeats() - b0;
            clip->getSequence().addNote (notes[i], te::BeatPosition::fromBeats (sb), te::BeatDuration::fromBeats (eb - sb), vels[layers - 1][l], 0, nullptr);
        }
    std::vector<te::Plugin*> off;
    if (! set.withEffects)
        for (auto* p : t->pluginList)
            if ((dynamic_cast<FxPlugin*> (p) || dynamic_cast<EqPlugin*> (p)) && p->isEnabled()) { p->setEnabled (false); off.push_back (p); }
    std::vector<te::Plugin*> masterOff;
    for (auto* p : impl->edit->getMasterPluginList()) if (p->isEnabled()) { p->setEnabled (false); masterOff.push_back (p); }
    auto tmp = juce::File::createTempFile (".wav");
    const bool ok = te::Renderer::renderToFile ({}, tmp, *impl->edit, { te::TimePosition::fromSeconds (t0), te::TimePosition::fromSeconds (t1) },
                                                te::toBitSet (juce::Array<te::Track*> { t }), true, false, {}, false) && tmp.existsAsFile();
    for (auto* p : off) p->setEnabled (true);
    for (auto* p : masterOff) p->setEnabled (true);
    clip->removeFromParent();
    if (! ok) { tmp.deleteFile(); return fail ("Couldn't record the instrument."); }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (tmp));
    if (! rd) { tmp.deleteFile(); return fail ("Couldn't read the recording."); }
    juce::AudioBuffer<float> all ((int) juce::jmax (1u, rd->numChannels), (int) rd->lengthInSamples);
    rd->read (&all, 0, (int) rd->lengthInSamples, 0, true, true);
    const double sr = rd->sampleRate;
    rd.reset();
    tmp.deleteFile();
    float peak = all.getMagnitude (0, all.getNumSamples());
    if (peak < 1.0e-4f) return fail ("The instrument made no sound. Load a sound in it first (and check it plays from the keyboard).");
    const float gain = juce::Decibels::decibelsToGain (-1.0f) / peak;   // one level for the whole instrument: soft stays soft

    juce::File root (myInstDir());
    auto inst = root.getChildFile ("Instruments/My Instruments");
    auto wavs = inst.getChildFile (juce::String (name));
    wavs.deleteRecursively();
    wavs.createDirectory();
    juce::String sfz;
    sfz << "// " << name << " - sampled in Roomtone from your instrument (for your own use)\n<control>\ndefault_path=" << name << "/\n"
        << "<global>\nampeg_release=" << juce::String (juce::jlimit (0.05, 3.0, set.tailSeconds * 0.5), 2) << "\n\n";
    juce::FlacAudioFormat flac;
    const int slotLen = (int) (slot * sr), fade = (int) (0.05 * sr);
    for (int l = 0; l < layers; ++l)
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const int s0 = (int) (((l * (double) notes.size()) + (double) i) * slot * sr);
            const int n = juce::jmin (slotLen, all.getNumSamples() - s0);
            if (n <= fade) continue;
            juce::AudioBuffer<float> b (2, n);
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, all, juce::jmin (c, all.getNumChannels() - 1), s0, n);
            b.applyGain (gain);
            b.applyGainRamp (n - fade, fade, 1.0f, 0.0f);
            const auto fn = juce::String (notes[i]).paddedLeft ('0', 3) + "_v" + juce::String (l + 1) + ".flac";
            auto f = wavs.getChildFile (fn);
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            if (! os) return fail ("Couldn't write " + f.getFullPathName().toStdString());
            std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (os.get(), sr, 2, 24, {}, 0));
            if (! w) return fail ("Couldn't write the samples.");
            os.release();
            w->writeFromAudioSampleBuffer (b, 0, n);
            const int lo = i == 0 ? 0 : (notes[i - 1] + notes[i]) / 2 + 1, hi = i + 1 == notes.size() ? 127 : (notes[i] + notes[i + 1]) / 2;
            const int lv = l == 0 ? 1 : (vels[layers - 1][l - 1] + vels[layers - 1][l]) / 2 + 1, hv = l + 1 == layers ? 127 : (vels[layers - 1][l] + vels[layers - 1][l + 1]) / 2;
            sfz << "<region> sample=" << fn << " pitch_keycenter=" << notes[i] << " lokey=" << lo << " hikey=" << hi
                << " lovel=" << lv << " hivel=" << hv << "\n";
        }
    auto sfzFile = inst.getChildFile (juce::String (name) + ".sfz");
    sfzFile.replaceWithText (sfz);

    // its preset: one layer playing it, like Roomtone's own instruments
    auto presets = root.getChildFile ("Presets/My Instruments");
    presets.createDirectory();
    juce::DynamicObject::Ptr p = new juce::DynamicObject(), pr = new juce::DynamicObject(), src = new juce::DynamicObject();
    p->setProperty ("name", juce::String (name));
    p->setProperty ("category", "My Instruments");
    p->setProperty ("author", "Me");
    p->setProperty ("phrase", "keys");
    for (auto [k, v] : std::initializer_list<std::pair<const char*, double>> {
             { "rev.size", 60 }, { "rev.damp", 50 }, { "rev.predelay", 15 }, { "l1.on", 1 }, { "l1.engine", 1 }, { "l1.e1", 0 }, { "l1.e2", 50 },
             { "l1.e3", 50 }, { "l1.e4", 0 }, { "l1.e5", 0 }, { "l1.e6", 100 }, { "l1.e7", 50 }, { "l1.e8", 100 }, { "l1.a.att", 0.001 },
             { "l1.a.dec", 1.0 }, { "l1.a.sus", 100 }, { "l1.a.rel", juce::jlimit (0.05, 3.0, set.tailSeconds * 0.5) }, { "l1.velAmp", layers > 1 ? 40 : 85 },
             { "l1.send1", 0 }, { "l1.voices", 24 }, { "l1.volume", 0 }, { "l1.f.type", 0 }, { "l2.on", 0 }, { "l3.on", 0 }, { "l4.on", 0 }, { "master.volume", 0 } })
        pr->setProperty (k, v);
    p->setProperty ("params", juce::var (pr.get()));
    src->setProperty ("l1", juce::String (name));
    p->setProperty ("sources", juce::var (src.get()));
    auto presetFile = presets.getChildFile (juce::String (name) + ".json");
    presetFile.replaceWithText (juce::JSON::toString (juce::var (p.get())));

    // playable right away
    {
        std::lock_guard<std::mutex> g (BlendaLibrary::get().loading);
        const int existing = BlendaLibrary::get().bank.find (name);
        if (existing < 0) BlendaLibrary::get().bank.loadSfz (sfzFile.getFullPathName().toStdString(), name, "My Instruments");
    }
    addSoundPack (myInstDir(), "My Instruments");
    return presetFile.getFullPathName().toStdString();
}

} // namespace roomtone
