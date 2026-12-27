// The loops browser (right side): pick a category, click to hear a loop, drag it onto a track (or double-click).
#pragma once
#include "StudioView.h"
#include <set>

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
    std::function<void (const std::string& kind)> addEffect;   // double-click on an effect: on the selected track
    static std::string effectFor (const juce::var& dragDescription);   // "fx:<kind>" -> the kind
    static std::string soundFor (const juce::var& dragDescription);    // "snd:..." -> a preset path or "vsti:<id>"
    std::function<void (const std::string& sound)> addSound;            // double-click: onto the selected track
private:
    int getNumRows() override { return fxMode ? (int) shownFx.size() : insMode ? (int) shownIns.size() : (int) shown.size(); }
    struct InsRow { bool header = false; juce::String title, sub; std::string what; };   // what: preset path or "vsti:<id>"
    std::vector<InsRow> insAll, shownIns;
    bool insMode = true;
    std::set<juce::String> openSections;   // instrument sections shown open (click a section's name to open / close it)
    void fillInstruments();
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&, bool onStar);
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
    juce::TextButton looper { "Looper" }, loopsTab { "Loops" }, trTab { "Transitions" }, fxTab { "Effects" }, favOnly;
    bool fxMode = false, trMode = false;
    void fillCategories();
    std::vector<int> shownFx;   // into fxKinds(); negative: -1 - index into userFx (your plug-ins); kScanRow: "scan"
    std::vector<Studio::UserPlugin> userFx;
    static constexpr int kScanRow = -1000000;
    void scanPlugins();
    void setMode (bool effects, bool transitions = false);
    // preview player, beside Roomtone's own playback
    juce::AudioFormatManager formats;
    juce::AudioSourcePlayer player;
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> source;
    int playing = -1;
};

} // namespace roomtone::ui
