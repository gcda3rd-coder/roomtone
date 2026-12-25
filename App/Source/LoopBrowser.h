// The loops browser (right side): pick a category, click to hear a loop, drag it onto a track (or double-click).
#pragma once
#include "StudioView.h"

namespace roomtone::ui {

class LoopBrowser : public juce::Component, private juce::ListBoxModel
{
public:
    explicit LoopBrowser (View&);
    ~LoopBrowser() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    static const LoopEntry* loopFor (const juce::var& dragDescription);   // "loop:<n>" -> the loop
    std::function<void (const LoopEntry&)> addAtPlayhead;
    std::function<void()> openLooper;
private:
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
    void filter();
    void preview (const LoopEntry*);
    View& view;
    std::vector<LoopEntry> all;
    std::vector<int> shown;
    juce::ComboBox category;
    juce::TextEditor search;
    juce::ListBox list { "loops", this };
    juce::Label hint;
    juce::TextButton looper { "Looper" };
    // preview player, beside Roomtone's own playback
    juce::AudioFormatManager formats;
    juce::AudioSourcePlayer player;
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> source;
    int playing = -1;
};

} // namespace roomtone::ui
