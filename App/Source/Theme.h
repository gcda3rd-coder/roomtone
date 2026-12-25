// Roomtone's own look: dark studio, violet accent.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace roomtone::ui {

namespace col {
    const juce::Colour bg       { 0xff121318 };
    const juce::Colour panel    { 0xff1b1d24 };
    const juce::Colour panel2   { 0xff23262f };
    const juce::Colour line     { 0xff2e313c };
    const juce::Colour text     { 0xffe7e8ef };
    const juce::Colour dim      { 0xff9094a3 };
    const juce::Colour accent   { 0xff8a7cf0 };
    const juce::Colour record   { 0xffe8536a };
    const juce::Colour play     { 0xff5fd08a };
    const juce::Colour mute     { 0xfff2b84b };
    const juce::Colour solo     { 0xff4fc3c9 };
    const juce::Colour playhead { 0xffffffff };
}

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

struct LookAndFeel : juce::LookAndFeel_V4
{
    LookAndFeel()
    {
        setColourScheme ({ col::bg, col::panel, col::panel2, col::line, col::text, col::accent, juce::Colours::white,
                           col::panel2, col::text });
        setColour (juce::TextButton::buttonColourId, col::panel2);
        setColour (juce::TextButton::buttonOnColourId, col::accent);
        setColour (juce::TextButton::textColourOffId, col::text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ComboBox::backgroundColourId, col::panel2);
        setColour (juce::ComboBox::outlineColourId, col::line);
        setColour (juce::Slider::thumbColourId, col::text);
        setColour (juce::Slider::trackColourId, col::accent);
        setColour (juce::Slider::backgroundColourId, col::line);
        setColour (juce::Slider::rotarySliderFillColourId, col::accent);
        setColour (juce::Slider::rotarySliderOutlineColourId, col::line);
        setColour (juce::Label::textColourId, col::text);
        setColour (juce::PopupMenu::backgroundColourId, col::panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.6f));
        setColour (juce::ScrollBar::thumbColourId, col::line.brighter (0.3f));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgc, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : bgc;
        if (down) c = c.darker (0.2f);
        else if (over) c = c.brighter (0.08f);
        g.setColour (c);
        g.fillRoundedRectangle (r, 6.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (15.0f, h * 0.5f)); }
};

} // namespace roomtone::ui
