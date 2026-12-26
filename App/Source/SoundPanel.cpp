#include "SoundPanel.h"
#include "blenda/params/Params.h"
#include "blenda/engine/Engines.h"
#include "BlendaPlugin.h"

namespace roomtone::ui {

namespace bp = blenda::params;

// ------------------------------------------------------------------ the wheel
MorphWheel::MorphWheel() { setRepaintsOnMouseActivity (false); }

juce::Rectangle<float> MorphWheel::circle() const
{
    auto r = getLocalBounds().toFloat().reduced (48, 24);
    const float d = juce::jmin (r.getWidth(), r.getHeight());
    return r.withSizeKeepingCentre (d, d);
}

juce::Point<float> MorphWheel::toWheel (juce::Point<float> p) const
{
    auto c = circle();
    juce::Point<float> v ((p.x - c.getCentreX()) / (c.getWidth() * 0.5f), (c.getCentreY() - p.y) / (c.getHeight() * 0.5f));
    const float r = v.getDistanceFromOrigin();
    return r > 1.f ? v / r : v;
}

void MorphWheel::paint (juce::Graphics& g)
{
    auto c = circle();
    const auto ctr = c.getCentre();
    const float R = c.getWidth() * 0.5f;
    // six coloured sectors, brighter toward the rim
    const juce::Colour cols[] = { juce::Colour (0xfff5d76e), juce::Colour (0xff5fb6f5), juce::Colour (0xff8b7cf6),
                                  juce::Colour (0xfff2a65a), juce::Colour (0xffef5a6f), juce::Colour (0xff58d58f) };
    for (int k = 0; k < BlendaPlugin::kMorphDirections; ++k)
    {
        const float a = juce::degreesToRadians (90.f - 60.f * (float) k);   // juce angles: clockwise from 12 o'clock
        juce::Path p;
        p.addPieSegment (c, a - juce::MathConstants<float>::pi / 6, a + juce::MathConstants<float>::pi / 6, 0.f);
        g.setGradientFill (juce::ColourGradient (col::panel2, ctr.x, ctr.y, cols[k].withAlpha (0.55f),
                                                 ctr.x + R * std::sin (a), ctr.y - R * std::cos (a), true));
        g.fillPath (p);
        const float lx = ctr.x + (R + 14) * std::sin (a), ly = ctr.y - (R + 14) * std::cos (a);
        g.setColour (cols[k].brighter (0.3f));
        g.setFont (font (12.f, true));
        g.drawText (BlendaPlugin::morphDirectionName (k), juce::Rectangle<float> (lx - 34, ly - 8, 68, 16), juce::Justification::centred);
    }
    g.setColour (col::line.brighter (0.2f));
    g.drawEllipse (c, 1.5f);
    g.drawEllipse (c.reduced (R * 0.5f), 1.f);
    g.fillEllipse (juce::Rectangle<float> (5, 5).withCentre (ctr));
    // the dot
    const juce::Point<float> d (ctr.x + pos.x * R, ctr.y - pos.y * R);
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.drawLine (ctr.x, ctr.y, d.x, d.y, 1.5f);
    g.setColour (juce::Colours::white);
    g.fillEllipse (juce::Rectangle<float> (16, 16).withCentre (d));
    g.setColour (col::accent);
    g.drawEllipse (juce::Rectangle<float> (16, 16).withCentre (d), 2.f);
}

void MorphWheel::mouseDown (const juce::MouseEvent& e)
{
    if (onDragStart) onDragStart();
    mouseDrag (e);
}

void MorphWheel::mouseDrag (const juce::MouseEvent& e)
{
    pos = toWheel (e.position);
    repaint();
    if (onMove) onMove (pos);
}

void MorphWheel::mouseDoubleClick (const juce::MouseEvent&)
{
    if (onDragStart) onDragStart();
    pos = {};
    repaint();
    if (onMove) onMove (pos);
}

// ------------------------------------------------------------------ knobs and choices bound to a parameter
namespace {
struct FmtSlider : juce::Slider
{
    std::function<juce::String (double)> fmt;
    juce::String getTextFromValue (double v) override { return fmt ? fmt (v) : juce::Slider::getTextFromValue (v); }
};

struct Knob : juce::Component
{
    Knob (const juce::String& name)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 15);
        slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (slider);
        label.setText (name, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (font (11.f));
        label.setColour (juce::Label::textColourId, col::dim);
        label.setMinimumHorizontalScale (0.6f);
        addAndMakeVisible (label);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromTop (14));
        slider.setBounds (r);
    }
    FmtSlider slider;
    juce::Label label;
};

struct Choice : juce::Component
{
    Choice (const juce::String& name)
    {
        label.setText (name, juce::dontSendNotification);
        label.setFont (font (11.f));
        label.setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (label);
        addAndMakeVisible (box);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        label.setBounds (r.removeFromTop (14));
        box.setBounds (r.removeFromTop (26));
    }
    juce::ComboBox box;
    juce::Label label;
};

constexpr int knobW = 58, knobH = 72, choiceW = 104, choiceH = 44;
}

void SoundPanel::addKnob (Section& sec, const std::string& id, const juce::String& label)
{
    const int i = bp::indexOfId (id.c_str());
    if (i < 0) return;
    const auto& d = bp::defOf (i);
    auto* k = new Knob (label.isNotEmpty() ? label : juce::String (d.name));
    owned.add (k);
    auto& s = k->slider;
    s.setRange (d.minValue, d.maxValue, d.discrete() ? 1.0 : 0.0);
    if (d.scale == bp::Scale::Log) s.setSkewFactorFromMidPoint (std::sqrt (std::max (1e-3, (double) d.minValue) * d.maxValue));
    s.fmt = [dp = &d] (double v) {
        char b[32];
        bp::format (*dp, (float) v, b, sizeof (b));
        juce::String t (b);
        if (t.containsOnly ("-0123456789.") && t.fromFirstOccurrenceOf (".", false, false).length() > 2)   // a bare number: 2 decimals
            t = juce::String (v, std::abs (v) >= 10 ? 1 : 2);
        if (t.containsOnly ("-0.")) t = "0";
        return t;
    };
    s.setValue (view.st.soundParam (track, id), juce::dontSendNotification);
    s.updateText();
    s.setDoubleClickReturnValue (true, d.defaultValue);
    s.onDragStart = [this] { view.st.beginEdit(); };
    s.onValueChange = [this, id, &s] {
        if (! s.isMouseButtonDown()) view.st.beginEdit();   // typed or double-clicked: its own undo step
        view.st.setSoundParam (track, id, (float) s.getValue());
    };
    s.setTooltip (d.name);
    addAndMakeVisible (k);
    sec.items.add (k);
    bound.push_back ({ k, id });
}

void SoundPanel::addChoice (Section& sec, const std::string& id, const juce::String& label)
{
    const int i = bp::indexOfId (id.c_str());
    if (i < 0) return;
    const auto& d = bp::defOf (i);
    auto* c = new Choice (label.isNotEmpty() ? label : juce::String (d.name));
    owned.add (c);
    for (int n = 0; n < d.numChoices(); ++n) c->box.addItem (d.choices[n], n + 1);
    c->box.setSelectedId ((int) view.st.soundParam (track, id) - (int) d.minValue + 1, juce::dontSendNotification);
    const bool structural = id.find (".engine") != std::string::npos;
    c->box.onChange = [this, id, c, minV = d.minValue, structural] {
        view.st.beginEdit();
        view.st.setSoundParam (track, id, (float) (c->box.getSelectedId() - 1) + minV);
        if (structural) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<SoundPanel> (this)] { if (sp) sp->rebuild(); });
    };
    addAndMakeVisible (c);
    sec.items.add (c);
    bound.push_back ({ c, id });
}

SoundPanel::SoundPanel (View& v, int t) : track (t), view (v)
{
    title.setFont (font (15, true));
    title.setColour (juce::Label::textColourId, col::accent.brighter (0.2f));
    addAndMakeVisible (title);
    for (auto* b : { &close, &change, &reset, &full }) addAndMakeVisible (b);
    close.onClick = [this] { if (onClose) onClose(); };
    change.onClick = [this] {
        if (view.chooseSound)
            view.chooseSound ([sp = juce::Component::SafePointer<SoundPanel> (this)] (std::string path) {
                if (! sp) return;
                if (sp->view.st.setTrackSound (sp->track, path)) { sp->refresh(); if (sp->view.changed) sp->view.changed(); }
            });
    };
    reset.setTooltip ("Back to the sound as you chose it: your edits and the wheel are undone (Undo brings them back)");
    reset.onClick = [this] { view.st.resetSoundEdits (track); refresh(); if (view.changed) view.changed(); };
    full.setTooltip ("Open this sound in full Blenda: every setting, plug-ins in its layers");
    full.onClick = [this] { if (view.st.openInFullBlenda (track) && view.openEdition) view.openEdition (track, -1); };
    for (int l = 0; l < bp::kNumLayers; ++l)
    {
        auto* b = layerTabs.add (new juce::TextButton ("Layer " + juce::String (l + 1)));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (4711);
        b->onClick = [this, l] { if (layer != l) { layer = l; rebuild(); } };
        addAndMakeVisible (b);
    }
    layerOn.onClick = [this] {
        view.st.beginEdit();
        view.st.setSoundParam (track, lid ("on"), layerOn.getToggleState() ? 1.f : 0.f);
        rebuild();
    };
    addAndMakeVisible (layerOn);
    source.onChange = [this] {
        const int i = source.getSelectedId() - 1;
        if (i < 0 || i >= (int) sourceNames.size()) return;
        view.st.setSoundLayerSource (track, layer, sourceNames[(size_t) i]);
    };
    source.setTooltip ("The recorded instrument (or grain table) this layer plays");
    addAndMakeVisible (source);
    wheel.onDragStart = [this] { view.st.beginEdit(); };
    wheel.onMove = [this] (juce::Point<float> p) { view.st.setSoundMorph (track, p.x, p.y); };
    addAndMakeVisible (wheel);
    wheelLabel.setText ("Morph: drag toward a character, double-click for the plain sound", juce::dontSendNotification);
    wheelLabel.setFont (font (11.f));
    wheelLabel.setJustificationType (juce::Justification::centred);
    wheelLabel.setColour (juce::Label::textColourId, col::dim);
    addAndMakeVisible (wheelLabel);
    view.st.setLiveTrack (track);   // the keys play this sound while editing
    refresh();
}

void SoundPanel::refresh()
{
    for (int l = 0; l < layerTabs.size(); ++l)
    {
        const bool on = view.st.soundParam (track, "l" + std::to_string (l + 1) + ".on") > 0.5f;
        layerTabs[l]->setButtonText ("Layer " + juce::String (l + 1) + (on ? "" : " (off)"));
        layerTabs[l]->setToggleState (l == layer, juce::dontSendNotification);
    }
    title.setText (juce::String::fromUTF8 ("Sound  \xc2\xb7  ") + juce::String (view.st.trackInfo (track).name) + "  -  "
                   + juce::String (view.st.trackSound (track)) + (view.st.soundEdited (track) ? "  (edited)" : ""), juce::dontSendNotification);
    auto m = view.st.soundMorph (track);
    wheel.setPosition ({ m.first, m.second });
    rebuild();
}

void SoundPanel::rebuild()
{
    for (auto& s : sections) for (auto* c : s.items) removeChildComponent (c);
    sections.clear();
    bound.clear();
    owned.clear();
    const bool on = view.st.soundParam (track, lid ("on")) > 0.5f;
    layerOn.setToggleState (on, juce::dontSendNotification);
    const int eng = (int) view.st.soundParam (track, lid ("engine"));

    Section snd { "Sound", {}, {} };
    addChoice (snd, lid ("engine"), "Engine");
    addKnob (snd, lid ("volume"), "Volume");
    addKnob (snd, lid ("pan"), "Pan");
    addKnob (snd, lid ("transpose"), "Transpose");
    addKnob (snd, lid ("fine"), "Fine");
    addKnob (snd, lid ("glide"), "Glide");
    sections.push_back (snd);

    // the sound source: recorded instruments for the Sample and Granular engines
    source.clear (juce::dontSendNotification);
    sourceNames.clear();
    if (eng == blenda::engine::kSample || eng == blenda::engine::kGranular)
    {
        if (eng == blenda::engine::kGranular)
            for (int i = 0; i < blenda::engine::numGrainTables(); ++i)
                sourceNames.push_back (std::string ("table:") + blenda::engine::grainTableName (i));
        for (auto& n : Studio::sampleInstruments()) sourceNames.push_back (n);
        const auto cur = view.st.soundLayerSource (track, layer);
        for (int i = 0; i < (int) sourceNames.size(); ++i)
        {
            auto n = juce::String (sourceNames[(size_t) i]);
            source.addItem (n.startsWith ("table:") ? "Grains: " + n.substring (6) : n, i + 1);
            if (sourceNames[(size_t) i] == cur) source.setSelectedId (i + 1, juce::dontSendNotification);
        }
    }
    source.setVisible (! sourceNames.empty());

    if (eng == blenda::engine::kAnalog)
    {
        Section osc { "Oscillators", {}, {} };
        addChoice (osc, lid ("o1.wave"), "Osc 1");
        addKnob (osc, lid ("o1.oct"), "Octave");
        addKnob (osc, lid ("o1.pw"), "Shape");
        addKnob (osc, lid ("o1.level"), "Level");
        addChoice (osc, lid ("o2.wave"), "Osc 2");
        addKnob (osc, lid ("o2.semi"), "Semi");
        addKnob (osc, lid ("o2.fine"), "Detune");
        addKnob (osc, lid ("o2.level"), "Level");
        addKnob (osc, lid ("fm"), "Cross mod");
        addKnob (osc, lid ("sub.level"), "Sub");
        addKnob (osc, lid ("noise"), "Noise");
        addKnob (osc, lid ("unison"), "Unison");
        addKnob (osc, lid ("uni.detune"), "Uni detune");
        addKnob (osc, lid ("drift"), "Drift");
        sections.push_back (osc);
    }
    else
    {
        Section e { juce::String (bp::kEngine[juce::jlimit (0, 7, eng)]) + " engine", {}, {} };
        for (int k = 0; k < 8; ++k)
            addKnob (e, lid (("e" + std::to_string (k + 1)).c_str()), blenda::engine::engineControlName (eng, k));
        addKnob (e, lid ("unison"), "Unison");
        addKnob (e, lid ("uni.detune"), "Uni detune");
        sections.push_back (e);
    }
    Section flt { "Filter", {}, {} };
    addChoice (flt, lid ("f.type"), "Type");
    addKnob (flt, lid ("f.cutoff"), "Cutoff");
    addKnob (flt, lid ("f.res"), "Resonance");
    addKnob (flt, lid ("f.env"), "Env amount");
    addKnob (flt, lid ("f.drive"), "Drive");
    addKnob (flt, lid ("f.key"), "Key track");
    sections.push_back (flt);
    Section amp { "Amp envelope", {}, {} };
    for (auto [p, n] : { std::pair { "a.att", "Attack" }, { "a.dec", "Decay" }, { "a.sus", "Sustain" }, { "a.rel", "Release" } })
        addKnob (amp, lid (p), n);
    addKnob (amp, lid ("velAmp"), "Velocity");
    sections.push_back (amp);
    Section fe { "Filter envelope", {}, {} };
    for (auto [p, n] : { std::pair { "fe.att", "Attack" }, { "fe.dec", "Decay" }, { "fe.sus", "Sustain" }, { "fe.rel", "Release" } })
        addKnob (fe, lid (p), n);
    sections.push_back (fe);
    Section lfo { "LFO", {}, {} };
    addChoice (lfo, lid ("lfo1.shape"), "Shape");
    addKnob (lfo, lid ("lfo1.rate"), "Rate");
    addKnob (lfo, lid ("lfo1.pitch"), "Vibrato");
    addKnob (lfo, lid ("lfo1.amp"), "Tremolo");
    addKnob (lfo, lid ("lfo1.cutoff"), "To cutoff");
    sections.push_back (lfo);
    Section fx { "Effects", {}, {} };
    addChoice (fx, lid ("fx1.type"), "FX 1");
    addKnob (fx, lid ("fx1.p1"), "Amount");
    addKnob (fx, lid ("fx1.mix"), "Mix");
    addChoice (fx, lid ("fx2.type"), "FX 2");
    addKnob (fx, lid ("fx2.p1"), "Amount");
    addKnob (fx, lid ("fx2.mix"), "Mix");
    addKnob (fx, lid ("send1"), "Reverb");
    addKnob (fx, lid ("send2"), "Delay");
    sections.push_back (fx);
    Section mac { "Macros (whole sound)", {}, {} };
    for (int m = 0; m < 8; ++m)
    {
        addKnob (mac, "macro" + std::to_string (m + 1), view.st.soundMacroName (track, m));
        if (! view.st.soundMacroUsed (track, m)) mac.items.getLast()->setAlpha (0.45f);
    }
    addKnob (mac, "rev.size", "Room size");
    addKnob (mac, "master.volume", "Master");
    sections.push_back (mac);
    for (auto& s : sections)
        for (auto* c : s.items)
            if (! (&s == &sections.back()) && ! on && c != nullptr) c->setAlpha (0.5f);   // a layer that's off: dimmed
    resized();
    for (auto& b : bound)   // the knobs' text once they are on screen (a knob created at 0 keeps its first text otherwise)
        if (auto* k = dynamic_cast<Knob*> (b.c)) { k->slider.setValue (k->slider.getValue() + 1.0, juce::dontSendNotification);
                                                   k->slider.setValue (view.st.soundParam (track, b.id), juce::dontSendNotification); }
    repaint();
}

void SoundPanel::resized()
{
    if (getWidth() < 200 || getHeight() < 120) return;   // not laid out yet
    auto r = getLocalBounds().reduced (10, 6);
    auto top = r.removeFromTop (30);
    close.setBounds (top.removeFromRight (70).reduced (2));
    full.setBounds (top.removeFromRight (100).reduced (2));
    reset.setBounds (top.removeFromRight (100).reduced (2));
    change.setBounds (top.removeFromRight (130).reduced (2));
    title.setBounds (top.removeFromLeft (juce::jmin (420, top.getWidth() / 2)));
    r.removeFromTop (4);
    auto tabs = r.removeFromTop (28);
    for (auto* b : layerTabs) b->setBounds (tabs.removeFromLeft (100).reduced (2, 1));
    layerOn.setBounds (tabs.removeFromLeft (100).reduced (4, 1));
    if (source.isVisible()) source.setBounds (tabs.removeFromLeft (260).reduced (2, 1));
    r.removeFromTop (6);
    // the wheel on the right
    const int wheelW = juce::jlimit (200, 300, r.getHeight());
    auto w = r.removeFromRight (wheelW);
    wheelLabel.setBounds (w.removeFromBottom (16));
    wheel.setBounds (w);
    r.removeFromRight (8);
    // the sections flow left to right, wrapping into rows
    int x = r.getX(), y = r.getY(), rowH = 0;
    for (auto& s : sections)
    {
        int width = 0;
        for (auto* c : s.items) width += dynamic_cast<Choice*> (c) ? choiceW : knobW;
        width = juce::jmin (width + 8, r.getWidth());
        const int perRowH = knobH + 18;
        const int rows = juce::jmax (1, (width + juce::jmax (1, r.getWidth()) - 1) / juce::jmax (1, r.getWidth()));
        if (x + width > r.getRight() && x > r.getX()) { x = r.getX(); y += rowH + 4; rowH = 0; }
        s.area = { x, y, width, perRowH * rows };
        int cx = x + 4, cy = y + 16;
        for (auto* c : s.items)
        {
            const bool ch = dynamic_cast<Choice*> (c) != nullptr;
            const int cw = ch ? choiceW : knobW;
            if (cx + cw > x + width) { cx = x + 4; cy += knobH + 4; }
            c->setBounds (cx, cy + (ch ? 10 : 0), cw - 4, ch ? choiceH : knobH);
            cx += cw;
        }
        x += width + 6;
        rowH = juce::jmax (rowH, s.area.getHeight());
    }
}

void SoundPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
    for (auto& s : sections)
    {
        g.setColour (col::panel2);
        g.fillRoundedRectangle (s.area.toFloat(), 6);
        g.setColour (col::dim);
        g.setFont (font (11.f, true));
        g.drawText (s.title.toUpperCase(), s.area.reduced (8, 2).removeFromTop (14), juce::Justification::left);
    }
}

} // namespace roomtone::ui
