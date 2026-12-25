#include "EqPanel.h"
#include <cmath>

namespace roomtone::ui {

using fx::Shape;

juce::Colour bandColour (int b)
{
    const uint32_t c[] = { 0xffe8607a, 0xfff2a65a, 0xfff2d35a, 0xff7cc96b, 0xff4fc3c9, 0xff8a7cf0 };
    return juce::Colour (c[b % 6]);
}

static const char* shapeName (Shape s)
{
    switch (s)
    {
        case Shape::Bell: return "Bell";
        case Shape::LowShelf: return "Low shelf";
        case Shape::HighShelf: return "High shelf";
        case Shape::Notch: return "Notch";
        case Shape::BandPass: return "Band-pass";
        case Shape::LowCut: return "Low cut";
        case Shape::HighCut: return "High cut";
        case Shape::Tilt: return "Tilt";
    }
    return "";
}

static juce::String hzText (double f)
{
    return f >= 1000 ? juce::String (f / 1000.0, f >= 10000 ? 1 : 2) + " kHz" : juce::String ((int) std::round (f)) + " Hz";
}

static juce::String noteName (double f)
{
    static const char* n[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const double midi = 69 + 12 * std::log2 (f / 440.0);
    const int m = (int) std::round (midi);
    const int cents = (int) std::round ((midi - m) * 100);
    return juce::String (n[((m % 12) + 12) % 12]) + juce::String (m / 12 - 1) + (cents ? (cents > 0 ? " +" : " ") + juce::String (cents) + "c" : "");
}

// ============================================================================ EqGraph

EqGraph::EqGraph (View& v, int t) : view (v), track (t)
{
    window.resize (kFft);
    for (int i = 0; i < kFft; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / (kFft - 1));
    startTimerHz (30);
}

bool EqGraph::usesGain (const fx::EqBand& b) const
{
    return b.shape == Shape::Bell || b.shape == Shape::LowShelf || b.shape == Shape::HighShelf || b.shape == Shape::Tilt;
}

float EqGraph::fToX (double f) const
{
    return (float) (std::log (f / 20.0) / std::log (1000.0) * getWidth());
}

double EqGraph::xToF (float x) const
{
    return juce::jlimit (20.0, 20000.0, 20.0 * std::pow (1000.0, x / juce::jmax (1, getWidth())));
}

float EqGraph::dbToY (double db) const
{
    return (float) (getHeight() * 0.5 - db / range * (getHeight() * 0.5 - 14));
}

double EqGraph::yToDb (float y) const
{
    return juce::jlimit (-30.0, 30.0, (getHeight() * 0.5 - y) / (getHeight() * 0.5 - 14) * range);
}

juce::Point<float> EqGraph::nodePos (int i) const
{
    auto b = view.st.trackEqBand (track, i);
    const double db = usesGain (b) ? b.gainDb : 0.0;
    return { fToX (b.freq), dbToY (juce::jlimit (-range, range, db)) };
}

int EqGraph::nodeAt (juce::Point<float> p) const
{
    int best = -1;
    float bestD = 14;
    for (int i = 0; i < fx::Eq6::kBands; ++i)
    {
        const float d = nodePos (i).getDistanceFrom (p);
        if (d < bestD) bestD = d, best = i;
    }
    return best;
}

void EqGraph::timerCallback()
{
    const int w = getWidth();
    if (w <= 0) return;
    sampleRate = view.st.trackEqRecentAudio (track, audio.data(), kFft);
    std::fill (work.begin(), work.end(), 0.0f);
    for (int i = 0; i < kFft; ++i)
        work[(size_t) i] = audio[(size_t) i] * window[(size_t) i];
    fft.performFrequencyOnlyForwardTransform (work.data(), true);
    if ((int) spectrumDb.size() != w)
        spectrumDb.assign ((size_t) w, -120.0f);
    const double binHz = sampleRate / kFft;
    for (int x = 0; x < w; ++x)
    {
        // average the bins under this column (at least the nearest one), in power
        const double f0 = xToF ((float) x), f1 = xToF ((float) x + 1);
        int b0 = juce::jlimit (1, kFft / 2 - 1, (int) std::floor (f0 / binHz));
        int b1 = juce::jlimit (b0, kFft / 2 - 1, (int) std::ceil (f1 / binHz));
        double p = 0;
        for (int k = b0; k <= b1; ++k) p += (double) work[(size_t) k] * work[(size_t) k];
        p /= (b1 - b0 + 1);
        const float db = (float) (10 * std::log10 (p + 1e-20) - 20 * std::log10 (kFft / 4.0));   // ~0 dB = full-scale sine
        auto& s = spectrumDb[(size_t) x];
        s = db > s ? 0.5f * s + 0.5f * db : 0.85f * s + 0.15f * db;   // fast up, slower down
    }
    repaint();
}

void EqGraph::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setColour (col::bg);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);

    // spectrum (behind)
    if (! spectrumDb.empty())
    {
        juce::Path sp;
        sp.startNewSubPath (0, h);
        for (int x = 0; x < (int) spectrumDb.size(); ++x)
        {
            const float v = juce::jlimit (0.0f, 1.0f, (spectrumDb[(size_t) x] + 90.0f) / 90.0f);
            sp.lineTo ((float) x, h - v * (h - 10));
        }
        sp.lineTo (w, h);
        sp.closeSubPath();
        g.setGradientFill (juce::ColourGradient (col::accent.withAlpha (0.28f), 0, 0, col::accent.withAlpha (0.04f), 0, h, false));
        g.fillPath (sp);
    }

    // grid
    g.setFont (font (11));
    for (double f : { 30.0, 50.0, 100.0, 200.0, 300.0, 500.0, 1000.0, 2000.0, 3000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = fToX (f);
        g.setColour (col::line.withAlpha (0.7f));
        g.drawVerticalLine ((int) x, 0, h);
        if (f != 20000.0)
        {
            g.setColour (col::dim);
            g.drawText (f >= 1000 ? juce::String ((int) (f / 1000)) + "k" : juce::String ((int) f), (int) x + 3, (int) h - 16, 40, 14,
                        juce::Justification::centredLeft);
        }
    }
    const double step = range > 12 ? 6 : 3;
    for (double db = -range; db <= range + 1e-6; db += step)
    {
        const float y = dbToY (db);
        g.setColour (db == 0 ? col::dim.withAlpha (0.5f) : col::line.withAlpha (0.6f));
        g.drawHorizontalLine ((int) y, 0, w);
        g.setColour (col::dim);
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), (int) w - 34, (int) y - 7, 30, 14, juce::Justification::centredRight);
    }

    // each band's own shape (faint fill) then the total curve
    for (int i = 0; i < fx::Eq6::kBands; ++i)
    {
        auto b = view.st.trackEqBand (track, i);
        if (! b.on) continue;
        juce::Path bp;
        bp.startNewSubPath (0, dbToY (0));
        for (int x = 0; x <= (int) w; x += 2)
            bp.lineTo ((float) x, dbToY (juce::jlimit (-range * 1.2, range * 1.2, view.st.trackEqBandResponseDb (track, i, xToF ((float) x)))));
        bp.lineTo (w, dbToY (0));
        bp.closeSubPath();
        g.setColour (bandColour (i).withAlpha (i == selected ? 0.22f : 0.10f));
        g.fillPath (bp);
    }
    juce::Path curve;
    for (int x = 0; x <= (int) w; ++x)
    {
        const float y = dbToY (juce::jlimit (-range * 1.2, range * 1.2, view.st.trackEqResponseDb (track, xToF ((float) x))));
        x == 0 ? curve.startNewSubPath (0, y) : curve.lineTo ((float) x, y);
    }
    g.setColour (col::text);
    g.strokePath (curve, juce::PathStrokeType (2.0f));

    // nodes
    for (int i = 0; i < fx::Eq6::kBands; ++i)
    {
        auto b = view.st.trackEqBand (track, i);
        auto p = nodePos (i);
        const float r = i == selected ? 9.0f : 7.5f;
        g.setColour (b.on ? bandColour (i) : col::panel2);
        g.fillEllipse (p.x - r, p.y - r, 2 * r, 2 * r);
        g.setColour (b.on ? juce::Colours::white : bandColour (i));
        g.drawEllipse (p.x - r, p.y - r, 2 * r, 2 * r, i == selected ? 2.0f : 1.2f);
        g.setColour (b.on ? juce::Colours::black : bandColour (i));
        g.setFont (font (11, true));
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (p.x - r, p.y - r, 2 * r, 2 * r), juce::Justification::centred);
    }

    // readout: the band being changed, or the frequency under the mouse
    juce::String info;
    if (dragging >= 0)
    {
        auto b = view.st.trackEqBand (track, dragging);
        info = juce::String ("Band ") + juce::String (dragging + 1) + "  " + shapeName (b.shape) + "  " + hzText (b.freq) + " (" + noteName (b.freq) + ")"
               + (usesGain (b) ? "  " + juce::String (b.gainDb, 1) + " dB" : "") + "  Q " + juce::String (b.q, 2);
    }
    else if (hoverX >= 0)
        info = hzText (xToF (hoverX)) + "  " + noteName (xToF (hoverX)) + "   EQ " + juce::String (view.st.trackEqResponseDb (track, xToF (hoverX)), 1) + " dB";
    if (info.isNotEmpty())
    {
        g.setColour (col::panel.withAlpha (0.9f));
        g.fillRoundedRectangle (8, 8, 330, 22, 4);
        g.setColour (col::text);
        g.setFont (font (12));
        g.drawText (info, 14, 8, 324, 22, juce::Justification::centredLeft);
    }
}

void EqGraph::mouseMove (const juce::MouseEvent& e)
{
    hoverX = (float) e.x;
    setMouseCursor (nodeAt (e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor);
}

void EqGraph::mouseDown (const juce::MouseEvent& e)
{
    dragging = nodeAt (e.position);
    if (dragging < 0)   // click on empty space: switch on the nearest switched-off band there
    {
        int best = -1;
        double bestD = 1e9;
        for (int i = 0; i < fx::Eq6::kBands; ++i)
        {
            auto b = view.st.trackEqBand (track, i);
            if (b.on) continue;
            const double d = std::abs (std::log (b.freq / xToF ((float) e.x)));
            if (d < bestD) bestD = d, best = i;
        }
        if (best < 0) return;
        view.st.beginEdit();
        auto b = view.st.trackEqBand (track, best);
        b.on = true;
        if (b.shape == Shape::LowCut || b.shape == Shape::HighCut) b.shape = Shape::Bell;
        b.freq = xToF ((float) e.x);
        b.gainDb = yToDb ((float) e.y);
        view.st.setTrackEqBand (track, best, b);
        dragging = best;
    }
    else
    {
        view.st.beginEdit();
        if (e.mods.isAltDown())   // Alt-click: back to 0 dB
        {
            auto b = view.st.trackEqBand (track, dragging);
            b.gainDb = 0;
            view.st.setTrackEqBand (track, dragging, b);
        }
    }
    selected = dragging;
    dragStartBand = view.st.trackEqBand (track, dragging);
    dragStartPos = e.position;
    if (selectionChanged) selectionChanged();
    repaint();
}

void EqGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    auto b = view.st.trackEqBand (track, dragging);
    const bool fine = e.mods.isShiftDown() || e.mods.isCtrlDown();
    if (fine)   // Shift / Ctrl: 1/10 of the movement, for exact settings
    {
        auto d = e.position - dragStartPos;
        b.freq = juce::jlimit (20.0, 20000.0, dragStartBand.freq * std::pow (1000.0, d.x * 0.1 / getWidth()));
        if (usesGain (b)) b.gainDb = juce::jlimit (-30.0, 30.0, dragStartBand.gainDb - d.y * 0.1 * range / (getHeight() * 0.5));
    }
    else
    {
        b.freq = xToF (e.position.x);
        if (usesGain (b)) b.gainDb = std::round (yToDb (e.position.y) * 10) / 10;
    }
    b.on = true;
    view.st.setTrackEqBand (track, dragging, b);
    hoverX = e.position.x;
    if (bandChanged) bandChanged();
    repaint();
}

void EqGraph::mouseUp (const juce::MouseEvent&)
{
    dragging = -1;
    if (view.changed) view.changed();
}

void EqGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int n = nodeAt (e.position);
    if (n < 0) return;
    view.st.beginEdit();
    auto b = view.st.trackEqBand (track, n);
    b.on = ! b.on;   // double-click a node: band on/off
    view.st.setTrackEqBand (track, n, b);
    if (bandChanged) bandChanged();
}

void EqGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    int n = nodeAt (e.position);
    if (n < 0) n = selected;
    if (n < 0) return;
    view.st.beginEdit();
    auto b = view.st.trackEqBand (track, n);
    b.q = juce::jlimit (0.1, 40.0, b.q * (w.deltaY > 0 ? 1.12 : 1 / 1.12));   // wheel: width (Q)
    view.st.setTrackEqBand (track, n, b);
    selected = n;
    if (selectionChanged) selectionChanged();
}

// ============================================================================ EqPanel

EqPanel::EqPanel (View& v, int t) : track (t), view (v), graph (v, t)
{
    addAndMakeVisible (graph);
    graph.selectionChanged = [this] { refresh(); };
    graph.bandChanged = [this] { refresh(); };
    title.setFont (font (15, true));
    addAndMakeVisible (title);
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (close);
    for (auto* b : { &on, &dynamic }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); b->onClick = [this] { apply(); }; }
    flat.onClick = [this] {
        view.st.beginEdit();
        for (int i = 0; i < fx::Eq6::kBands; ++i)
        {
            auto b = view.st.trackEqBand (track, i);
            b.on = false; b.gainDb = 0; b.dynamic = false;
            view.st.setTrackEqBand (track, i, b);
        }
        refresh();
    };
    addAndMakeVisible (flat);
    for (int s = 0; s <= (int) Shape::Tilt; ++s) shape.addItem (shapeName ((Shape) s), s + 1);
    for (int s : { 6, 12, 18, 24, 36, 48, 72, 96 }) slope.addItem (juce::String (s) + " dB/oct", s);
    place.addItem ("Stereo", 1); place.addItem ("Mid", 2); place.addItem ("Side", 3); place.addItem ("Left", 4); place.addItem ("Right", 5);
    for (auto* c : { &shape, &slope, &place }) { addAndMakeVisible (*c); c->onChange = [this] { apply(); }; }
    auto setup = [this] (juce::Slider& s, juce::Label& l, const char* name, double lo, double hi, double mid, const char* suffix) {
        s.setRange (lo, hi, 0.01);
        if (mid > 0) s.setSkewFactorFromMidPoint (mid);
        s.setTextValueSuffix (suffix);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 18);
        s.onValueChange = [this] { apply(); };
        l.setText (name, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (font (12));
        l.setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (s);
        addAndMakeVisible (l);
    };
    setup (freq, freqL, "Frequency", 20, 20000, 1000, " Hz");
    setup (gain, gainL, "Gain", -30, 30, 0, " dB");
    setup (q, qL, "Q (width)", 0.1, 40, 1.5, "");
    setup (thresh, threshL, "Threshold", -60, 0, 0, " dB");
    setup (range, rangeL, "Range", -24, 24, 0, " dB");
    refresh();
}

void EqPanel::refresh()
{
    updating = true;
    const int i = juce::jlimit (0, 5, graph.selected);
    auto b = view.st.trackEqBand (track, i);
    title.setText (juce::String::fromUTF8 ("EQ  \xc2\xb7  ") + (track == Studio::masterTrack ? juce::String ("Master") : juce::String (view.st.trackInfo (track).name)) + "  -  band " + juce::String (i + 1),
                   juce::dontSendNotification);
    title.setColour (juce::Label::textColourId, bandColour (i).brighter (0.2f));
    on.setToggleState (b.on, juce::dontSendNotification);
    dynamic.setToggleState (b.dynamic, juce::dontSendNotification);
    shape.setSelectedId ((int) b.shape + 1, juce::dontSendNotification);
    slope.setSelectedId (b.slope, juce::dontSendNotification);
    place.setSelectedId ((int) b.place + 1, juce::dontSendNotification);
    freq.setValue (b.freq, juce::dontSendNotification);
    gain.setValue (b.gainDb, juce::dontSendNotification);
    q.setValue (b.q, juce::dontSendNotification);
    thresh.setValue (b.threshold, juce::dontSendNotification);
    range.setValue (b.range, juce::dontSendNotification);
    const bool cut = b.shape == Shape::LowCut || b.shape == Shape::HighCut;
    slope.setVisible (cut);
    gain.setEnabled (! cut && b.shape != Shape::Notch && b.shape != Shape::BandPass);
    thresh.setVisible (b.dynamic); threshL.setVisible (b.dynamic);
    range.setVisible (b.dynamic); rangeL.setVisible (b.dynamic);
    updating = false;
    graph.repaint();
}

void EqPanel::apply()
{
    if (updating) return;
    const int i = juce::jlimit (0, 5, graph.selected);
    auto b = view.st.trackEqBand (track, i);
    b.on = on.getToggleState();
    b.dynamic = dynamic.getToggleState();
    b.shape = (Shape) (shape.getSelectedId() - 1);
    if (slope.getSelectedId() > 0) b.slope = slope.getSelectedId();
    b.place = (fx::Placement) (place.getSelectedId() - 1);
    b.freq = freq.getValue();
    b.gainDb = gain.getValue();
    b.q = q.getValue();
    b.threshold = thresh.getValue();
    b.range = range.getValue();
    view.st.beginEdit();
    view.st.setTrackEqBand (track, i, b);
    refresh();
}

void EqPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
}

void EqPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto head = r.removeFromTop (28);
    close.setBounds (head.removeFromRight (70));
    head.removeFromRight (8);
    flat.setBounds (head.removeFromRight (84));
    title.setBounds (head);
    r.removeFromTop (6);
    auto side = r.removeFromRight (330);
    graph.setBounds (r.withTrimmedRight (10));
    auto row = side.removeFromTop (28);
    on.setBounds (row.removeFromLeft (56)); row.removeFromLeft (6);
    shape.setBounds (row.removeFromLeft (124)); row.removeFromLeft (6);
    dynamic.setBounds (row);
    side.removeFromTop (6);
    row = side.removeFromTop (26);
    place.setBounds (row.removeFromLeft (124)); row.removeFromLeft (6);
    slope.setBounds (row.removeFromLeft (124));
    side.removeFromTop (8);
    auto knobs = side.removeFromTop (106);
    const int kw = knobs.getWidth() / 3;
    for (auto [s, l] : { std::pair { &freq, &freqL }, std::pair { &gain, &gainL }, std::pair { &q, &qL } })
    {
        auto k = knobs.removeFromLeft (kw);
        l->setBounds (k.removeFromTop (16));
        s->setBounds (k);
    }
    side.removeFromTop (4);
    knobs = side.removeFromTop (106);
    for (auto [s, l] : { std::pair { &thresh, &threshL }, std::pair { &range, &rangeL } })
    {
        auto k = knobs.removeFromLeft (kw);
        l->setBounds (k.removeFromTop (16));
        s->setBounds (k);
    }
}

} // namespace roomtone::ui
