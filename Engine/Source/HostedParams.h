// The parameters of a processor Roomtone hosts inside one of its own plug-ins (Blenda's full edition, Lyricore's
// full suite, a VST3 effect) as Tracktion parameters, so they can be automated: drawn on a lane, played back, and
// recorded while you turn the plug-in's own knobs (in its window) with automation writing on.
#pragma once
#include <tracktion_engine/tracktion_engine.h>

namespace roomtone {

class HostedParam : public tracktion::AutomatableParameter,
                    private juce::AudioProcessorParameter::Listener,
                    private juce::AsyncUpdater
{
public:
    HostedParam (const juce::String& id, const juce::String& name, tracktion::AutomatableEditItem& owner,
                 juce::AudioProcessorParameter& p);
    ~HostedParam() override;

    void parameterChanged (float newValue, bool byAutomation) override;   // Roomtone/automation -> the processor
    juce::String valueToString (float v) override { return param.load() ? param.load()->getText (v, 24) : juce::String (v, 2); }
    float stringToValue (const juce::String& s) override { return param.load() ? param.load()->getValueForText (s) : s.getFloatValue(); }
    juce::String getCurrentValueAsString() override { return param.load() ? param.load()->getCurrentValueAsText() : juce::String(); }
    juce::String getLabel() override { return param.load() ? param.load()->getLabel() : juce::String(); }
    std::optional<float> getDefaultValue() const override { if (param.load()) return param.load()->getDefaultValue(); return {}; }
    bool isDiscrete() const override { return param.load() && (param.load()->isDiscrete() || param.load()->isBoolean()); }
    int getNumberOfStates() const override { return isDiscrete() ? juce::jmax (2, param.load()->getNumSteps()) : 0; }
    void detach();   // the processor is going away

private:
    // the processor -> Roomtone (its own window's knobs), on the message thread
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool starting) override;
    void handleAsyncUpdate() override;

    std::atomic<juce::AudioProcessorParameter*> param;
    std::atomic<float> pending { -1.f };
    std::atomic<int> gestureStarts { 0 }, gestureEnds { 0 };
    bool inGesture = false;
};

// A HostedParam for each automatable parameter of `proc` (ids "h<prefix><parameter id>"), for the owner to add
std::vector<tracktion::AutomatableParameter::Ptr> makeHostedParams (tracktion::AutomatableEditItem& owner, juce::AudioProcessor& proc,
                                                                     const juce::String& prefix = {});
// Before `proc` is deleted: its HostedParams let go of it (and are removed from the owner)
void removeHostedParams (tracktion::AutomatableEditItem& owner, const juce::String& prefix = {});

} // namespace roomtone
