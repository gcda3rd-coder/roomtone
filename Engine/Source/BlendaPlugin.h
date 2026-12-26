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

// where the hits are in a mono signal (sample positions; the first is 0; at most 16)
std::vector<int> findAudioHits (const std::vector<float>& mono, double sampleRate);

// one sample library for the whole app (instruments load the first time a sound needs them)
struct BlendaLibrary
{
    static BlendaLibrary& get();
    bool setFolder (const std::string& dir);   // scans <dir>/<Category>/*.sfz; true if anything was found
    // another library beside the main one (Roomtone Sounds); call before anything plays. True if anything was found
    bool addFolder (const std::string& dir);
    std::vector<std::string> extraFolders() const { return extras; }
    std::string folder() const { return dir; }
    int instruments() const { return found; }
    blenda::engine::SampleBank bank;
    std::mutex loading;   // presets load one at a time
private:
    std::string dir;
    int found = 0;
    std::vector<std::string> extras;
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

    // the sampler: Blenda's sample engine playing one audio file, across the keys (chromatic) or chopped into
    // slices on the keys from C2 up (the drum pads)
    enum SamplerMode { chromatic = 0, autoSlices = 1, equalSlices = 2 };
    bool setSampler (const std::string& audioPath, int mode, juce::UndoManager*);
    bool setSamplerMode (int mode, juce::UndoManager* um) { if (! isSampler()) return false; state.setProperty (modeId, mode, um); return true; }
    bool isSampler() const { return state[fileId].toString().isNotEmpty(); }
    juce::String samplerFile() const { return state[fileId].toString(); }
    int samplerMode() const { return (int) state[modeId]; }
    std::vector<double> sliceStarts() const { return slices; }   // seconds into the file
    double samplerLength() const { return sampleSeconds; }
    static constexpr int kFirstSliceNote = 36;
    float peak() const { return synth.outputPeak(); }

private:
    void applyFromState();
    static inline const juce::Identifier jsonId { "blendaPreset" }, nameId { "blendaName" },
                                         fileId { "samplerFile" }, modeId { "samplerMode" };
    void applySampler();
    std::unique_ptr<blenda::engine::SampleBank> ownBank;   // the sampler's own sound (only this plug-in reads it)
    std::vector<double> slices;
    double sampleSeconds = 0;
    juce::String appliedSampler;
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
            if (t == owner.state && (id == fileId || id == modeId)) owner.applySampler();
        }
        BlendaPlugin& owner;
    } watch { *this };
    juce::String appliedJson;
};

} // namespace roomtone
