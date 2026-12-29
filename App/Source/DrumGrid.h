// The drum machine: a step grid over one MIDI region on a drum track (rows = drums, columns = steps).
#pragma once
#include "StudioView.h"

namespace roomtone::ui {

class DrumSteps : public juce::Component
{
public:
    DrumSteps (View&, uint64_t region);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    static constexpr int rowH = 26, nameW = 110, stepW = 30;
    int stepsPerBeat = 4;
    int widthNeeded() const;
    struct Drum { int note; std::string name; };
    const std::vector<Drum>& drums() const { return rows; }   // a drum kit's drums, or a pad track's pads
    std::vector<Drum> rows;
private:
    double regionBeats() const;
    int find (int note, double beat) const;   // the note at that step, or -1
    bool cell (juce::Point<float>, int& row, int& step) const;
    void toggle (int row, int step, int velocity);
    View& view;
    uint64_t region;
    bool painting = false, paintOn = true;
    int lastRow = -1, lastStep = -1;
};

class DrumPanel : public juce::Component
{
public:
    DrumPanel (View&, uint64_t region);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick() { steps.repaint(); }
    void refresh();
    uint64_t region;
    std::function<void()> onClose;
    static std::vector<Note> starterBeat (int bars, int beatsPerBar);   // kick, snare, hats
private:
    View& view;
    DrumSteps steps;
    juce::Viewport scroller;
    juce::Label title;
    juce::TextButton close { "Close" }, clear { "Clear" };
    juce::ComboBox resolution, swing;
    int trackOfRegion() const;
};

} // namespace roomtone::ui
