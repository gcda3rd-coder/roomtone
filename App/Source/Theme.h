// Roomtone's look: a calm dark studio palette, the Inter typeface, and hand-drawn controls (knobs with a value ring,
// studio faders, soft buttons, clean menus) so every screen reads the same.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace roomtone::ui {

namespace col {
    const juce::Colour bg       { 0xff0e0f13 };   // the room
    const juce::Colour panel    { 0xff16181e };   // panels
    const juce::Colour panel2   { 0xff1e2129 };   // raised controls
    const juce::Colour panel3   { 0xff272b35 };   // hover
    const juce::Colour line     { 0xff2a2e38 };
    const juce::Colour text     { 0xffeceef4 };
    const juce::Colour dim      { 0xff8d93a5 };
    const juce::Colour accent   { 0xff8b7cf6 };   // Roomtone violet
    const juce::Colour accent2  { 0xff5fb6f5 };   // second highlight (meters, selection edges)
    const juce::Colour record   { 0xffef5a6f };
    const juce::Colour play     { 0xff58d58f };
    const juce::Colour mute     { 0xfff4b744 };
    const juce::Colour solo     { 0xff4cc9d2 };
    const juce::Colour playhead { 0xffffffff };
}

// the interface font: Inter (bold = Inter SemiBold)
juce::Font font (float size, bool bold = false);
juce::Typeface::Ptr interface (bool bold);

// draws a small icon (transport and tools) into a box
enum class Icon { play, stop, record, toStart, loop, metronome, undo, redo, menu, plus, keys, mixer, loops, snap, sampler, community };
void drawIcon (juce::Graphics&, Icon, juce::Rectangle<float>, juce::Colour);

// touch screens have no right-click: holding a finger still for half a second does the same
inline bool isLongPress (const juce::MouseEvent& e)
{
    return e.source.isTouch() && e.getLengthOfMousePress() > 450 && e.getDistanceFromDragStart() < 10;
}
inline juce::MouseEvent asRightClick (const juce::MouseEvent& e)
{
    return juce::MouseEvent (e.source, e.position, e.mods.withFlags (juce::ModifierKeys::rightButtonModifier), e.pressure, e.orientation,
                             e.rotation, e.tiltX, e.tiltY, e.eventComponent, e.originalComponent, e.eventTime, e.mouseDownPosition,
                             e.mouseDownTime, 1, false);
}

struct LookAndFeel : juce::LookAndFeel_V4
{
    LookAndFeel();
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (14.0f, h * 0.48f), true); }
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox& c) override { return font (juce::jmin (14.0f, c.getHeight() * 0.5f)); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override { return font (14.5f); }
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool sep, bool active, bool highlighted, bool ticked,
                            bool sub, const juce::String& text, const juce::String& shortcut, const juce::Drawable* icon,
                            const juce::Colour* colour) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize,
                        bool over, bool down) override;
    int getDefaultScrollbarWidth() override { return 9; }
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void drawDocumentWindowTitleBar (juce::DocumentWindow&, juce::Graphics&, int w, int h, int, int, const juce::Image*, bool) override;
};

} // namespace roomtone::ui
