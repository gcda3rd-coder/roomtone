// The pads screen: 16 big pads (4 banks), one-tap sampling from the mic or the song, chop, and the selected
// pad's sound (trim on its waveform, pitch, level, pan, fades, reverse, how it plays).
#pragma once
#include "StudioView.h"
#include <set>

namespace roomtone::ui {

class PadsPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer, private juce::KeyListener
{
public:
    PadsPanel (View&, int track);
    ~PadsPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    int track;
    std::function<void()> onClose;

private:
    struct Pad : juce::Component
    {
        Pad (PadsPanel& o, int i) : owner (o), slot (i) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        int index() const { return owner.bank * 16 + slot; }
        PadsPanel& owner;
        int slot;   // 0..15 in the bank
        bool down = false;
        float flash = 0;
    };
    struct Wave : juce::Component
    {
        explicit Wave (PadsPanel& o) : owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        PadsPanel& owner;
        int dragging = 0;   // 1 start, 2 end
    };
    void timerCallback() override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    bool keyStateChanged (bool, juce::Component*) override;
    void hit (int pad, float velocity);
    void release (int pad);
    void select (int pad, const juce::ModifierKeys& mods = {});
    void setBank (int b);
    void edit (std::function<void (PadSettings&)> change, bool newStep = true);
    void padMenu (int pad);
    void chooseFile (int pad);
    void sample();

    View& view;
    int bank = 0, selected = 0;
    std::set<int> chosen;   // the pads a change goes to: the selected one, plus any picked with Ctrl / Shift (several at once)
    juce::OwnedArray<Pad> pads;
    juce::TextButton banks[4] { juce::TextButton ("A"), juce::TextButton ("B"), juce::TextButton ("C"), juce::TextButton ("D") };
    juce::TextButton sampleBtn { "Sample" }, resample { "Resample song" }, loadBtn { "Load sound..." }, chop { "Chop..." },
                     close { "Close" }, reverse { "Reverse" }, warp { "Warp" }, poly { "Poly" };
    juce::ComboBox input, mode, choke;
    juce::Label title, padName, hint;
    juce::Slider pitch, volume, pan, fadeIn, fadeOut;
    juce::Label pitchL, volumeL, panL, fadeInL, fadeOutL, keyLabel;
    void showKey();
    Wave wave { *this };
    juce::Rectangle<int> meter;
    std::unique_ptr<juce::FileChooser> chooser;
    std::set<int> keysDown;
    bool updating = false;
};

} // namespace roomtone::ui
