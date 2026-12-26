// The sound editor for an instrument track: the sound's four layers (engine and oscillators or engine controls,
// filter, envelopes, LFO, output, effects), its 8 macros, and the morph wheel that adds character on top.
#pragma once
#include "StudioView.h"

namespace roomtone::ui {

// the wheel: drag the dot away from the centre toward a character (Bright, Wide, Space, Warm, Grit, Motion);
// double-click to go back to the centre (the sound as it is)
class MorphWheel : public juce::Component
{
public:
    MorphWheel();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void setPosition (juce::Point<float> p) { pos = p; repaint(); }
    juce::Point<float> position() const { return pos; }
    std::function<void()> onDragStart;
    std::function<void (juce::Point<float>)> onMove;
private:
    juce::Point<float> toWheel (juce::Point<float> local) const;
    juce::Point<float> pos;
    juce::Rectangle<float> circle() const;
};

class SoundPanel : public juce::Component
{
public:
    SoundPanel (View&, int track);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();   // values from the song (after undo, a new sound...)
    int track;
    std::function<void()> onClose;
private:
    struct Section { juce::String title; juce::Array<juce::Component*> items; juce::Rectangle<int> area; };
    void rebuild();
    void addKnob (Section&, const std::string& id, const juce::String& label = {});
    void addChoice (Section&, const std::string& id, const juce::String& label = {});
    std::string lid (const char* p) const { return "l" + std::to_string (layer + 1) + "." + p; }
    View& view;
    int layer = 0;
    juce::Label title;
    juce::TextButton close { "Close" }, change { "Change sound..." }, reset { "Reset edits" }, full { "Full Blenda" };
    juce::OwnedArray<juce::TextButton> layerTabs;
    juce::ToggleButton layerOn { "Layer on" };
    juce::ComboBox source;
    std::vector<std::string> sourceNames;
    juce::OwnedArray<juce::Component> owned;
    std::vector<Section> sections;
    MorphWheel wheel;
    juce::Label wheelLabel;
    struct Bound { juce::Component* c; std::string id; };
    std::vector<Bound> bound;
};

} // namespace roomtone::ui
