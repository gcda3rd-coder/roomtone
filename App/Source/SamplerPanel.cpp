#include "SamplerPanel.h"

namespace roomtone::ui {

SamplerPanel::SamplerPanel (View& v, int t) : track (t), view (v)
{
    title.setFont (font (15, true));
    title.setColour (juce::Label::textColourId, col::accent.brighter (0.2f));
    addAndMakeVisible (title);
    mode.addItem ("Play across the keys", 1);
    mode.addItem ("Slices at the hits (pads)", 2);
    mode.addItem ("16 equal slices (pads)", 3);
    mode.onChange = [this] {
        if (view.st.setSamplerMode (track, mode.getSelectedId() - 1)) refresh();
        if (view.changed) view.changed();
    };
    addAndMakeVisible (mode);
    tune.setRange (-24, 24, 1);
    tune.setDoubleClickReturnValue (true, 0);
    tune.setTooltip ("Tune: the sample up or down in semitones (double-click: back to 0). Slices stay on their pads, tuned.");
    tune.setColour (juce::Slider::rotarySliderFillColourId, col::accent);
    tune.onDragStart = [this] { view.st.beginEdit(); };
    tune.onValueChange = [this] {
        view.st.setSamplerTune (track, (int) tune.getValue());
        showKey();
        if (view.changed) view.changed();
    };
    addAndMakeVisible (tune);
    for (auto* l : { &tuneLabel, &keyLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        addAndMakeVisible (*l);
    }
    tuneLabel.setFont (font (12, true));
    keyLabel.setFont (font (12.5f, true));
    keyLabel.setColour (juce::Label::textColourId, col::accent.brighter (0.3f));
    close.onClick = [this] { if (onClose) onClose(); };
    load.onClick = [this] { if (onLoad) onLoad(); };
    addAndMakeVisible (close);
    addAndMakeVisible (load);
    for (int i = 0; i < 16; ++i) addAndMakeVisible (pads.add (new Pad (*this, i)));
    view.st.setLiveTrack (track);   // pads and keys play this sampler
    refresh();
    startTimerHz (20);
}

int SamplerPanel::padNote (int p) const
{
    return info.mode == 0 ? 48 + p : 36 + p;   // across the keys: C3 up; slices: one pad per slice from C2
}

void SamplerPanel::refresh()
{
    info = view.st.samplerInfo (track);
    title.setText (juce::String::fromUTF8 ("Sampler  \xc2\xb7  ") + juce::String (view.st.trackInfo (track).name) + "  -  "
                   + juce::File (info.file).getFileName(), juce::dontSendNotification);
    mode.setSelectedId (info.mode + 1, juce::dontSendNotification);
    tune.setValue (info.tune, juce::dontSendNotification);
    showKey();
    for (auto* p : pads) p->repaint();
    repaint();
}

void SamplerPanel::showKey()
{
    const int t = (int) tune.getValue();
    tuneLabel.setText ("Tune " + juce::String (t > 0 ? "+" : "") + juce::String (t) + " st", juce::dontSendNotification);
    const auto& a = info.analysis;
    const auto from = transposedName (a, 0), to = transposedName (a, t);
    keyLabel.setText (from.empty() ? juce::String ("key: not clear") : t == 0 ? juce::String (from) : juce::String (from) + juce::String::fromUTF8 (" \xe2\x86\x92 ") + juce::String (to),
                      juce::dontSendNotification);
    keyLabel.setTooltip (a.note >= 0 ? "The sample's note, and where the tune knob takes it"
                         : a.keyRoot >= 0 ? "The sample's key, and where the tune knob takes it" : "Roomtune couldn't hear a clear key or note in this sample");
}

void SamplerPanel::timerCallback()
{
    if (lit >= 0 && juce::Time::getMillisecondCounterHiRes() > litUntil) { lit = -1; repaint (waveArea); }
}

void SamplerPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
    auto w = waveArea.toFloat();
    g.setColour (col::bg);
    g.fillRoundedRectangle (w, 6);
    if (info.file.empty() || info.length <= 0) return;
    const int pps = 200;
    auto& pk = view.st.peaks (info.file, pps);
    const float mid = w.getCentreY(), half = w.getHeight() * 0.45f;
    // slices: alternate shading, the lit one brighter
    if (info.mode > 0)
        for (size_t i = 0; i < info.slices.size(); ++i)
        {
            const float a = w.getX() + (float) (info.slices[i] / info.length) * w.getWidth();
            const float b = w.getX() + (float) ((i + 1 < info.slices.size() ? info.slices[i + 1] : info.length) / info.length) * w.getWidth();
            g.setColour (col::accent.withAlpha ((int) i == lit ? 0.35f : (i % 2 ? 0.06f : 0.12f)));
            g.fillRect (a, w.getY(), b - a, w.getHeight());
            g.setColour (col::text.withAlpha (0.8f));
            g.setFont (font (11, true));
            g.drawText (juce::String ((int) i + 1), (int) a + 4, (int) w.getY() + 3, 30, 14, juce::Justification::centredLeft);
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.drawVerticalLine ((int) a, w.getY(), w.getBottom());
        }
    g.setColour (col::accent.brighter (0.4f));
    for (int x = (int) w.getX(); x < (int) w.getRight(); ++x)
    {
        const double t0 = (x - w.getX()) / w.getWidth() * info.length, t1 = (x + 1 - w.getX()) / w.getWidth() * info.length;
        float m = 0;
        for (int i = (int) (t0 * pps); i < juce::jmin ((int) pk.size(), (int) (t1 * pps) + 1); ++i) m = juce::jmax (m, pk[(size_t) i]);
        if (m > 0.002f) g.drawVerticalLine (x, mid - m * half, mid + m * half);
    }
    g.setColour (col::dim);
    g.setFont (font (11.5f));
    g.drawText (info.mode == 0 ? "Plays across the keys: C4 plays the sample as recorded. Pads: C3 to D#4."
                               : "Each slice is on a pad (C2 up). Draw them in an instrument region (piano roll) or play pads and record.",
                getLocalBounds().removeFromBottom (18).reduced (10, 0), juce::Justification::centredLeft);
}

void SamplerPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    r.removeFromBottom (16);
    auto head = r.removeFromTop (28);
    close.setBounds (head.removeFromRight (70)); head.removeFromRight (8);
    load.setBounds (head.removeFromRight (120)); head.removeFromRight (8);
    mode.setBounds (head.removeFromRight (220)); head.removeFromRight (8);
    title.setBounds (head);
    r.removeFromTop (8);
    auto padArea = r.removeFromRight (juce::jmin (330, r.getWidth() / 2));
    r.removeFromRight (10);
    auto knob = r.removeFromLeft (150);
    r.removeFromLeft (8);
    tuneLabel.setBounds (knob.removeFromTop (18));
    keyLabel.setBounds (knob.removeFromBottom (20));
    tune.setBounds (knob.withSizeKeepingCentre (juce::jmin (knob.getWidth(), knob.getHeight()), juce::jmin (knob.getWidth(), knob.getHeight())));
    waveArea = r;
    const int ps = juce::jmin (padArea.getWidth() / 4, padArea.getHeight() / 4);
    for (int i = 0; i < 16; ++i)   // 4 x 4, pad 1 bottom-left like a drum machine
        pads[i]->setBounds (padArea.getX() + (i % 4) * ps, padArea.getY() + (3 - i / 4) * ps, ps - 4, ps - 4);
}

void SamplerPanel::Pad::paint (juce::Graphics& g)
{
    const bool has = owner.info.mode == 0 || index < (int) owner.info.slices.size();
    g.setColour (down ? col::accent : has ? col::panel2.brighter (0.06f) : col::panel2.darker (0.2f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
    g.setColour (has ? col::text : col::dim);
    g.setFont (font (13, true));
    g.drawText (juce::String (index + 1), getLocalBounds().reduced (6), juce::Justification::topLeft);
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = owner.padNote (index);
    g.setColour (col::dim);
    g.setFont (font (10.5f));
    g.drawText (juce::String (names[n % 12]) + juce::String (n / 12 - 1), getLocalBounds().reduced (6), juce::Justification::bottomRight);
}

void SamplerPanel::Pad::mouseDown (const juce::MouseEvent& e)
{
    down = true;
    repaint();
    const int vel = juce::jlimit (30, 127, (int) (60 + 67 * (1 - e.position.y / juce::jmax (1, getHeight()))));   // higher on the pad = harder
    owner.view.st.playNote (owner.padNote (index), vel);
    if (owner.info.mode > 0) { owner.lit = index; owner.litUntil = juce::Time::getMillisecondCounterHiRes() + 400; owner.repaint (owner.waveArea); }
}

void SamplerPanel::Pad::mouseUp (const juce::MouseEvent&)
{
    down = false;
    repaint();
    owner.view.st.playNote (owner.padNote (index), 0);
}

} // namespace roomtone::ui
