#include "FxPanel.h"
#include "LoopBrowser.h"
#include <cmath>

namespace roomtone::ui {

// ============================================================================ BandStrip

BandStrip::BandStrip (View& v, int t, int e) : view (v), track (t), effect (e) { startTimerHz (20); }

int BandStrip::bands() const { return juce::jlimit (1, 6, (int) std::round (view.st.effectParam (track, effect, "bands"))); }

std::vector<double> BandStrip::splits() const
{
    std::vector<double> s;
    for (int i = 0; i < bands() - 1; ++i)
        s.push_back (view.st.effectParam (track, effect, "xo" + std::to_string (i + 1)));
    std::sort (s.begin(), s.end());
    return s;
}

void BandStrip::paint (juce::Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setColour (col::bg);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6);
    auto sp = splits();
    std::vector<float> edges { 0.0f };
    for (double f : sp) edges.push_back (fToX (f));
    edges.push_back (w);
    for (int b = 0; b < bands(); ++b)
    {
        juce::Rectangle<float> r (edges[(size_t) b], 0, edges[(size_t) b + 1] - edges[(size_t) b], h);
        const bool sel = b == selected;
        g.setColour (bandColour (b).withAlpha (sel ? 0.30f : 0.13f));
        g.fillRect (r.reduced (1, 1));
        // the band's meter: gain reduction (down from the top) or gain change
        const double m = view.st.effectMeterDb (track, effect, b);
        const float mh = (float) juce::jlimit (0.0, 1.0, std::abs (m) / 24.0) * (h - 22);
        g.setColour (bandColour (b).withAlpha (0.85f));
        if (m < 0) g.fillRect (r.getCentreX() - 5, 18.0f, 10.0f, mh);
        else g.fillRect (r.getCentreX() - 5, h - 4 - mh, 10.0f, mh);
        g.setColour (sel ? juce::Colours::white : col::text);
        g.setFont (font (12, sel));
        g.drawText ("Band " + juce::String (b + 1) + (std::abs (m) > 0.05 ? "  " + juce::String (m, 1) + " dB" : ""),
                    r.withHeight (18).toNearestInt(), juce::Justification::centred);
        const bool solo = view.st.effectParam (track, effect, bandParamId (b, "solo")) > 0.5;
        const bool byp = view.st.effectParam (track, effect, bandParamId (b, "bypass")) > 0.5;
        if (solo || byp)
        {
            g.setColour (solo ? col::solo : col::mute);
            g.drawText (solo ? "SOLO" : "BYPASS", r.withTrimmedTop (h - 18).toNearestInt(), juce::Justification::centred);
        }
    }
    g.setFont (font (11));
    for (size_t i = 0; i < sp.size(); ++i)
    {
        const float x = fToX (sp[i]);
        g.setColour (juce::Colours::white.withAlpha (draggingSplit == (int) i ? 1.0f : 0.7f));
        g.drawLine (x, 0, x, h, 2);
        g.setColour (col::text);
        g.drawText (sp[i] >= 1000 ? juce::String (sp[i] / 1000, 1) + "k" : juce::String ((int) sp[i]), (int) x - 30, (int) h - 16, 60, 14,
                    juce::Justification::centred);
    }
}

void BandStrip::mouseMove (const juce::MouseEvent& e)
{
    bool near = false;
    for (double f : splits()) near |= std::abs (fToX (f) - e.position.x) < 6;
    setMouseCursor (near ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
}

void BandStrip::mouseDown (const juce::MouseEvent& e)
{
    auto sp = splits();
    draggingSplit = -1;
    for (size_t i = 0; i < sp.size(); ++i)
        if (std::abs (fToX (sp[i]) - e.position.x) < 6) draggingSplit = (int) i;
    if (draggingSplit >= 0) { view.st.beginEdit(); return; }
    int b = 0;
    for (double f : sp) if (e.position.x > fToX (f)) ++b;
    selected = b;
    if (selectionChanged) selectionChanged();
    repaint();
}

void BandStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingSplit < 0) return;
    auto sp = splits();
    const double lo = draggingSplit > 0 ? sp[(size_t) draggingSplit - 1] * 1.25 : 30.0;
    const double hi = draggingSplit + 1 < (int) sp.size() ? sp[(size_t) draggingSplit + 1] / 1.25 : 18000.0;
    sp[(size_t) draggingSplit] = juce::jlimit (lo, hi, xToF (e.position.x));
    for (size_t i = 0; i < sp.size(); ++i)   // written back sorted
        view.st.setEffectParam (track, effect, "xo" + std::to_string (i + 1), std::round (sp[i]));
    repaint();
}

void BandStrip::mouseUp (const juce::MouseEvent&)
{
    if (draggingSplit >= 0 && view.changed) view.changed();
    draggingSplit = -1;
}

// ============================================================================ EffectEditor

EffectEditor::EffectEditor (View& v, int t, int e) : view (v), track (t), effect (e)
{
    auto fx = view.st.trackEffects (track);
    if (juce::isPositiveAndBelow (effect, (int) fx.size())) kind = fxKind (fx[(size_t) effect].kind);
    if (kind && kind->multiband)
    {
        strip = std::make_unique<BandStrip> (view, track, effect);
        strip->selectionChanged = [this] { refresh(); };
        addAndMakeVisible (*strip);
    }
    for (auto* l : { &bandTitle, &globalTitle })
    {
        l->setFont (font (12, true));
        l->setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (*l);
    }
    build();
    refresh();
}

std::string EffectEditor::idFor (const FxParam& p) const
{
    return p.perBand ? bandParamId (strip ? strip->selected : 0, p.id) : p.id;
}

void EffectEditor::build()
{
    if (! kind) return;
    if (! kind->presets.empty())
    {   // ready-made settings: set several controls at once
        auto c = std::make_unique<Control>();
        c->spec.id = "__presets";
        c->spec.label = "Presets";
        c->combo = std::make_unique<juce::ComboBox>();
        c->combo->setTextWhenNothingSelected ("Choose a preset...");
        for (size_t i = 0; i < kind->presets.size(); ++i) c->combo->addItem (kind->presets[i].first, (int) i + 1);
        auto* raw = c.get();
        c->combo->onChange = [this, raw] {
            if (updating) return;
            const int i = raw->combo->getSelectedId() - 1;
            if (! juce::isPositiveAndBelow (i, (int) kind->presets.size())) return;
            view.st.beginEdit();
            for (auto& [id, v] : kind->presets[(size_t) i].second) view.st.setEffectParam (track, effect, id, v);
            refresh();
        };
        addAndMakeVisible (*c->combo);
        c->label = std::make_unique<juce::Label> ("", "Presets");
        c->label->setFont (font (11.5f));
        c->label->setColour (juce::Label::textColourId, col::accent);
        addAndMakeVisible (*c->label);
        globalControls.push_back (std::move (c));
    }
    for (auto& p : kind->params)
    {
        if (p.id == "bands" || p.id.rfind ("xo", 0) == 0) { if (p.id != "bands") continue; }
        auto c = std::make_unique<Control>();
        c->spec = p;
        auto* raw = c.get();
        if (p.toggle)
        {
            c->button = std::make_unique<juce::TextButton> (p.label);
            c->button->setClickingTogglesState (true);
            c->button->setColour (juce::TextButton::buttonColourId, col::line);
            c->button->onClick = [this, raw] {
                if (updating) return;
                view.st.beginEdit();
                view.st.setEffectParam (track, effect, idFor (raw->spec), raw->button->getToggleState() ? 1 : 0);
                refresh();
            };
            addAndMakeVisible (*c->button);
        }
        else if (kind->id == "space" && p.id == "source")
        {   // the sidechain: which track to make room for (id = track + 2; 1 = none)
            c->combo = std::make_unique<juce::ComboBox>();
            c->combo->setTooltip ("The track this one makes room for (usually the vocal)");
            c->combo->addItem ("(choose a track)", 1);
            for (int t = 0; t < view.st.numTracks(); ++t)
                if (t != track) c->combo->addItem (view.st.trackInfo (t).name, t + 2);
            c->combo->onChange = [this, raw] {
                if (updating) return;
                view.st.setEffectSidechain (track, effect, raw->combo->getSelectedId() - 2);
            };
            addAndMakeVisible (*c->combo);
        }
        else if (! p.choices.empty())
        {
            c->combo = std::make_unique<juce::ComboBox>();
            for (size_t i = 0; i < p.choices.size(); ++i) c->combo->addItem (p.choices[i], (int) i + 1);
            c->combo->onChange = [this, raw] {
                if (updating) return;
                view.st.beginEdit();
                view.st.setEffectParam (track, effect, idFor (raw->spec), raw->combo->getSelectedId() - 1);
            };
            addAndMakeVisible (*c->combo);
        }
        else
        {
            c->slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
            const bool whole = p.id == "bands" || p.id == "bits";
            c->slider->setRange (p.lo, p.hi, whole ? 1.0 : 0.01);
            if (p.mid > 0 && p.mid > p.lo && p.mid < p.hi) c->slider->setSkewFactorFromMidPoint (p.mid);
            c->slider->setTextValueSuffix (p.unit);
            c->slider->setNumDecimalPlacesToDisplay (whole ? 0 : (p.hi - p.lo > 100 ? 0 : 1));
            c->slider->setDoubleClickReturnValue (true, p.def);
            c->slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
            c->slider->onDragStart = [this] { view.st.beginEdit(); };
            c->slider->onValueChange = [this, raw] {
                if (updating) return;
                if (! raw->slider->isMouseButtonDown()) view.st.beginEdit();
                view.st.setEffectParam (track, effect, idFor (raw->spec), raw->slider->getValue());
                if (raw->spec.id == "bands") { if (strip) { strip->selected = juce::jmin (strip->selected, (int) raw->slider->getValue() - 1); strip->repaint(); } }
            };
            c->label = std::make_unique<juce::Label> ("", p.label);
            c->label->setJustificationType (juce::Justification::centred);
            c->label->setFont (font (11.5f));
            c->label->setColour (juce::Label::textColourId, col::dim);
            addAndMakeVisible (*c->label);
            addAndMakeVisible (*c->slider);
        }
        if (c->combo && ! c->label)
        {   // lists get their name above them too
            c->label = std::make_unique<juce::Label> ("", p.label);
            c->label->setFont (font (11.5f));
            c->label->setColour (juce::Label::textColourId, col::dim);
            addAndMakeVisible (*c->label);
        }
        (p.perBand ? bandControls : globalControls).push_back (std::move (c));
    }
}

void EffectEditor::refresh()
{
    updating = true;
    const int b = strip ? strip->selected : 0;
    bandTitle.setText (strip ? "BAND " + juce::String (b + 1) : "", juce::dontSendNotification);
    bandTitle.setColour (juce::Label::textColourId, bandColour (b));
    globalTitle.setText (kind && kind->multiband ? "ALL BANDS" : "", juce::dontSendNotification);
    for (auto* list : { &bandControls, &globalControls })
        for (auto& c : *list)
        {
            const double v = view.st.effectParam (track, effect, idFor (c->spec));
            if (c->slider && ! c->slider->isMouseButtonDown()) c->slider->setValue (v, juce::dontSendNotification);
            if (c->button) c->button->setToggleState (v > 0.5, juce::dontSendNotification);
            if (c->spec.id == "__presets") continue;   // shows the last one chosen
            if (c->combo && kind->id == "space" && c->spec.id == "source")
                c->combo->setSelectedId (view.st.effectSidechain (track, effect) + 2, juce::dontSendNotification);
            else if (c->combo) c->combo->setSelectedId ((int) std::round (v) + 1, juce::dontSendNotification);
        }
    updating = false;
    if (strip) strip->repaint();
}

void EffectEditor::paint (juce::Graphics& g)
{
    if (! kind)
    {
        g.setColour (col::dim);
        g.drawText ("This effect was removed.", getLocalBounds(), juce::Justification::centred);
    }
}

void EffectEditor::resized()
{
    auto r = getLocalBounds();
    if (strip)
        strip->setBounds (r.removeFromTop (juce::jmin (92, r.getHeight() / 3)).reduced (0, 2));
    r.removeFromTop (4);
    auto layout = [] (std::vector<std::unique_ptr<Control>>& list, juce::Rectangle<int> area) {
        const int knobW = 88, rowH = area.getHeight();
        int x = area.getX();
        for (auto& c : list)
        {
            if (c->slider)
            {
                c->label->setBounds (x, area.getY(), knobW, 16);
                c->slider->setBounds (x, area.getY() + 16, knobW, juce::jmin (rowH - 16, 84));
                x += knobW + 4;
            }
        }
        int y = area.getY() + 4;
        for (auto& c : list)   // buttons and lists stacked after the knobs
        {
            if (c->button) { c->button->setBounds (x, y + 15, 150, 26); y += 46; }
            if (c->combo)
            {
                if (c->label) c->label->setBounds (x, y - 2, 220, 16);
                c->combo->setBounds (x, y + 15, 220, 26);
                y += 48;
            }
            if (y + 40 > area.getBottom()) { y = area.getY() + 4; x += 232; }
        }
    };
    if (strip)
    {
        auto bandArea = r.removeFromTop (juce::jmax (112, r.getHeight() / 2));
        bandTitle.setBounds (bandArea.removeFromLeft (92).withHeight (20));
        layout (bandControls, bandArea);
        r.removeFromTop (4);
        globalTitle.setBounds (r.removeFromLeft (92).withHeight (20));
        layout (globalControls, r);
    }
    else
        layout (globalControls, r.withHeight (juce::jmin (r.getHeight(), 150)));
}

// ============================================================================ FxPanel

namespace {
    struct ChainRow : juce::Component
    {
        ChainRow (juce::String n, bool canMove, bool bypassed) : name (n)
        {
            setRepaintsOnMouseActivity (true);
            if (canMove)
            {
                for (auto* b : { &up, &down, &remove, &power })
                {
                    b->setColour (juce::TextButton::buttonColourId, col::line);
                    addAndMakeVisible (*b);
                }
                power.setClickingTogglesState (true);
                power.setToggleState (! bypassed, juce::dontSendNotification);
                power.setColour (juce::TextButton::buttonOnColourId, col::play.darker (0.3f));
                power.setTooltip ("On / bypass");
                remove.setTooltip ("Remove");
            }
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (selected ? col::accent.withAlpha (0.35f) : isMouseOver() ? col::panel2.brighter (0.05f) : col::panel2);
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1), 5);
            g.setColour (power.isVisible() && ! power.getToggleState() ? col::dim : col::text);
            g.setFont (font (13, selected));
            g.drawText (name, 10, 0, getWidth() - 110, getHeight(), juce::Justification::centredLeft, true);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (4);
            remove.setBounds (r.removeFromRight (24)); r.removeFromRight (2);
            down.setBounds (r.removeFromRight (22)); r.removeFromRight (2);
            up.setBounds (r.removeFromRight (22)); r.removeFromRight (2);
            power.setBounds (r.removeFromRight (30));
        }
        void mouseDown (const juce::MouseEvent&) override { if (onSelect) onSelect(); }
        void mouseDrag (const juce::MouseEvent& e) override
        {   // drag an effect to change its place in the chain
            if (index < 0 || e.getDistanceFromDragStart() < 6) return;
            if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
                if (! c->isDragAndDropActive())
                    c->startDragging (juce::String ("fxrow:") + juce::String (index), this);
        }
        int index = -1;   // the effect's place in the chain (-1: the EQ, which stays first)
        juce::String name;
        bool selected = false;
        juce::TextButton up { "^" }, down { "v" }, remove { "x" }, power { "On" };
        std::function<void()> onSelect;
    };
}

FxPanel::FxPanel (View& v, int t) : track (t), view (v)
{
    title.setFont (font (15, true));
    title.setColour (juce::Label::textColourId, col::accent.brighter (0.2f));
    addAndMakeVisible (title);
    close.onClick = [this] { if (onClose) onClose(); };
    add.onClick = [this] { showAddMenu(); };
    addAndMakeVisible (close);
    addAndMakeVisible (add);
    rebuildList();
    select (0);
}

void FxPanel::rebuildList()
{
    rows.clear();
    auto fx = view.st.trackEffects (track);
    lastCount = (int) fx.size();
    auto* eqRow = new ChainRow ("EQ (6-band)", false, false);
    eqRow->onSelect = [this] { select (0); };
    rows.add (eqRow);
    addAndMakeVisible (eqRow);
    eqRow->setVisible (track > Studio::firstClipKey && track != Studio::masterTrack);   // a clip or the master: only the effects added to it
    for (int i = 0; i < (int) fx.size(); ++i)
    {
        auto* row = new ChainRow (juce::String (i + 2) + ".  " + juce::String (fx[(size_t) i].name), true, fx[(size_t) i].bypassed);
        row->index = i;
        row->setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        row->onSelect = [this, i] { select (i + 1); };
        row->power.onClick = [this, i, row] { view.st.setTrackEffectBypassed (track, i, ! row->power.getToggleState()); row->repaint(); };
        row->up.onClick = [this, i] { if (view.st.moveTrackEffect (track, i, i - 1)) { selectedItem = i; rebuildList(); select (selectedItem); } };
        row->down.onClick = [this, i] { if (view.st.moveTrackEffect (track, i, i + 1)) { selectedItem = i + 2; rebuildList(); select (selectedItem); } };
        row->remove.onClick = [this, i] {
            juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<FxPanel> (this), i] {
                if (! sp) return;
                sp->view.st.removeTrackEffect (sp->track, i);
                sp->rebuildList();
                sp->select (juce::jmin (sp->selectedItem, sp->lastCount));
                if (sp->view.changed) sp->view.changed();
            });
        };
        row->up.setEnabled (i > 0);
        row->down.setEnabled (i + 1 < (int) fx.size());
        rows.add (row);
        addAndMakeVisible (row);
    }
    resized();
}

int FxPanel::slotAt (int y) const
{
    int slot = 0;
    for (int i = 1; i < rows.size(); ++i)   // rows[0] is the EQ
        if (y > rows[i]->getBounds().getCentreY()) slot = i;
    return slot;
}

bool FxPanel::isInterestedInDragSource (const SourceDetails& d)
{
    auto s = d.description.toString();
    return s.startsWith ("fxrow:") || ! LoopBrowser::effectFor (d.description).empty();
}

void FxPanel::itemDragMove (const SourceDetails& d) { dropSlot = slotAt (d.localPosition.y); repaint(); }
void FxPanel::itemDragExit (const SourceDetails&) { dropSlot = -1; repaint(); }

void FxPanel::itemDropped (const SourceDetails& d)
{
    const int slot = slotAt (d.localPosition.y);
    dropSlot = -1;
    auto s = d.description.toString();
    int at = -1;
    if (s.startsWith ("fxrow:"))
    {
        const int from = s.substring (6).getIntValue();
        const int to = juce::jlimit (0, lastCount - 1, slot > from ? slot - 1 : slot);
        view.st.beginEdit();
        if (from != to && view.st.moveTrackEffect (track, from, to)) at = to;
        else at = from;
    }
    else
    {
        const int i = view.st.addTrackEffect (track, LoopBrowser::effectFor (d.description));
        if (i < 0) return;
        at = i;
        const int to = juce::jlimit (0, i, slot);
        while (at > to && view.st.moveTrackEffect (track, at, at - 1)) --at;
    }
    rebuildList();
    select (at + 1);
    if (view.changed) view.changed();
}

void FxPanel::paintOverChildren (juce::Graphics& g)
{
    if (dropSlot < 0 || rows.isEmpty()) return;
    const int y = dropSlot < rows.size() - 0 && dropSlot + 1 < rows.size() ? rows[dropSlot + 1]->getY() - 1 : rows.getLast()->getBottom() + 1;
    g.setColour (col::accent);
    g.fillRoundedRectangle ((float) rows[0]->getX(), (float) y - 2, (float) rows[0]->getWidth(), 4, 2);
}

void FxPanel::select (int item)
{
    selectedItem = juce::jlimit (0, lastCount, item);
    const bool noEq = track <= Studio::firstClipKey || track == Studio::masterTrack;
    if (selectedItem == 0 && lastCount > 0 && noEq)
        selectedItem = 1;   // a clip or the master has no EQ row: its first effect
    for (int i = 0; i < rows.size(); ++i)
        if (auto* r = dynamic_cast<ChainRow*> (rows[i])) { r->selected = i == selectedItem; r->repaint(); }
    if (editor) removeChildComponent (editor.get());
    if (selectedItem == 0 && noEq)
    {
        auto note = std::make_unique<juce::Label>();
        note->setText (track == Studio::masterTrack
                         ? "Effects here work on the whole mix. Press + Add effect (Master Session, a limiter, your plug-ins...)."
                         : "Effects here work on this clip only; the rest of the track is untouched. "
                           "Press + Add effect (reverb, delay, lo-fi, your plug-ins...). For EQ, use the track's FX button.", juce::dontSendNotification);
        note->setJustificationType (juce::Justification::topLeft);
        note->setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
        editor = std::move (note);
    }
    else if (selectedItem == 0)
    {
        auto eq = std::make_unique<EqPanel> (view, track);
        eq->setEmbedded();
        editor = std::move (eq);
    }
    else if (const auto k = view.st.trackEffects (track)[(size_t) selectedItem - 1]; k.kind == "lyricoreFull" || k.kind == "masterSession" || k.kind == "plugin")
    {   // Lyricore's (or your plug-in's) own screen opens in its window; here, a way back to it
        struct Open : juce::Component
        {
            Open (View& v, int t, int fx, const EffectInfo& k) : view (v)
            {
                button.onClick = [this, t, fx] { if (view.openEdition) view.openEdition (t, fx); };
                addAndMakeVisible (button);
                if (k.kind == "plugin")
                {
                    button.setButtonText ("Open " + juce::String (k.name));
                    text.setText (juce::String (k.name) + " (your plug-in): its own screen opens in a window. Bypass, reorder and "
                                  "remove it here like any effect; its settings are saved with the song.", juce::dontSendNotification);
                }
                else if (k.kind == "masterSession")
                {
                    button.setButtonText ("Open Master Session");
                    text.setText ("Master Session, the mastering suite: Analyze, EQ, Tone, Dynamics, Color and Finish pages, reference tracks, "
                                  "loudness targets and its presets, on its own screen. Put it last on the master track.", juce::dontSendNotification);
                }
                else
                text.setText ("Lyricore's full vocal suite: every module (EQ, de-esser, compressors, saturation, AutoPitch, cleanup, "
                              "delay, reverb), its presets and the Morph Wheel, on its own screen.", juce::dontSendNotification);
                text.setColour (juce::Label::textColourId, col::dim);
                text.setFont (font (13));
                text.setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (text);
            }
            void resized() override { button.setBounds (0, 8, 220, 40); text.setBounds (236, 6, getWidth() - 240, 60); }
            View& view;
            juce::TextButton button { "Open Lyricore" };
            juce::Label text;
        };
        editor = std::make_unique<Open> (view, track, selectedItem - 1, k);
        if (view.openEdition) view.openEdition (track, selectedItem - 1);
    }
    else
        editor = std::make_unique<EffectEditor> (view, track, selectedItem - 1);
    addAndMakeVisible (*editor);
    refresh();
    resized();
}

void FxPanel::showAddMenu()
{
    juce::PopupMenu m;
    std::map<std::string, juce::PopupMenu> groups;
    const auto& kinds = fxKinds();
    for (size_t i = 0; i < kinds.size(); ++i)
        groups[kinds[i].group].addItem ((int) i + 1, kinds[i].name);
    for (auto* g : { "Vocal", "Mix", "Mastering", "Dynamics", "Tone", "Character", "Space", "Modulation" })
        if (groups.count (g)) m.addSubMenu (g, groups[g]);
    // your own plug-ins, by maker
    std::vector<Studio::UserPlugin> mine;
    for (auto& u : Studio::userPlugins()) if (! u.instrument) mine.push_back (u);
    juce::PopupMenu yours;
    std::map<std::string, juce::PopupMenu> makers;
    for (size_t i = 0; i < mine.size(); ++i) makers[mine[i].maker.empty() ? "Other" : mine[i].maker].addItem (5000 + (int) i, mine[i].name);
    for (auto& [mk, sub] : makers) yours.addSubMenu (mk, sub);
    if (mine.empty()) yours.addItem (-1, "None found yet", false);
    yours.addSeparator();
    yours.addItem (4998, Studio::scanningUserPlugins() ? "Scanning..." : "Scan for plug-ins (VST3 / AUv3)", ! Studio::scanningUserPlugins());
#if ! JUCE_IOS
    yours.addItem (4999, "Add a VST3 folder and scan...");
#endif
    m.addSeparator();
    m.addSubMenu ("Your plug-ins", yours);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (add), [this, mine] (int r) {
        if (r <= 0) return;
        auto done = [sp = juce::Component::SafePointer<FxPanel> (this)] {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Your plug-ins", juce::String (Studio::userPluginScanStatus())
                + ".\n\nPick effects from + Add > Your plug-ins. Instruments go into Blenda's slots on an Instrument track.");
        };
        if (r == 4998) { Studio::scanUserPlugins (done); return; }
        if (r == 4999)
        {
            chooser = std::make_unique<juce::FileChooser> ("Choose a folder with VST3 plug-ins");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [done] (const juce::FileChooser& fc) {
                if (fc.getResult().isDirectory()) { Studio::addUserPluginFolder (fc.getResult().getFullPathName().toStdString()); Studio::scanUserPlugins (done); }
            });
            return;
        }
        const int i = r >= 5000 ? view.st.addTrackEffect (track, "plugin:" + mine[(size_t) r - 5000].id)
                                : view.st.addTrackEffect (track, fxKinds()[(size_t) r - 1].id);
        if (i < 0) return;
        rebuildList();
        select (i + 1);
        if (view.changed) view.changed();
    });
}

void FxPanel::refresh()
{
    title.setText (juce::String::fromUTF8 ("Effects  \xc2\xb7  ") + (track == Studio::masterTrack ? juce::String ("Master") : track <= Studio::firstClipKey ? juce::String ("this clip only")
                                                                                                    : juce::String (view.st.trackInfo (track).name)), juce::dontSendNotification);
    if ((int) view.st.trackEffects (track).size() != lastCount) { rebuildList(); select (selectedItem); return; }
    if (auto* e = dynamic_cast<EffectEditor*> (editor.get())) e->refresh();
    if (auto* e = dynamic_cast<EqPanel*> (editor.get())) e->refresh();
}

void FxPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
}

void FxPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto head = r.removeFromTop (28);
    close.setBounds (head.removeFromRight (70));
    title.setBounds (head);
    r.removeFromTop (6);
    auto list = r.removeFromLeft (250);
    r.removeFromLeft (10);
    for (auto* row : rows) if (row->isVisible()) row->setBounds (list.removeFromTop (34));
    list.removeFromTop (6);
    add.setBounds (list.removeFromTop (30));
    if (editor) editor->setBounds (r);
}

} // namespace roomtone::ui
