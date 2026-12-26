// A track's effects: the chain on the left (EQ first, then added effects), the selected one's editor on the right.
#pragma once
#include "EqPanel.h"

namespace roomtone::ui {

// the band strip for multiband effects: bands across the spectrum, draggable split points, per-band meters
class BandStrip : public juce::Component, private juce::Timer
{
public:
    BandStrip (View&, int track, int effect);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    int selected = 0;
    std::function<void()> selectionChanged;
private:
    void timerCallback() override { repaint(); }
    float fToX (double f) const { return (float) (std::log (f / 20.0) / std::log (1000.0) * getWidth()); }
    double xToF (float x) const { return juce::jlimit (30.0, 18000.0, 20.0 * std::pow (1000.0, x / juce::jmax (1, getWidth()))); }
    int bands() const;
    std::vector<double> splits() const;   // sorted
    View& view;
    int track, effect;
    int draggingSplit = -1;
};

class EffectEditor : public juce::Component
{
public:
    EffectEditor (View&, int track, int effect);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    struct Control
    {
        FxParam spec;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::TextButton> button;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<juce::Label> label;
    };
    void build();
    std::string idFor (const FxParam&) const;
    View& view;
    int track, effect;
    const FxKind* kind = nullptr;
    std::unique_ptr<BandStrip> strip;
    std::vector<std::unique_ptr<Control>> bandControls, globalControls;
    juce::Label bandTitle, globalTitle;
    bool updating = false;
};

class FxPanel : public juce::Component, public juce::DragAndDropTarget
{
public:
    FxPanel (View&, int track);
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    void paintOverChildren (juce::Graphics&) override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    int track;
    std::function<void()> onClose;
    void select (int item);   // 0 = EQ, 1.. = effect index + 1
private:
    void rebuildList();
    int slotAt (int y) const;   // where a dropped effect goes in the chain (0 = first effect)
    int dropSlot = -1;
    void showAddMenu();
    std::unique_ptr<juce::FileChooser> chooser;
    View& view;
    int selectedItem = 0;
    juce::Label title;
    juce::TextButton close { "Close" }, add { "+ Add effect" };
    juce::OwnedArray<juce::Component> rows;
    std::unique_ptr<juce::Component> editor;
    int lastCount = -1;
};

} // namespace roomtone::ui
