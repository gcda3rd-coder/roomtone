#include "Studio.h"
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;
using namespace std::literals;

namespace roomtone {

struct Studio::Impl
{
    te::Engine engine { "Roomtone", nullptr, nullptr };
    std::unique_ptr<te::Edit> edit;
    juce::File file;

    te::AudioTrack* track (int i) const
    {
        auto tracks = te::getAudioTracks (*edit);
        return juce::isPositiveAndBelow (i, tracks.size()) ? tracks[i] : nullptr;
    }
};

Studio::Studio() : impl (std::make_unique<Impl>()) {}
Studio::~Studio()
{
    if (impl->edit)
        impl->edit->getTransport().stop (false, true);
    impl->edit.reset();
}

void Studio::newProject (const std::string& path)
{
    impl->file = juce::File (path);
    impl->edit = te::createEmptyEdit (impl->engine, impl->file);
    for (auto* t : te::getAudioTracks (*impl->edit))   // a new song starts with no tracks; the user adds them
        impl->edit->deleteTrack (t);
}

bool Studio::openProject (const std::string& path)
{
    impl->file = juce::File (path);
    if (! impl->file.existsAsFile())
        return false;
    impl->edit = te::loadEditFromFile (impl->engine, impl->file);
    return impl->edit != nullptr;
}

bool Studio::save()
{
    if (! impl->edit)
        return false;
    te::EditFileOperations (*impl->edit).save (true, true, false);
    return impl->file.existsAsFile();
}

void Studio::setTempo (double bpm)
{
    impl->edit->tempoSequence.getTempos()[0]->setBpm (bpm);
}

double Studio::tempo() const
{
    return impl->edit->tempoSequence.getTempos()[0]->getBpm();
}

void Studio::setKey (int root, bool minor)
{
    auto& p = *impl->edit->pitchSequence.getPitch (0);
    p.setPitch (60 + (root % 12));
    p.setScaleID (minor ? te::Scale::minor : te::Scale::major);
}

void Studio::setTimeSignature (int num, int den)
{
    impl->edit->tempoSequence.getTimeSigs()[0]->setStringTimeSig (juce::String (num) + "/" + juce::String (den));
}

int Studio::addAudioTrack (const std::string& name)
{
    auto n = te::getAudioTracks (*impl->edit).size();
    impl->edit->ensureNumberOfAudioTracks (n + 1);
    auto* t = impl->track (n);
    t->setName (name);
    return n;
}

int Studio::addInstrumentTrack (const std::string& name)
{
    auto i = addAudioTrack (name);
    auto* t = impl->track (i);
    if (auto synth = dynamic_cast<te::FourOscPlugin*> (impl->edit->getPluginCache()
                         .createNewPlugin (te::FourOscPlugin::xmlTypeName, {}).get()))
        t->pluginList.insertPlugin (*synth, 0, nullptr);
    return i;
}

bool Studio::addAudioRegion (int ti, const std::string& wav, double start)
{
    auto* t = impl->track (ti);
    juce::File f (wav);
    if (! t || ! f.existsAsFile())
        return false;
    te::AudioFile af (impl->engine, f);
    if (! af.isValid())
        return false;
    auto clip = t->insertWaveClip (f.getFileNameWithoutExtension(), f,
                                   { { te::TimePosition::fromSeconds (start),
                                       te::TimePosition::fromSeconds (start + af.getLength()) }, {} }, false);
    return clip != nullptr;
}

bool Studio::addMidiRegion (int ti, double startBeat, double lenBeats, const std::vector<Note>& notes)
{
    auto* t = impl->track (ti);
    if (! t)
        return false;
    auto& ts = impl->edit->tempoSequence;
    auto range = te::TimeRange (ts.toTime (te::BeatPosition::fromBeats (startBeat)),
                                ts.toTime (te::BeatPosition::fromBeats (startBeat + lenBeats)));
    auto clip = t->insertMIDIClip (range, nullptr);
    if (! clip)
        return false;
    auto& seq = clip->getSequence();
    for (auto& n : notes)
        seq.addNote (n.pitch, te::BeatPosition::fromBeats (n.startBeat), te::BeatDuration::fromBeats (n.lengthBeats),
                     n.velocity, 0, nullptr);
    return true;
}

void Studio::setTrackVolumeDb (int ti, float db)
{
    if (auto* t = impl->track (ti))
        if (auto vp = t->getVolumePlugin())
            vp->setVolumeDb (db);
}

void Studio::setTrackPan (int ti, float pan)
{
    if (auto* t = impl->track (ti))
        if (auto vp = t->getVolumePlugin())
            vp->setPan (pan);
}

void Studio::setTrackMute (int ti, bool m)
{
    if (auto* t = impl->track (ti))
        t->setMute (m);
}

int Studio::numTracks() const { return te::getAudioTracks (*impl->edit).size(); }

double Studio::lengthSeconds() const { return impl->edit->getLength().inSeconds(); }

bool Studio::renderTo (const std::string& wav)
{
    juce::File out (wav);
    out.deleteFile();
    return te::Renderer::renderToFile (*impl->edit, out, false) && out.existsAsFile();
}

} // namespace roomtone
