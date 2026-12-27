// On-screen keyboard + computer-key playing for the live instrument track.
#pragma once
#include "StudioView.h"
#include <set>

namespace roomtone::ui {

class KeysPanel : public juce::Component, private juce::MidiKeyboardState::Listener
{
public:
    explicit KeysPanel (View&);
    ~KeysPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    // computer keys: A W S E D F T G Y H U J K O L P ; play notes, Z / X change octave. Returns true if it used the key.
    bool keyPressed (const juce::KeyPress&);
    void keysChanged();   // call from keyStateChanged
    void refresh();
    std::function<void()> onClose;
private:
    void handleNoteOn (juce::MidiKeyboardState*, int, int note, float vel) override { view.st.playNote (note, (int) (vel * 127)); }
    void handleNoteOff (juce::MidiKeyboardState*, int, int note, float) override { view.st.playNote (note, 0); }
    View& view;
    juce::MidiKeyboardState state;
    juce::MidiKeyboardComponent keyboard { state, juce::MidiKeyboardComponent::horizontalKeyboard };
    juce::Label title, help;
    juce::TextButton close { "Close" };
    juce::Slider velocity { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::ComboBox repeat, chord;   // note repeat and chords for the instrument being played
    int octave = 4;   // C4 = 60
    std::set<int> held;
};

} // namespace roomtone::ui
