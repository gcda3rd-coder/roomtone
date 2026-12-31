// The opening title page: a few seconds of the name over a moving level ring, then it fades into the studio.
// A click (or any key) skips it.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

namespace roomtone::ui {

class TitlePage : public juce::Component, private juce::Timer
{
public:
    TitlePage()
    {
        setWantsKeyboardFocus (true);
        setInterceptsMouseClicks (true, false);
        startTimerHz (60);
    }

    void parentSizeChanged() override { if (auto* p = getParentComponent()) setBounds (p->getLocalBounds()); }
    void mouseDown (const juce::MouseEvent&) override { skip(); }
    bool keyPressed (const juce::KeyPress&) override { skip(); return true; }

    void paint (juce::Graphics& g) override
    {
        const float a = alpha();
        const double t = seconds();
        const auto c = getLocalBounds().toFloat().getCentre();
        const float cx = c.x, cy = c.y - 70, R = 110;
        g.fillAll (juce::Colour (0xff07080c).withAlpha (a));

        // the ring: a dial with ticks and a sweeping violet head
        g.setColour (col::panel.withAlpha (a));
        g.fillEllipse (cx - R, cy - R, 2 * R, 2 * R);
        g.setColour (col::line.brighter (0.3f).withAlpha (a));
        g.drawEllipse (cx - R, cy - R, 2 * R, 2 * R, 1.5f);
        for (int k = 0; k < 60; ++k)
        {
            const float ang = juce::MathConstants<float>::twoPi * k / 60, r0 = R * (k % 5 ? 0.90f : 0.86f), r1 = R * 0.95f;
            g.setColour (col::dim.withAlpha (0.6f * a));
            g.drawLine (cx + r0 * std::sin (ang), cy - r0 * std::cos (ang), cx + r1 * std::sin (ang), cy - r1 * std::cos (ang), 1.0f);
        }
        const float head = (float) std::fmod (t * 4.2, juce::MathConstants<double>::twoPi);
        for (int i = 0; i < 30; ++i)
        {
            juce::Path arc;
            arc.addCentredArc (cx, cy, R * 0.985f, R * 0.985f, 0, head - (i + 1) * 0.04f, head - i * 0.04f, true);
            g.setColour (col::accent.withAlpha (a * (1 - i / 30.0f)));
            g.strokePath (arc, juce::PathStrokeType (3.5f));
        }

        // the level bars in the middle, moving like a playing track
        const float ceil = R * 0.5f;
        for (int i = 0; i < 15; ++i)
        {
            const float u = i / 14.0f, env = 0.35f + 0.65f * std::sin (juce::MathConstants<float>::pi * u);
            float h = env * (0.28f + 0.72f * std::abs (std::sin ((float) (juce::MathConstants<double>::twoPi * (t * 1.4 - u * 0.65))))) * ceil * 1.15f;
            const bool top = h >= ceil;
            h = std::min (h, ceil);
            const float bw = R * 1.16f / 15, x = cx - R * 0.58f + i * bw + bw * 0.18f;
            g.setColour ((top ? col::accent2 : col::text).withAlpha (a));
            g.fillRoundedRectangle (x, cy - h, bw * 0.64f, 2 * h, bw * 0.3f);
        }

        // the name
        const float ty = cy + R + 48;
        auto bold = font (46, true), light = font (46, false);
        const juce::String w1 = "ROOMTUNE", w2 = "STUDIO SUITE";
        const float gap = 18, w1w = juce::GlyphArrangement::getStringWidth (bold, w1), w2w = juce::GlyphArrangement::getStringWidth (light, w2);
        const float x0 = cx - (w1w + gap + w2w) / 2;
        g.setFont (bold);  g.setColour (col::text.withAlpha (a));
        g.drawText (w1, juce::Rectangle<float> (x0, ty, w1w + 4, 56), juce::Justification::centredLeft, false);
        g.setFont (light); g.setColour (col::accent.brighter (0.25f).withAlpha (a));
        g.drawText (w2, juce::Rectangle<float> (x0 + w1w + gap, ty, w2w + 4, 56), juce::Justification::centredLeft, false);
        g.setFont (font (14)); g.setColour (col::dim.withAlpha (a));
        g.drawText (juce::String::fromUTF8 ("RECORD  \xc2\xb7  PRODUCE  \xc2\xb7  MIX  \xc2\xb7  MASTER"),
                    juce::Rectangle<float> (cx - 300, ty + 58, 600, 20), juce::Justification::centred, false);

        // the loading bar
        const auto bar = juce::Rectangle<float> (cx - 180, ty + 98, 360, 8);
        g.setColour (col::panel2.withAlpha (a));
        g.fillRoundedRectangle (bar, 4);
        const float p = (float) std::fmod (t * 0.8, 1.0);
        g.saveState();
        g.reduceClipRegion (bar.toNearestInt());
        g.setColour (col::accent.withAlpha (a));
        g.fillRoundedRectangle (bar.getX() - 100 + 460 * p, bar.getY(), 100, 8, 4);
        g.restoreState();
        g.setFont (font (12)); g.setColour (col::dim.withAlpha (0.7f * a));
        g.drawText ("by GC", juce::Rectangle<float> (cx - 100, ty + 122, 200, 18), juce::Justification::centred, false);
    }

private:
    static constexpr double kShow = 2.2, kFade = 0.4;
    const double started = juce::Time::getMillisecondCounterHiRes() * 0.001;
    double fadeFrom = -1;   // set by a click: fade out from then

    double seconds() const { return juce::Time::getMillisecondCounterHiRes() * 0.001 - started; }
    float alpha() const
    {
        const double t = seconds();
        const double end = fadeFrom >= 0 ? fadeFrom + 0.2 : kShow + kFade;
        const double fadeStart = fadeFrom >= 0 ? fadeFrom : kShow;
        if (t >= end) return 0.0f;
        return t > fadeStart ? (float) ((end - t) / (end - fadeStart)) : 1.0f;
    }
    void skip() { if (fadeFrom < 0) fadeFrom = seconds(); }
    void timerCallback() override
    {
        if (alpha() <= 0.0f)
        {
            stopTimer();
            setVisible (false);
            if (auto* p = getParentComponent()) p->removeChildComponent (this);
            juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<TitlePage> (this)] { delete sp.getComponent(); });
            return;
        }
        repaint();
    }
};

} // namespace roomtone::ui
