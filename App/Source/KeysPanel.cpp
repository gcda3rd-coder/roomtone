#include "KeysPanel.h"

namespace roomtone::ui {

static const char* kKeys = "awsedftgyhujkolp;";   // C C# D Eb E F F# G Ab A Bb B C C# D Eb E

KeysPanel::KeysPanel (View& v) : view (v)
{
    state.addListener (this);
    keyboard.setAvailableRange (24, 108);
    keyboard.setLowestVisibleKey (36);
    keyboard.setKeyWidth (26);
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, col::accent);
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, col::accent.withAlpha (0.3f));
    keyboard.setWantsKeyboardFocus (false);   // the studio window handles the computer keys
    addAndMakeVisible (keyboard);
    title.setFont (font (15, true));
    title.setColour (juce::Label::textColourId, col::accent.brighter (0.2f));
    addAndMakeVisible (title);
    help.setFont (font (12));
    help.setColour (juce::Label::textColourId, col::dim);
    addAndMakeVisible (help);
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (close);
    velocity.setRange (1, 127, 1);
    velocity.setValue (100);
    velocity.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 20);
    velocity.onValueChange = [this] { keyboard.setVelocity ((float) velocity.getValue() / 127.0f, false); };
    keyboard.setVelocity (100 / 127.0f, false);
    addAndMakeVisible (velocity);
    refresh();
}

KeysPanel::~KeysPanel()
{
    state.allNotesOff (1);
    state.removeListener (this);
}

void KeysPanel::refresh()
{
    const int t = view.st.liveTrack();
    title.setText (t >= 0 ? "Keyboard  -  playing " + juce::String (view.st.trackInfo (t).name)
                          : "Keyboard  -  select an instrument track to play it", juce::dontSendNotification);
    help.setText ("Computer keys A W S E D F T G Y H U J K O L P ;  play notes  -  Z / X octave down / up (now C"
                  + juce::String (octave) + ")  -  a MIDI keyboard plays the selected instrument too. Press R on the track to record what you play.",
                  juce::dontSendNotification);
}

void KeysPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
    g.setColour (col::dim);
    g.setFont (font (12));
    g.drawText ("Velocity", velocity.getX() - 60, velocity.getY(), 56, velocity.getHeight(), juce::Justification::centredRight);
}

void KeysPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    auto head = r.removeFromTop (28);
    close.setBounds (head.removeFromRight (70)); head.removeFromRight (10);
    velocity.setBounds (head.removeFromRight (170)); head.removeFromRight (64);
    title.setBounds (head);
    help.setBounds (r.removeFromBottom (20));
    keyboard.setBounds (r.reduced (0, 4));
}

bool KeysPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
    const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (c == 'z' || c == 'x')
    {
        for (int n : held) state.noteOff (1, n, 0);
        held.clear();
        octave = juce::jlimit (1, 7, octave + (c == 'x' ? 1 : -1));
        keyboard.setLowestVisibleKey (juce::jlimit (24, 84, (octave + 1) * 12 - 12));
        refresh();
        return true;
    }
    return juce::String (kKeys).containsChar (c);
}

void KeysPanel::keysChanged()
{
    const juce::String keys (kKeys);
    for (int i = 0; i < keys.length(); ++i)
    {
        const int note = (octave + 1) * 12 + i;
        const bool down = juce::KeyPress::isKeyCurrentlyDown (keys[i]) || juce::KeyPress::isKeyCurrentlyDown (juce::CharacterFunctions::toUpperCase (keys[i]));
        if (down && ! held.count (note)) { held.insert (note); state.noteOn (1, note, (float) velocity.getValue() / 127.0f); }
        else if (! down && held.count (note)) { held.erase (note); state.noteOff (1, note, 0); }
    }
}

} // namespace roomtone::ui
