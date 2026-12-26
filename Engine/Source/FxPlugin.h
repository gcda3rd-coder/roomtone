// Roomtone's track effects as one Tracktion plug-in type. Each effect kind has a table of parameters; values live
// in the song (with undo) and reach the audio thread through atomics, read once per block.
#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include "FxKinds.h"
#include <atomic>

namespace roomtone {

void setFxSongKey (int root, bool minor);   // AutoPitch follows the song's key

class FxPlugin : public tracktion::Plugin
{
public:
    explicit FxPlugin (tracktion::PluginCreationInfo);
    ~FxPlugin() override;

    static const char* getPluginName() { return "Roomtone effect"; }
    static const char* xmlTypeName;

    juce::String getName() const override;
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return getName(); }
    juce::String getSelectableDescription() override { return getName(); }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    int getNumOutputChannelsGivenInputs (int n) override { return juce::jmin (n, 2); }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    void getChannelNames (juce::StringArray* ins, juce::StringArray* outs) override;   // Space maker: + the sidechain
    bool canSidechain() override { return kindPtr && kindPtr->id == "space"; }
    void applyToBuffer (const tracktion::PluginRenderContext&) override;
    double getLatencySeconds() override;
    double getTailLength() const override;

    const FxKind& kind() const { return *kindPtr; }
    double param (const std::string& id) const;
    void setParam (const std::string& id, double v, juce::UndoManager*);
    double meterDb (int band) const;
    juce::AudioProcessor* hostedProcessor();   // Lyricore (full suite): its whole edition, for its screen
    void flushPluginStateToValueTree() override;   // gain reduction (or level change) per band, for the display

    struct Processor;   // the DSP, per kind
    bool isUserPlugin() const { return kindPtr && kindPtr->id == "plugin"; }
    juce::String missingPlugin() const { return missing; }   // not installed here / still opening
private:
    void openUserPlugin();
    juce::String missing;
    std::shared_ptr<int> alive_ = std::make_shared<int> (0);
    void readState();
    struct Watch : juce::ValueTree::Listener
    {
        explicit Watch (FxPlugin& o) : owner (o) {}
        void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) override { if (t == owner.state) owner.readState(); }
        FxPlugin& owner;
    } watch { *this };

    const FxKind* kindPtr = nullptr;
    std::vector<std::atomic<double>> values;
    std::unique_ptr<Processor> proc;
    double sr = 48000;
    int seenVersion = -1;   // audio thread
};

} // namespace roomtone
