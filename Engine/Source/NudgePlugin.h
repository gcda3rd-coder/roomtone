// A track's nudge: moves everything the track plays a few milliseconds later or earlier (-100..+100 ms).
// Later is a short delay. Earlier works through delay compensation: the plug-in reports that much delay, so the
// engine holds every other track back by it, and this track (which isn't really delayed) lands earlier.
// Kept in the song as "nudgeMs"; hidden from the effects list.
#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <atomic>
#include <vector>

namespace roomtone {

class NudgePlugin : public tracktion::Plugin
{
public:
    explicit NudgePlugin (tracktion::PluginCreationInfo);
    ~NudgePlugin() override;

    static const char* getPluginName() { return "Roomtune nudge"; }
    static const char* xmlTypeName;
    static constexpr double kMaxMs = 100.0;

    juce::String getName() const override { return "Nudge"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return "Nudge"; }
    juce::String getSelectableDescription() override { return "Track nudge"; }
    bool canBeAddedToClip() override { return false; }
    bool canBeAddedToRack() override { return false; }
    bool canBeMoved() override { return false; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    int getNumOutputChannelsGivenInputs (int n) override { return juce::jmin (n, 2); }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    double getLatencySeconds() override { return juce::jmax (0.0, -ms.load()) / 1000.0; }
    double getTailLength() const override { return juce::jmax (0.0, ms.load()) / 1000.0; }
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

    double nudgeMs() const { return ms.load(); }
    void setNudgeMs (double, juce::UndoManager*);   // message thread

private:
    struct Watch : juce::ValueTree::Listener
    {
        NudgePlugin& o;
        explicit Watch (NudgePlugin& p) : o (p) {}
        void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& id) override
        {
            if (t == o.state && id == juce::Identifier ("nudgeMs")) o.readState();
        }
    } watch { *this };
    void readState();

    std::atomic<double> ms { 0.0 };
    double sr = 48000;
    std::vector<float> ringL, ringR;   // the "later" delay
    int pos = 0, delaySamples = 0;
};

} // namespace roomtone
