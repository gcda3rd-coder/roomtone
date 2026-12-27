// The optional guided tour: a spotlight on each part of the studio with a short tip. Offered once on the first
// start (skip any time), and again from Menu > Tutorial.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <vector>

namespace roomtone::ui {

class Tour : public juce::Component
{
public:
    struct Step { std::function<juce::Component*()> target; juce::String title, text; };   // target nullptr = middle of the screen
    Tour (juce::Component& over, std::vector<Step>);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override {}   // the studio underneath waits
    std::function<void()> onFinished;
private:
    void show (int i);
    juce::Rectangle<int> spot() const;
    juce::Rectangle<int> bubble() const;
    juce::Component& owner;
    std::vector<Step> steps;
    int at = 0;
    juce::TextButton next { "Next" }, back { "Back" }, skip { "Skip tour" };
};

} // namespace roomtone::ui
