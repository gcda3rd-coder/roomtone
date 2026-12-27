#include "Tour.h"
#include "Theme.h"

namespace roomtone::ui {

Tour::Tour (juce::Component& over, std::vector<Step> s) : owner (over), steps (std::move (s))
{
    for (auto* b : { &next, &back, &skip }) addAndMakeVisible (*b);
    next.setColour (juce::TextButton::buttonColourId, col::accent);
    next.onClick = [this] { if (at + 1 < (int) steps.size()) show (at + 1); else if (onFinished) onFinished(); };
    back.onClick = [this] { if (at > 0) show (at - 1); };
    skip.onClick = [this] { if (onFinished) onFinished(); };
    setWantsKeyboardFocus (true);
    show (0);
}

juce::Rectangle<int> Tour::spot() const
{
    auto* c = steps[(size_t) at].target ? steps[(size_t) at].target() : nullptr;
    if (! c || ! c->isShowing()) return {};
    return owner.getLocalArea (c->getParentComponent(), c->getBounds()).expanded (6);
}

juce::Rectangle<int> Tour::bubble() const
{
    const int w = 420, h = 190;
    const auto s = spot();
    if (s.isEmpty()) return getLocalBounds().withSizeKeepingCentre (w, h);
    int x = juce::jlimit (12, getWidth() - w - 12, s.getCentreX() - w / 2);
    int y = s.getBottom() + 14;
    if (y + h > getHeight() - 12) y = s.getY() - h - 14;
    if (y < 12) { y = juce::jlimit (12, getHeight() - h - 12, s.getCentreY() - h / 2); x = s.getRight() + 14 + w < getWidth() ? s.getRight() + 14 : s.getX() - w - 14; }
    return { x, y, w, h };
}

void Tour::show (int i)
{
    at = juce::jlimit (0, (int) steps.size() - 1, i);
    next.setButtonText (at + 1 < (int) steps.size() ? "Next" : "Finish");
    back.setEnabled (at > 0);
    resized();
    repaint();
}

void Tour::resized()
{
    auto b = bubble().reduced (16);
    auto row = b.removeFromBottom (32);
    next.setBounds (row.removeFromRight (100));
    row.removeFromRight (8);
    back.setBounds (row.removeFromRight (80));
    skip.setBounds (row.removeFromLeft (110));
}

void Tour::paint (juce::Graphics& g)
{
    const auto s = spot();
    juce::Path dim;
    dim.addRectangle (getLocalBounds().toFloat());
    if (! s.isEmpty()) { dim.addRoundedRectangle (s.toFloat(), 10.0f); dim.setUsingNonZeroWinding (false); }
    g.setColour (juce::Colours::black.withAlpha (0.62f));
    g.fillPath (dim);
    if (! s.isEmpty())
    {
        g.setColour (col::accent.brighter (0.3f));
        g.drawRoundedRectangle (s.toFloat(), 10.0f, 2.5f);
    }
    const auto b = bubble().toFloat();
    g.setColour (col::panel2);
    g.fillRoundedRectangle (b, 12.0f);
    g.setColour (col::accent);
    g.drawRoundedRectangle (b, 12.0f, 1.5f);
    auto t = b.reduced (16).toNearestInt();
    g.setColour (col::dim);
    g.setFont (font (11.5f));
    g.drawText ("Step " + juce::String (at + 1) + " of " + juce::String ((int) steps.size()), t.removeFromTop (16), juce::Justification::centredLeft);
    g.setColour (col::text);
    g.setFont (font (17, true));
    g.drawText (steps[(size_t) at].title, t.removeFromTop (26), juce::Justification::centredLeft, true);
    g.setColour (col::text.withAlpha (0.85f));
    g.setFont (font (13.5f));
    t.removeFromBottom (40);
    g.drawFittedText (steps[(size_t) at].text, t, juce::Justification::topLeft, 6, 1.0f);
}

} // namespace roomtone::ui
