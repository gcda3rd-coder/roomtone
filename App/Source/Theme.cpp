#include "Theme.h"
#include "RoomtoneFonts.h"

namespace roomtone::ui {

juce::Typeface::Ptr interface (bool bold)
{
    static juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (RoomtoneFonts::InterRegular_ttf, RoomtoneFonts::InterRegular_ttfSize);
    static juce::Typeface::Ptr semi = juce::Typeface::createSystemTypefaceFor (RoomtoneFonts::InterSemiBold_ttf, RoomtoneFonts::InterSemiBold_ttfSize);
    return bold ? semi : regular;
}

juce::Font font (float size, bool bold)
{
    return juce::Font (juce::FontOptions (interface (bold)).withHeight (size));
}

void drawIcon (juce::Graphics& g, Icon i, juce::Rectangle<float> r, juce::Colour c)
{
    const float s = juce::jmin (r.getWidth(), r.getHeight());
    auto b = r.withSizeKeepingCentre (s, s);
    g.setColour (c);
    juce::Path p;
    const float x = b.getX(), y = b.getY();
    switch (i)
    {
        case Icon::play:
            p.addTriangle (x + s * 0.28f, y + s * 0.18f, x + s * 0.28f, y + s * 0.82f, x + s * 0.84f, y + s * 0.5f);
            g.fillPath (p);
            break;
        case Icon::stop: g.fillRoundedRectangle (b.reduced (s * 0.24f), s * 0.08f); break;
        case Icon::record: g.fillEllipse (b.reduced (s * 0.22f)); break;
        case Icon::toStart:
            g.fillRect (x + s * 0.2f, y + s * 0.22f, s * 0.1f, s * 0.56f);
            p.addTriangle (x + s * 0.8f, y + s * 0.22f, x + s * 0.8f, y + s * 0.78f, x + s * 0.33f, y + s * 0.5f);
            g.fillPath (p);
            break;
        case Icon::loop:
        {
            juce::Path a;
            a.addCentredArc (b.getCentreX(), b.getCentreY(), s * 0.3f, s * 0.24f, 0, 0.3f, juce::MathConstants<float>::twoPi - 0.6f, true);
            g.strokePath (a, juce::PathStrokeType (s * 0.09f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const auto e = a.getCurrentPosition();
            p.addTriangle (e.x - s * 0.12f, e.y - s * 0.02f, e.x + s * 0.06f, e.y - s * 0.16f, e.x + s * 0.08f, e.y + s * 0.1f);
            g.fillPath (p);
            break;
        }
        case Icon::metronome:
            p.startNewSubPath (x + s * 0.32f, y + s * 0.82f);
            p.lineTo (x + s * 0.43f, y + s * 0.18f); p.lineTo (x + s * 0.57f, y + s * 0.18f); p.lineTo (x + s * 0.68f, y + s * 0.82f); p.closeSubPath();
            g.strokePath (p, juce::PathStrokeType (s * 0.08f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawLine (x + s * 0.5f, y + s * 0.7f, x + s * 0.72f, y + s * 0.3f, s * 0.08f);
            break;
        case Icon::undo: case Icon::redo:
        {
            const bool u = i == Icon::undo;
            juce::Path a;
            a.addCentredArc (b.getCentreX(), b.getCentreY() + s * 0.05f, s * 0.26f, s * 0.24f, 0,
                             u ? -1.9f : 1.9f, u ? 1.2f : -1.2f, true);
            g.strokePath (a, juce::PathStrokeType (s * 0.09f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float ax = b.getCentreX() + (u ? -s * 0.25f : s * 0.25f), ay = b.getCentreY() - s * 0.08f;
            p.addTriangle (ax, ay - s * 0.16f, ax - (u ? s * 0.14f : -s * 0.14f), ay + s * 0.05f, ax + (u ? s * 0.12f : -s * 0.12f), ay + s * 0.06f);
            g.fillPath (p);
            break;
        }
        case Icon::menu:
            for (int k = 0; k < 3; ++k) g.fillRoundedRectangle (x + s * 0.2f, y + s * (0.27f + 0.2f * k), s * 0.6f, s * 0.08f, s * 0.04f);
            break;
        case Icon::plus:
            g.fillRoundedRectangle (x + s * 0.2f, y + s * 0.46f, s * 0.6f, s * 0.08f, s * 0.04f);
            g.fillRoundedRectangle (x + s * 0.46f, y + s * 0.2f, s * 0.08f, s * 0.6f, s * 0.04f);
            break;
        case Icon::keys:
            g.drawRoundedRectangle (b.reduced (s * 0.16f), s * 0.06f, s * 0.07f);
            for (int k = 1; k < 4; ++k) g.fillRect (x + s * (0.16f + 0.17f * k), y + s * 0.2f, s * 0.05f, s * 0.6f);
            break;
        case Icon::mixer:
            for (int k = 0; k < 3; ++k)
            {
                const float cx = x + s * (0.28f + 0.22f * k);
                g.fillRect (cx - s * 0.02f, y + s * 0.18f, s * 0.04f, s * 0.64f);
                g.fillRoundedRectangle (cx - s * 0.08f, y + s * (k == 1 ? 0.3f : 0.55f), s * 0.16f, s * 0.1f, s * 0.03f);
            }
            break;
        case Icon::community:   // two people
            g.fillEllipse (x + s * 0.2f, y + s * 0.2f, s * 0.24f, s * 0.24f);
            g.fillEllipse (x + s * 0.56f, y + s * 0.2f, s * 0.24f, s * 0.24f);
            g.fillRoundedRectangle (x + s * 0.1f, y + s * 0.5f, s * 0.42f, s * 0.3f, s * 0.12f);
            g.fillRoundedRectangle (x + s * 0.48f, y + s * 0.5f, s * 0.42f, s * 0.3f, s * 0.12f);
            break;
        case Icon::sampler:   // a 3x3 pad grid, one lit
            for (int k = 0; k < 9; ++k)
            {
                const float px = x + s * (0.16f + 0.25f * (k % 3)), py = y + s * (0.16f + 0.25f * (k / 3));
                if (k == 4) g.fillRoundedRectangle (px, py, s * 0.19f, s * 0.19f, s * 0.04f);
                else g.drawRoundedRectangle (px + s * 0.02f, py + s * 0.02f, s * 0.15f, s * 0.15f, s * 0.03f, s * 0.04f);
            }
            break;
        case Icon::loops:
            for (int k = 0; k < 4; ++k) g.fillRoundedRectangle (x + s * (0.18f + 0.17f * k), y + s * (0.5f - 0.08f * (k % 2 ? 2 : 1)), s * 0.1f, s * (0.16f * (k % 2 ? 2 : 1)), s * 0.03f);
            break;
        case Icon::snap:
            g.drawLine (x + s * 0.25f, y + s * 0.2f, x + s * 0.25f, y + s * 0.8f, s * 0.07f);
            g.drawLine (x + s * 0.75f, y + s * 0.2f, x + s * 0.75f, y + s * 0.8f, s * 0.07f);
            g.fillRoundedRectangle (x + s * 0.36f, y + s * 0.4f, s * 0.28f, s * 0.2f, s * 0.05f);
            break;
    }
}

LookAndFeel::LookAndFeel()
{
    setColourScheme ({ col::bg, col::panel, col::panel2, col::line, col::text, col::accent, juce::Colours::white, col::panel2, col::text });
    setColour (juce::TextButton::buttonColourId, col::panel2);
    setColour (juce::TextButton::buttonOnColourId, col::accent);
    setColour (juce::TextButton::textColourOffId, col::text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ComboBox::backgroundColourId, col::panel2);
    setColour (juce::ComboBox::outlineColourId, col::line);
    setColour (juce::ComboBox::textColourId, col::text);
    setColour (juce::ComboBox::arrowColourId, col::dim);
    setColour (juce::Slider::thumbColourId, col::text);
    setColour (juce::Slider::trackColourId, col::accent);
    setColour (juce::Slider::backgroundColourId, col::line);
    setColour (juce::Slider::rotarySliderFillColourId, col::accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, col::line);
    setColour (juce::Slider::textBoxTextColourId, col::text);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, col::text);
    setColour (juce::PopupMenu::backgroundColourId, col::panel);
    setColour (juce::PopupMenu::textColourId, col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accent.withAlpha (0.28f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::PopupMenu::headerTextColourId, col::dim);
    setColour (juce::ScrollBar::thumbColourId, col::panel3.brighter (0.15f));
    setColour (juce::TextEditor::backgroundColourId, col::bg);
    setColour (juce::TextEditor::textColourId, col::text);
    setColour (juce::TextEditor::outlineColourId, col::line);
    setColour (juce::TextEditor::focusedOutlineColourId, col::accent);
    setColour (juce::TextEditor::highlightColourId, col::accent.withAlpha (0.35f));
    setColour (juce::CaretComponent::caretColourId, col::accent);
    setColour (juce::ListBox::backgroundColourId, col::panel);
    setColour (juce::TooltipWindow::backgroundColourId, col::panel3);
    setColour (juce::TooltipWindow::textColourId, col::text);
    setColour (juce::ResizableWindow::backgroundColourId, col::bg);
    setColour (juce::DocumentWindow::textColourId, col::text);
    setColour (juce::AlertWindow::backgroundColourId, col::panel);
    setColour (juce::AlertWindow::textColourId, col::text);
    setColour (juce::AlertWindow::outlineColourId, col::line);
    setColour (juce::ToggleButton::textColourId, col::text);
    setColour (juce::ToggleButton::tickColourId, col::accent);
    setColour (juce::ToggleButton::tickDisabledColourId, col::dim);
    setColour (juce::ListBox::outlineColourId, col::line);
    setDefaultSansSerifTypeface (interface (false));
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName() || f.getTypefaceName().isEmpty())
        return interface (f.isBold());
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgc, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const float rad = juce::jmin (7.0f, r.getHeight() * 0.3f);
    const bool on = b.getToggleState();
    auto c = on ? b.findColour (juce::TextButton::buttonOnColourId) : bgc;
    if (! b.isEnabled()) c = c.withMultipliedAlpha (0.5f);
    else if (down) c = c.darker (0.15f);
    else if (over) c = c.brighter (on ? 0.1f : 0.12f);
    // a soft top-lit gradient and a hairline edge: raised, never shouty
    g.setGradientFill (juce::ColourGradient (c.brighter (0.06f), 0, r.getY(), c.darker (0.06f), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    g.setColour (on ? c.brighter (0.25f).withAlpha (0.7f) : juce::Colours::white.withAlpha (over ? 0.09f : 0.05f));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                  .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 2), juce::Justification::centred, 1, 0.85f);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const float size = (float) juce::jmin (w, h) - 4;
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).withSizeKeepingCentre (size, size);
    const float cx = b.getCentreX(), cy = b.getCentreY(), rad = size * 0.5f, ring = juce::jmax (2.5f, size * 0.085f);
    const auto fill = s.findColour (juce::Slider::rotarySliderFillColourId).withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f);
    // the track, then the value arc (from the centre for bipolar ranges)
    juce::Path track;
    track.addCentredArc (cx, cy, rad - ring * 0.5f, rad - ring * 0.5f, 0, a0, a1, true);
    g.setColour (col::line.brighter (0.05f));
    g.strokePath (track, juce::PathStrokeType (ring, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float zero = bipolar ? a0 + (a1 - a0) * (float) s.valueToProportionOfLength (0) : a0;
    const float at = a0 + pos * (a1 - a0);
    if (std::abs (at - zero) > 0.01f)
    {
        juce::Path v;
        v.addCentredArc (cx, cy, rad - ring * 0.5f, rad - ring * 0.5f, 0, juce::jmin (zero, at), juce::jmax (zero, at), true);
        g.setColour (fill.withAlpha (0.25f));
        g.strokePath (v, juce::PathStrokeType (ring * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));   // glow
        g.setColour (fill);
        g.strokePath (v, juce::PathStrokeType (ring, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // the knob cap and its pointer
    auto cap = b.reduced (ring * 2.1f);
    g.setGradientFill (juce::ColourGradient (col::panel3.brighter (0.12f), cx, cap.getY(), col::panel2.darker (0.2f), cx, cap.getBottom(), false));
    g.fillEllipse (cap);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawEllipse (cap, 1.0f);
    const float pr = cap.getWidth() * 0.5f;
    const juce::Point<float> tip (cx + std::sin (at) * pr * 0.78f, cy - std::cos (at) * pr * 0.78f), base (cx + std::sin (at) * pr * 0.3f, cy - std::cos (at) * pr * 0.3f);
    g.setColour (s.isEnabled() ? col::text : col::dim);
    g.drawLine ({ base, tip }, juce::jmax (1.8f, size * 0.05f));
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float mn, float mx,
                                    juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearVertical && style != juce::Slider::LinearHorizontal)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, mn, mx, style, s);
        return;
    }
    const bool vert = style == juce::Slider::LinearVertical;
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto fill = s.findColour (juce::Slider::trackColourId);
    // groove
    auto groove = vert ? r.withSizeKeepingCentre (4, r.getHeight()) : r.withSizeKeepingCentre (r.getWidth(), 4);
    g.setColour (col::bg);
    g.fillRoundedRectangle (groove, 2);
    auto filled = vert ? groove.withTop (pos) : groove.withRight (pos);
    g.setColour (fill.withAlpha (0.85f));
    g.fillRoundedRectangle (filled, 2);
    if (vert)
    {   // a studio fader cap, with tick marks beside the groove
        g.setColour (col::line.brighter (0.1f));
        for (int k = 0; k <= 10; ++k)
        {
            const float ty = r.getY() + r.getHeight() * k / 10.0f;
            g.drawHorizontalLine ((int) ty, r.getCentreX() - (k % 5 ? 7.0f : 10.0f), r.getCentreX() - 4);
        }
        auto cap = juce::Rectangle<float> (juce::jmin (34.0f, r.getWidth() - 2), 20).withCentre ({ r.getCentreX(), pos });
        g.setGradientFill (juce::ColourGradient (col::panel3.brighter (0.25f), 0, cap.getY(), col::panel2, 0, cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 4);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawRoundedRectangle (cap, 4, 1);
        g.setColour (col::text);
        g.fillRect (cap.withSizeKeepingCentre (cap.getWidth() - 10, 2));
    }
    else
    {
        g.setColour (col::text);
        g.fillEllipse (juce::Rectangle<float> (13, 13).withCentre ({ pos, r.getCentreY() }));
        g.setColour (fill);
        g.drawEllipse (juce::Rectangle<float> (13, 13).withCentre ({ pos, r.getCentreY() }), 1.5f);
    }
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& c)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (c.findColour (juce::ComboBox::backgroundColourId).brighter (c.isMouseOver (true) ? 0.07f : 0));
    g.fillRoundedRectangle (r, 6);
    g.setColour (c.hasKeyboardFocus (true) ? col::accent.withAlpha (0.8f) : juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
    const float ax = (float) w - 16, ay = h * 0.5f;
    juce::Path p;
    p.startNewSubPath (ax - 4, ay - 2); p.lineTo (ax, ay + 2); p.lineTo (ax + 4, ay - 2);
    g.setColour (col::dim);
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& c, juce::Label& l)
{
    l.setBounds (4, 1, c.getWidth() - 28, c.getHeight() - 2);
    l.setFont (getComboBoxFont (c));
}

void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (col::panel);
    g.setColour (col::line.brighter (0.1f));
    g.drawRect (0, 0, w, h, 1);
}

void LookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool sep, bool active, bool hi, bool ticked,
                                     bool sub, const juce::String& text, const juce::String& shortcut, const juce::Drawable* icon,
                                     const juce::Colour* colour)
{
    if (sep)
    {
        g.setColour (col::line);
        g.fillRect (area.reduced (10, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    auto r = area.reduced (4, 1);
    if (hi && active)
    {
        g.setColour (col::accent.withAlpha (0.28f));
        g.fillRoundedRectangle (r.toFloat(), 5);
    }
    auto t = r.reduced (10, 0);
    if (colour) { g.setColour (*colour); g.fillRoundedRectangle (t.removeFromLeft (12).withSizeKeepingCentre (10, 10).toFloat(), 3); t.removeFromLeft (8); }
    if (ticked)
    {
        auto tick = t.removeFromLeft (16).toFloat().withSizeKeepingCentre (8, 8);
        g.setColour (col::accent);
        g.fillEllipse (tick);
        t.removeFromLeft (4);
    }
    else if (icon) t.removeFromLeft (20);
    g.setColour (active ? col::text : col::dim.withAlpha (0.6f));
    g.setFont (getPopupMenuFont());
    g.drawFittedText (text, t, juce::Justification::centredLeft, 1);
    if (shortcut.isNotEmpty())
    {
        g.setColour (col::dim);
        g.drawText (shortcut, t, juce::Justification::centredRight);
    }
    if (sub)
    {
        juce::Path p;
        const float ax = (float) t.getRight() - 4, ay = (float) t.getCentreY();
        p.startNewSubPath (ax - 3, ay - 4); p.lineTo (ax + 1, ay); p.lineTo (ax - 3, ay + 4);
        g.setColour (col::dim);
        g.strokePath (p, juce::PathStrokeType (1.5f));
    }
}

void LookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int ts, int tsz, bool over, bool down)
{
    auto thumb = vertical ? juce::Rectangle<int> (x + 2, ts, w - 4, tsz) : juce::Rectangle<int> (ts, y + 2, tsz, h - 4);
    g.setColour (col::panel3.brighter (down ? 0.35f : over ? 0.25f : 0.12f));
    g.fillRoundedRectangle (thumb.toFloat(), juce::jmin (thumb.getWidth(), thumb.getHeight()) * 0.5f);
}

void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    g.setColour (col::panel3);
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6);
    g.setColour (col::line.brighter (0.2f));
    g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 6, 1);
    juce::AttributedString s;
    s.append (text, font (13), col::text);
    s.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout tl;
    tl.createLayout (s, (float) w - 20);
    tl.draw (g, { 10, 7, w - 20.0f, h - 14.0f });
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s;
    s.append (text, font (13));
    s.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout tl;
    tl.createLayout (s, 320);
    const int w = (int) std::ceil (juce::jmin (320.0f, tl.getWidth())) + 22, h = (int) std::ceil (tl.getHeight()) + 16;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 18,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}

void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6);
}

void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    if (! e.isEnabled() || e.isReadOnly()) return;
    g.setColour (e.hasKeyboardFocus (true) ? col::accent : col::line);
    g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 6, 1);
}

void LookAndFeel::drawLabel (juce::Graphics& g, juce::Label& l)
{
    if (l.isBeingEdited()) return;
    g.fillAll (l.findColour (juce::Label::backgroundColourId));
    g.setColour (l.findColour (juce::Label::textColourId).withMultipliedAlpha (l.isEnabled() ? 1.0f : 0.5f));
    g.setFont (getLabelFont (l));
    g.drawFittedText (l.getText(), getLabelBorderSize (l).subtractedFrom (l.getLocalBounds()), l.getJustificationType(),
                      juce::jmax (1, (int) ((float) l.getHeight() / l.getFont().getHeight())), l.getMinimumHorizontalScale());
}

juce::Slider::SliderLayout LookAndFeel::getSliderLayout (juce::Slider& s)
{
    auto lay = LookAndFeel_V4::getSliderLayout (s);
    return lay;
}

juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (12, true));
    l->setColour (juce::Label::textColourId, col::text);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour (juce::TextEditor::backgroundColourId, col::bg);
    return l;
}

void LookAndFeel::drawDocumentWindowTitleBar (juce::DocumentWindow& w, juce::Graphics& g, int width, int height, int, int, const juce::Image*, bool)
{
    g.fillAll (col::panel);
    g.setColour (col::text);
    g.setFont (font (13.5f, true));
    g.drawText (w.getName(), 12, 0, width - 24, height, juce::Justification::centredLeft);
}

} // namespace roomtone::ui
