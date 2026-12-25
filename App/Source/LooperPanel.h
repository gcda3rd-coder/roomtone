// The looper: pick a drum groove, a bass line, chords and a melody, and swap them while the song loops.
// Each column is a track ("Looper: Drums" ...) whose loop fills the loop range, so what you build stays in the song.
#pragma once
#include "StudioView.h"

namespace roomtone::ui {

class LooperPanel : public juce::Component, private juce::Timer
{
public:
    explicit LooperPanel (View&);
    ~LooperPanel() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    std::function<void()> onClose;
    static const char* const columns[4];
private:
    void timerCallback() override;
    struct Cell : juce::Component
    {
        Cell (LooperPanel& o, int c, int l) : owner (o), column (c), loop (l) {}
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        LooperPanel& owner;
        int column, loop;   // loop: index into all
    };
    struct Column
    {
        juce::Viewport view;
        juce::Component content;
        juce::OwnedArray<Cell> cells;
        juce::TextButton stop { "Off" };
    };
    void choose (int column, int loop);   // -1 = off
    int columnTrack (int column, bool create);
    juce::Range<double> range();          // the loop range (seconds), set up if there isn't one
    View& view;
    std::vector<LoopEntry> all;
    Column cols[4];
    int active[4] { -1, -1, -1, -1 };
    juce::TextButton play { "Play" }, close { "Close" };
    juce::ComboBox bars;
};

} // namespace roomtone::ui
