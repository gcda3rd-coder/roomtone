// The piano roll: edit the notes of one MIDI region (bottom panel).
#pragma once
#include "StudioView.h"

namespace roomtone::ui {

class NoteGrid : public juce::Component
{
public:
    NoteGrid (View&, uint64_t region);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    static constexpr int rowH = 14, lowNote = 21, highNote = 108;
    int heightNeeded() const { return (highNote - lowNote + 1) * rowH; }
    double grid = 0.25;          // beats
    double noteLength = 1.0;     // beats, for new notes (follows the last note you drew or resized)
    int selected = -1;
    std::function<void()> changed;
    float beatToX (double b) const { return (float) (b * pxPerBeat); }
    double xToBeat (float x) const { return x / pxPerBeat; }
    int yToPitch (float y) const { return highNote - (int) (y / rowH); }
    float pitchToY (int p) const { return (float) ((highNote - p) * rowH); }
    double pxPerBeat = 60;
    double regionBeats() const;
private:
    enum class Drag { none, move, resize, velocity };
    int noteAt (juce::Point<float>, bool& onRightEdge) const;
    double snap (double b) const { return std::round (b / grid) * grid; }
    View& view;
    uint64_t region;
    std::vector<Note> notes;
    Drag drag = Drag::none;
    Note original {};
    Note preview {};
    double grabBeat = 0;
    int grabPitch = 0;
};

class Keyboard : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
};

class VelocityLane : public juce::Component
{
public:
    VelocityLane (View& v, uint64_t r, NoteGrid& g) : view (v), region (r), grid (g) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { if (view.changed) view.changed(); }
    int scrollX = 0;
private:
    View& view;
    uint64_t region;
    NoteGrid& grid;
};

struct RollViewport : juce::Viewport
{
    std::function<void()> moved;
    void visibleAreaChanged (const juce::Rectangle<int>&) override { if (moved) moved(); }
};

class PianoRoll : public juce::Component
{
public:
    PianoRoll (View&, uint64_t region);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void tick() { grid.repaint(); }
    uint64_t region;
    std::function<void()> onClose;
private:
    View& view;
    NoteGrid grid;
    Keyboard keys;
    RollViewport scroller;
    juce::Component content;
    VelocityLane velocity;
    juce::Label title;
    juce::TextButton close { "Close" }, quantize { "Quantize" }, zoomIn { "+" }, zoomOut { "-" };
    juce::ComboBox gridBox;
};

} // namespace roomtone::ui
