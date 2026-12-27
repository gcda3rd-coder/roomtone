// The sampler: the sample with its slices, how it's played (across the keys or as slices on pads), 16 pads.
#pragma once
#include "StudioView.h"

namespace roomtone::ui {

class SamplerPanel : public juce::Component, private juce::Timer
{
public:
    SamplerPanel (View&, int track);
    ~SamplerPanel() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    int track;
    std::function<void()> onClose;
    std::function<void()> onLoad;   // choose another sample
private:
    void timerCallback() override;
    struct Pad : juce::Component
    {
        Pad (SamplerPanel& o, int i) : owner (o), index (i) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        SamplerPanel& owner;
        int index;
        bool down = false;
    };
    int padNote (int pad) const;
    View& view;
    Studio::SamplerInfo info;
    juce::Label title;
    juce::ComboBox mode;
    juce::Slider tune { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };   // semitones
    juce::Label tuneLabel, keyLabel;   // "+2 st", "A3 -> B3"
    void showKey();
    juce::TextButton close { "Close" }, load { "Load sample..." };
    juce::OwnedArray<Pad> pads;
    juce::Rectangle<int> waveArea;
    int lit = -1;
    double litUntil = 0;
};

} // namespace roomtone::ui
