#include "BlendaPlugin.h"
#include <thread>

namespace roomtone {

namespace te = tracktion;
using namespace blenda::engine;

const char* BlendaPlugin::xmlTypeName = "roomtoneBlenda";

BlendaLibrary& BlendaLibrary::get()
{
    static BlendaLibrary lib;
    return lib;
}

bool BlendaLibrary::setFolder (const std::string& d)
{
    if (d == dir && found > 0) return true;
    if (! juce::File (d).isDirectory()) return false;
    const int n = bank.scanLibrary (d);
    if (n > 0) { dir = d; found = n; }
    return n > 0;
}

BlendaPlugin::BlendaPlugin (te::PluginCreationInfo info) : Plugin (info)
{
    synth.setSampleBank (&BlendaLibrary::get().bank);
    applyFromState();
    state.addListener (&watch);
}

BlendaPlugin::~BlendaPlugin()
{
    state.removeListener (&watch);
    notifyListenersOfDeletion();
}

void BlendaPlugin::applyFromState()
{
    const auto json = state[jsonId].toString();
    if (json == appliedJson) return;
    Preset p;
    if (json.isNotEmpty() && ! p.parse (json.toStdString()))
        return;
    // keep the audio thread out while the sound changes (it plays silence for those few ms)
    swapping = true;
    if (prepared) std::this_thread::sleep_for (std::chrono::milliseconds (25));
    {
        std::lock_guard<std::mutex> l (BlendaLibrary::get().loading);
        synth.stopAllVoices();
        if (json.isNotEmpty())
            p.apply (synth, &BlendaLibrary::get().bank, nullptr, true);
        else
            Preset().apply (synth, &BlendaLibrary::get().bank, nullptr, true);   // the default sound
    }
    appliedJson = json;
    swapping = false;
}

bool BlendaPlugin::loadPresetFile (const std::string& path, juce::UndoManager* um, std::string* error)
{
    Preset p;
    if (! p.load (path, error))
        return false;
    // store the full sound in the song; the listener applies it
    state.setProperty (nameId, juce::String (p.name.empty() ? juce::File (path).getFileNameWithoutExtension().toStdString() : p.name), um);
    state.setProperty (jsonId, juce::String (p.toJson()), um);
    return true;
}

void BlendaPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sr = info.sampleRate;
    maxBlock = juce::jmax (64, info.blockSizeSamples);
    swapping = true;
    synth.prepare (sr, maxBlock);
    events.reserve (512);
    prepared = true;
    swapping = false;
}

void BlendaPlugin::reset()
{
    if (! swapping) synth.stopAllVoices();
}

void BlendaPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;
    auto& buf = *fc.destBuffer;
    buf.clear (fc.bufferStartSample, fc.bufferNumSamples);
    if (swapping.load() || ! prepared.load())
        return;
    if (fc.bufferForMidiMessages != nullptr && fc.bufferForMidiMessages->isAllNotesOff)
        synth.stopAllVoices();

    events.clear();
    if (fc.bufferForMidiMessages != nullptr)
        for (auto& m : *fc.bufferForMidiMessages)
        {
            // as Tracktion's own synth does: the time stamp is from the buffer's start, in seconds
            const int pos = juce::jlimit (fc.bufferStartSample, fc.bufferStartSample + fc.bufferNumSamples - 1,
                                          juce::roundToInt (m.getTimeStamp() * sr)) - fc.bufferStartSample;
            const auto* raw = m.getRawData();
            const int size = m.getRawDataSize();
            if (size < 1 || raw[0] < 0x80 || raw[0] >= 0xf0) continue;
            if (events.size() < events.capacity())
                events.push_back ({ pos, raw[0], size > 1 ? raw[1] : (uint8_t) 0, size > 2 ? raw[2] : (uint8_t) 0 });
        }
    std::stable_sort (events.begin(), events.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });

    float* L = buf.getWritePointer (0, fc.bufferStartSample);
    float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1, fc.bufferStartSample) : nullptr;
    const double bpm = edit.tempoSequence.getTempos()[0]->getBpm();
    const double ppq = edit.tempoSequence.toBeats (fc.editTime.getStart()).inBeats();
    if (R)
        synth.process (L, R, fc.bufferNumSamples, events.data(), (int) events.size(), bpm, ppq, fc.isPlaying);
    else
    {
        std::vector<float> tmp ((size_t) fc.bufferNumSamples);
        synth.process (L, tmp.data(), fc.bufferNumSamples, events.data(), (int) events.size(), bpm, ppq, fc.isPlaying);
        for (int i = 0; i < fc.bufferNumSamples; ++i) L[i] = 0.5f * (L[i] + tmp[(size_t) i]);
    }
}

} // namespace roomtone
