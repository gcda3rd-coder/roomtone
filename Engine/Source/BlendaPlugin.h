// Blenda (the 4-layer synth / sample instrument) as a Tracktion instrument. The track keeps the whole sound
// (the preset's JSON) in the song, so a song plays the same sound even if the preset file changes.
#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include "blenda/engine/Preset.h"
#include "blenda/engine/SampleBank.h"
#include "blenda/engine/Synth.h"
#include <atomic>
#include <mutex>

namespace roomtone {

// one sample library for the whole app (instruments load the first time a sound needs them)
struct BlendaLibrary
{
    static BlendaLibrary& get();
    bool setFolder (const std::string& dir);   // scans <dir>/<Category>/*.sfz; true if anything was found
    std::string folder() const { return dir; }
    int instruments() const { return found; }
    blenda::engine::SampleBank bank;
    std::mutex loading;   // presets load one at a time
private:
    std::string dir;
    int found = 0;
};

class BlendaPlugin : public tracktion::Plugin
{
public:
    explicit BlendaPlugin (tracktion::PluginCreationInfo);
    ~BlendaPlugin() override;

    static const char* getPluginName() { return "Blenda"; }
    static const char* xmlTypeName;

    juce::String getName() const override { return "Blenda"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return "Blenda"; }
    juce::String getSelectableDescription() override { return "Blenda instrument"; }
    bool takesMidiInput() override { return true; }
    bool takesAudioInput() override { return false; }
    bool isSynth() override { return true; }
    bool producesAudioWhenNoAudioInput() override { return true; }
    int getNumOutputChannelsGivenInputs (int) override { return 2; }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override { return 3.0; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

    // message thread
    bool loadPresetFile (const std::string& path, juce::UndoManager*, std::string* error = nullptr);
    juce::String soundName() const { return state[nameId].toString(); }
    float peak() const { return synth.outputPeak(); }

private:
    void applyFromState();
    static inline const juce::Identifier jsonId { "blendaPreset" }, nameId { "blendaName" };
    blenda::engine::Synth synth;
    std::atomic<bool> swapping { false }, prepared { false };
    std::vector<blenda::engine::MidiEvent> events;
    double sr = 48000;
    int maxBlock = 512;
    struct Watch : juce::ValueTree::Listener
    {
        explicit Watch (BlendaPlugin& o) : owner (o) {}
        void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& id) override
        {
            if (t == owner.state && id == jsonId) owner.applyFromState();   // undo/redo of a sound change
        }
        BlendaPlugin& owner;
    } watch { *this };
    juce::String appliedJson;
};

} // namespace roomtone
