#include "PadsPanel.h"
#include <set>

namespace roomtone::ui {

static const juce::Colour kBankColour[4] = { juce::Colour (0xff8a7cf0), juce::Colour (0xff4fc3c9), juce::Colour (0xfff2a65a), juce::Colour (0xffe8607a) };
// computer keys for the 16 pads, laid out like the pads (bottom row = pads 1-4)
static const char kKeys[16] = { 'z', 'x', 'c', 'v', 'a', 's', 'd', 'f', 'q', 'w', 'e', 'r', '1', '2', '3', '4' };

PadsPanel::PadsPanel (View& v, int t) : track (t), view (v)
{
    title.setFont (font (15, true));
    title.setColour (juce::Label::textColourId, col::accent.brighter (0.2f));
    addAndMakeVisible (title);
    for (int i = 0; i < 16; ++i) addAndMakeVisible (pads.add (new Pad (*this, i)));
    for (int b = 0; b < 4; ++b)
    {
        banks[b].setClickingTogglesState (false);
        banks[b].setColour (juce::TextButton::buttonOnColourId, kBankColour[b].darker (0.2f));
        banks[b].setTooltip ("Bank " + juce::String::charToString ((juce::juce_wchar) ('A' + b)) + ": pads " + juce::String (b * 16 + 1) + "-" + juce::String (b * 16 + 16));
        banks[b].onClick = [this, b] { setBank (b); };
        addAndMakeVisible (banks[b]);
    }
    sampleBtn.setColour (juce::TextButton::buttonColourId, col::record.darker (0.35f));
    sampleBtn.setColour (juce::TextButton::buttonOnColourId, col::record);
    sampleBtn.setTooltip ("Record a sound from the input onto the selected pad. Press again to stop - silence is trimmed for you.");
    sampleBtn.onClick = [this] { sample(); };
    resample.setTooltip ("Put the song (or its loop range) onto the selected pad");
    resample.onClick = [this] {
        juce::MouseCursor::showWaitCursor();
        const auto f = view.st.resampleSong (track, selected);
        juce::MouseCursor::hideWaitCursor();
        if (f.empty()) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Resample", "There's nothing playing in the song yet.");
        refresh();
    };
    loadBtn.onClick = [this] { chooseFile (selected); };
    chop.setTooltip ("Cut the selected pad's sound into pieces, one per pad, from this pad on");
    chop.onClick = [this] {
        const auto p = view.st.pad (track, selected);
        if (p.file.empty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Chop", "Put a sound on this pad first."); return; }
        juce::PopupMenu m;
        m.addSectionHeader ("Chop onto the pads from pad " + juce::String (selected + 1));
        m.addItem (1, "At the hits (drums, a loop)");
        m.addItem (2, "Into 8 equal parts");
        m.addItem (3, "Into 16 equal parts");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (chop), [this, file = p.file] (int r) {
            if (r <= 0) return;
            const int n = view.st.chopToPads (track, file, selected, r - 1);
            if (n > 0 && view.changed) view.changed();
            refresh();
        });
    };
    close.onClick = [this] { if (onClose) onClose(); };
    for (auto* b : { &resample, &loadBtn, &chop, &close }) addAndMakeVisible (*b);
    addAndMakeVisible (sampleBtn);
    auto ins = view.st.audioInputs();
    for (int i = 0; i < (int) ins.size(); ++i) input.addItem (ins[(size_t) i], i + 1);
    if (ins.empty()) input.addItem ("No input - Menu > Audio settings", 1);
    input.setSelectedId (view.st.trackInput (track) + 1, juce::dontSendNotification);
    input.setTooltip ("Where Sample records from");
    addAndMakeVisible (input);

    padName.setFont (font (14, true));
    addAndMakeVisible (padName);
    addAndMakeVisible (wave);
    auto knob = [this] (juce::Slider& s, juce::Label& l, const char* name, double lo, double hi, double def, const char* unit, double step) {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
        s.setRange (lo, hi, step);
        s.setDoubleClickReturnValue (true, def);
        s.setTextValueSuffix (unit);
        s.onDragStart = [this] { view.st.beginEdit(); };
        addAndMakeVisible (s);
        l.setText (name, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (font (11.5f));
        l.setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (l);
    };
    knob (pitch, pitchL, "Tune", -24, 24, 0, " st", 1);   // in semitones; the key it's in shows beside
    knob (volume, volumeL, "Volume", -30, 12, 0, " dB", 0.1);
    knob (pan, panL, "Pan", -1, 1, 0, "", 0.01);
    knob (fadeIn, fadeInL, "Fade in", 0, 500, 1, " ms", 1);
    knob (fadeOut, fadeOutL, "Fade out", 1, 2000, 30, " ms", 1);
    pitch.setSkewFactor (1);
    fadeIn.setSkewFactorFromMidPoint (40);
    fadeOut.setSkewFactorFromMidPoint (200);
    pitch.onValueChange = [this] { edit ([this] (PadSettings& p) { p.pitch = pitch.getValue(); }, false); showKey(); };
    keyLabel.setFont (font (13, true));
    keyLabel.setColour (juce::Label::textColourId, col::accent.brighter (0.3f));
    keyLabel.setTooltip ("The pad's sound: its note (or key), and where the Tune knob takes it");
    addAndMakeVisible (keyLabel);
    volume.onValueChange = [this] { edit ([this] (PadSettings& p) { p.gainDb = volume.getValue(); }, false); };
    pan.onValueChange = [this] { edit ([this] (PadSettings& p) { p.pan = pan.getValue(); }, false); };
    fadeIn.onValueChange = [this] { edit ([this] (PadSettings& p) { p.attackMs = fadeIn.getValue(); }, false); };
    fadeOut.onValueChange = [this] { edit ([this] (PadSettings& p) { p.releaseMs = fadeOut.getValue(); }, false); };
    reverse.setClickingTogglesState (true);
    reverse.setColour (juce::TextButton::buttonOnColourId, col::accent);
    reverse.onClick = [this] { edit ([this] (PadSettings& p) { p.reverse = reverse.getToggleState(); }); };
    addAndMakeVisible (reverse);
    warp.setClickingTogglesState (true);
    warp.setColour (juce::TextButton::buttonOnColourId, col::accent);
    warp.setTooltip ("Warp: the sound follows the song's tempo (stretched, its pitch kept), and Tune changes the pitch without changing the length");
    warp.onClick = [this] {
        const bool on = warp.getToggleState();
        edit ([this, on] (PadSettings& p) {
            p.warp = on;
            if (on && p.bpm <= 0)   // its own tempo: found in the sound, or else the song's tempo now
            {
                const auto& a = Studio::analysis (p.file);
                p.bpm = a.bpm > 0 && a.beats >= 2 ? a.bpm : view.st.tempo();
            }
        });
        showKey();
    };
    addAndMakeVisible (warp);
    poly.setClickingTogglesState (true);
    poly.setColour (juce::TextButton::buttonOnColourId, col::accent);
    poly.setTooltip ("Poly: hitting the pad again lets the last hit ring on (overlapping). Off: a new hit stops the last one");
    poly.onClick = [this] { edit ([this] (PadSettings& p) { p.poly = poly.getToggleState(); }); };
    addAndMakeVisible (poly);
    mode.addItem ("One-shot (plays to the end)", 1);
    mode.addItem ("Hold (plays while held)", 2);
    mode.addItem ("Loop (loops while held)", 3);
    mode.onChange = [this] { edit ([this] (PadSettings& p) { p.mode = mode.getSelectedId() - 1; }); };
    addAndMakeVisible (mode);
    choke.addItem ("No choke group", 1);
    for (int g = 1; g <= 4; ++g) choke.addItem ("Choke group " + juce::String (g) + " (cuts the others)", g + 1);
    choke.setTooltip ("Pads in the same group stop each other - like an open and a closed hi-hat");
    choke.onChange = [this] { edit ([this] (PadSettings& p) { p.choke = choke.getSelectedId() - 1; }); };
    addAndMakeVisible (choke);
    hint.setFont (font (11.5f));
    hint.setColour (juce::Label::textColourId, col::dim);
    hint.setText ("Tap a pad to play it (higher on the pad = louder) - keys 1-4 / Q-R / A-F / Z-V play the pads too. "
                  "Drag a sound file onto a pad. Drag the white lines on the waveform to trim. Right-click (or hold, on a touch screen) a pad for more. "
                  "To record a beat: arm this track (R) and press Rec, then play the pads.", juce::dontSendNotification);
    hint.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (hint);

    view.st.setLiveTrack (track);   // the pads (and keys, MIDI keyboards) play this track
    setWantsKeyboardFocus (true);
    addKeyListener (this);
    setBank (0);
    startTimerHz (30);
}

PadsPanel::~PadsPanel()
{
    stopTimer();
    removeKeyListener (this);
    if (view.st.isSampling()) view.st.stopSampling (-1, 0);
    for (int k : keysDown) view.st.playNote (36 + bank * 16 + k, 0);
}

void PadsPanel::setBank (int b)
{
    bank = juce::jlimit (0, 3, b);
    for (int i = 0; i < 4; ++i) banks[i].setToggleState (i == bank, juce::dontSendNotification);
    if (selected / 16 != bank) selected = bank * 16;
    refresh();
}

void PadsPanel::select (int p, const juce::ModifierKeys& mods)
{
    if (mods.isCommandDown())   // Ctrl: add or take away one pad
    {
        if (chosen.count (p) && chosen.size() > 1) { chosen.erase (p); if (selected == p) selected = *chosen.begin(); }
        else { chosen.insert (p); selected = p; }
    }
    else if (mods.isShiftDown())   // Shift: every pad from the selected one to this one
    {
        for (int i = juce::jmin (selected, p); i <= juce::jmax (selected, p); ++i) chosen.insert (i);
        selected = p;
    }
    else { chosen = { p }; selected = p; }
    refresh();
}

void PadsPanel::showKey()
{
    const auto p = view.st.pad (track, selected);
    if (p.file.empty()) { keyLabel.setText ({}, juce::dontSendNotification); return; }
    const auto& a = Studio::analysis (p.file);
    const int t = (int) std::round (pitch.getValue());
    const auto from = transposedName (a, 0), to = transposedName (a, t);
    juce::String tempo = a.bpm > 0 && a.beats >= 2 ? juce::String (a.bpm, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM" : juce::String ("no steady beat");
    if (p.warp && p.bpm > 0) tempo = juce::String (p.bpm, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM, warped to "
                                     + juce::String (view.st.tempo(), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    keyLabel.setText (tempo + "  -  " + (from.empty() ? juce::String ("key not clear") : "Key: " + juce::String (from)
                      + (t != 0 ? juce::String::fromUTF8 ("  \xe2\x86\x92  ") + juce::String (to) : juce::String())), juce::dontSendNotification);
}

void PadsPanel::refresh()
{
    updating = true;
    title.setText (juce::String::fromUTF8 ("Pads  \xc2\xb7  ") + juce::String (view.st.trackInfo (track).name), juce::dontSendNotification);
    const auto p = view.st.pad (track, selected);
    if (chosen.empty() || ! chosen.count (selected)) chosen = { selected };
    padName.setText (chosen.size() > 1 ? juce::String ((int) chosen.size()) + " pads chosen  -  changes go to all of them (Ctrl+click: add or remove, Shift+click: a run)"
                                       : "Pad " + juce::String (selected + 1) + (p.file.empty() ? juce::String ("  -  empty") : "  -  " + juce::String (p.name)),
                     juce::dontSendNotification);
    padName.setColour (juce::Label::textColourId, kBankColour[selected / 16].brighter (0.3f));
    pitch.setValue (p.pitch, juce::dontSendNotification);
    volume.setValue (p.gainDb, juce::dontSendNotification);
    pan.setValue (p.pan, juce::dontSendNotification);
    fadeIn.setValue (p.attackMs, juce::dontSendNotification);
    fadeOut.setValue (p.releaseMs, juce::dontSendNotification);
    reverse.setToggleState (p.reverse, juce::dontSendNotification);
    warp.setToggleState (p.warp, juce::dontSendNotification);
    poly.setToggleState (p.poly, juce::dontSendNotification);
    showKey();
    mode.setSelectedId (p.mode + 1, juce::dontSendNotification);
    choke.setSelectedId (p.choke + 1, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &pitch, &volume, &pan, &fadeIn, &fadeOut, &reverse, &warp, &poly, &mode, &choke, &chop })
        c->setEnabled (! p.file.empty());
    updating = false;
    for (auto* pd : pads) pd->repaint();
    wave.repaint();
}

void PadsPanel::edit (std::function<void (PadSettings&)> change, bool newStep)
{
    if (updating) return;
    if (newStep) view.st.beginEdit();
    for (int i : chosen.empty() ? std::set<int> { selected } : chosen)   // every chosen pad with a sound
    {
        auto p = view.st.pad (track, i);
        if (p.file.empty()) continue;
        change (p);
        view.st.setPad (track, i, p);
    }
    wave.repaint();
    for (auto* pd : pads) pd->repaint();
}

void PadsPanel::hit (int p, float vel)
{
    if (! juce::isPositiveAndBelow (p, 64)) return;
    view.st.playNote (36 + p, juce::jlimit (1, 127, (int) (vel * 127)));
}

void PadsPanel::release (int p) { view.st.playNote (36 + p, 0); }

void PadsPanel::sample()
{
    if (view.st.isSampling())
    {
        const auto f = view.st.stopSampling (track, selected);
        sampleBtn.setToggleState (false, juce::dontSendNotification);
        sampleBtn.setButtonText ("Sample");
        if (f.empty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nothing recorded",
                "Roomtone didn't hear anything. Check the input (Menu > Audio settings shows a live input meter).");
        if (view.changed) view.changed();
        refresh();
        return;
    }
    if (! view.st.startSampling (input.getSelectedId() - 1))
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Can't sample",
            "No audio input is open. Pick your interface or mic in Menu > Audio settings.");
        return;
    }
    sampleBtn.setToggleState (true, juce::dontSendNotification);
    sampleBtn.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xa0  Stop"));
}

void PadsPanel::chooseFile (int p)
{
    chooser = std::make_unique<juce::FileChooser> ("A sound for pad " + juce::String (p + 1), juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, p] (const juce::FileChooser& fc) {
        if (fc.getResult() == juce::File()) return;
        view.st.loadPad (track, p, fc.getResult().getFullPathName().toStdString());
        select (p);
        if (view.changed) view.changed();
    });
}

void PadsPanel::padMenu (int p)
{
    juce::PopupMenu m, copyTo;
    const bool has = ! view.st.pad (track, p).file.empty();
    m.addSectionHeader ("Pad " + juce::String (p + 1));
    m.addItem (1, "Load a sound...");
    m.addItem (2, "Sample onto this pad", ! view.st.isSampling());
    for (int i = 0; i < 64; ++i)
        if (i != p) copyTo.addItem (100 + i, juce::String::charToString ((juce::juce_wchar) ('A' + i / 16)) + juce::String (i % 16 + 1)
                                               + (view.st.pad (track, i).file.empty() ? "" : "  (has a sound)"));
    m.addSubMenu ("Copy to pad", copyTo, has);
    m.addItem (3, "Clear", has);
    m.addSeparator();
    m.addItem (4, "Choose every pad in this bank");
    m.addItem (5, "Choose every pad with a sound");
    m.showMenuAsync ({}, [this, p] (int r) {
        if (r == 4) { chosen.clear(); for (int i = bank * 16; i < bank * 16 + 16; ++i) chosen.insert (i); selected = p; refresh(); return; }
        if (r == 5) { chosen.clear(); for (int i = 0; i < 64; ++i) if (! view.st.pad (track, i).file.empty()) chosen.insert (i); if (chosen.empty()) chosen = { p }; selected = chosen.count (p) ? p : *chosen.begin(); refresh(); return; }
        if (r == 1) chooseFile (p);
        if (r == 2) { select (p); sample(); }
        if (r == 3) { view.st.clearPad (track, p); refresh(); }
        if (r >= 100) { view.st.copyPad (track, p, r - 100); select (r - 100); setBank (selected / 16); }
        if (r && view.changed) view.changed();
    });
}

bool PadsPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) return true;
    return false;
}

void PadsPanel::filesDropped (const juce::StringArray& files, int x, int y)
{
    int at = selected;
    for (auto* pd : pads) if (pd->getBounds().contains (x, y)) at = pd->index();
    for (auto& f : files)   // several files: onto this pad and the ones after it
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3") && at < 64)
            view.st.loadPad (track, at++, f.toStdString());
    select (juce::jmin (at - 1, 64 - 1));
    if (view.changed) view.changed();
}

void PadsPanel::timerCallback()
{
    const int last = view.st.padLastPlayed (track);
    static int prevLast = -2;
    if (last != prevLast && last >= bank * 16 && last < bank * 16 + 16) { pads[last % 16]->flash = 1; prevLast = last; }
    for (auto* p : pads)
        if (p->flash > 0) { p->flash = juce::jmax (0.0f, p->flash - 0.12f); p->repaint(); }
    if (view.st.isSampling()) repaint (meter.expanded (2));
}

bool PadsPanel::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    const auto c = (char) juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    for (int i = 0; i < 16; ++i)
        if (kKeys[i] == c) return true;   // handled in keyStateChanged (so a held key doesn't repeat)
    return false;
}

bool PadsPanel::keyStateChanged (bool, juce::Component*)
{
    bool any = false;
    for (int i = 0; i < 16; ++i)
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown (kKeys[i]);
        if (down && ! keysDown.count (i)) { keysDown.insert (i); hit (bank * 16 + i, 0.8f); pads[i]->down = true; pads[i]->repaint(); any = true; }
        if (! down && keysDown.count (i)) { keysDown.erase (i); release (bank * 16 + i); pads[i]->down = false; pads[i]->repaint(); any = true; }
    }
    return any;
}

void PadsPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
    // the sampling meter
    if (! meter.isEmpty())
    {
        g.setColour (col::bg);
        g.fillRoundedRectangle (meter.toFloat(), 3);
        const float lv = view.st.isSampling() ? view.st.samplingLevel() : 0;
        const float db = lv > 1e-6f ? 20 * std::log10 (lv) : -100;
        g.setColour (db > -3 ? col::mute : col::record);
        g.fillRoundedRectangle (meter.toFloat().withWidth (meter.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60) / 60)), 3);
    }
}

void PadsPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    auto head = r.removeFromTop (30);
    close.setBounds (head.removeFromRight (70)); head.removeFromRight (8);
    chop.setBounds (head.removeFromRight (80)); head.removeFromRight (6);
    loadBtn.setBounds (head.removeFromRight (110)); head.removeFromRight (6);
    resample.setBounds (head.removeFromRight (120)); head.removeFromRight (14);
    meter = head.removeFromRight (90).reduced (0, 10);
    head.removeFromRight (6);
    input.setBounds (head.removeFromRight (190).reduced (0, 2)); head.removeFromRight (6);
    sampleBtn.setBounds (head.removeFromRight (100)); head.removeFromRight (10);
    title.setBounds (head);
    r.removeFromTop (8);
    // pads: a square block on the left, the banks beside them
    const int side = juce::jmin (r.getHeight(), r.getWidth() / 2);
    auto padArea = r.removeFromLeft (side);
    auto bankCol = r.removeFromLeft (44).reduced (6, 0);
    for (int b = 0; b < 4; ++b) banks[b].setBounds (bankCol.removeFromTop (side / 4).reduced (0, 4));
    const int ps = side / 4;
    for (int i = 0; i < 16; ++i)   // pad 1 bottom-left, like a pad controller
        pads[i]->setBounds (padArea.getX() + (i % 4) * ps, padArea.getY() + (3 - i / 4) * ps, ps - 6, ps - 6);
    r.removeFromLeft (10);
    // the selected pad
    padName.setBounds (r.removeFromTop (22));
    hint.setBounds (r.removeFromBottom (34));
    auto knobs = r.removeFromBottom (86);
    auto opts = r.removeFromBottom (30);
    r.removeFromBottom (6);
    wave.setBounds (r);
    reverse.setBounds (opts.removeFromLeft (80)); opts.removeFromLeft (6);
    warp.setBounds (opts.removeFromLeft (64)); opts.removeFromLeft (6);
    poly.setBounds (opts.removeFromLeft (60)); opts.removeFromLeft (8);
    mode.setBounds (opts.removeFromLeft (200)); opts.removeFromLeft (8);
    choke.setBounds (opts.removeFromLeft (220));
    const int kw = juce::jmin (90, knobs.getWidth() / 5);
    for (auto [s, l] : { std::pair { &pitch, &pitchL }, { &volume, &volumeL }, { &pan, &panL }, { &fadeIn, &fadeInL }, { &fadeOut, &fadeOutL } })
    {
        auto k = knobs.removeFromLeft (kw);
        l->setBounds (k.removeFromTop (16));
        s->setBounds (k);
    }
    keyLabel.setBounds (knobs.removeFromLeft (360).withTrimmedLeft (12).withSizeKeepingCentre (348, 24));
}

void PadsPanel::Pad::paint (juce::Graphics& g)
{
    const int i = index();
    const auto p = owner.view.st.pad (owner.track, i);
    const bool has = ! p.file.empty(), sel = owner.selected == i || owner.chosen.count (i) > 0;
    const auto c = kBankColour[owner.bank];
    auto b = getLocalBounds().toFloat();
    g.setColour (has ? c.withAlpha (0.22f + 0.5f * flash + (down ? 0.3f : 0)).overlaidWith (col::panel2.withAlpha (0.4f)) : col::panel2.darker (0.15f));
    g.fillRoundedRectangle (b, 8);
    if (has)
    {   // a little waveform of the part that plays
        auto peaks = owner.view.st.padPeaks (owner.track, i);
        if (! peaks.empty())
        {
            auto w = b.reduced (8, 22);
            const size_t a = (size_t) (p.start * peaks.size()), z = juce::jmax (a + 1, (size_t) (p.end * peaks.size()));
            g.setColour (c.brighter (0.4f).withAlpha (0.7f));
            for (int x = 0; x < (int) w.getWidth(); ++x)
            {
                const size_t k0 = a + (z - a) * (size_t) x / (size_t) w.getWidth(), k1 = juce::jmax (k0 + 1, a + (z - a) * (size_t) (x + 1) / (size_t) w.getWidth());
                float m = 0;
                for (size_t k = k0; k < k1 && k < peaks.size(); ++k) m = juce::jmax (m, peaks[k]);
                const float hh = m * w.getHeight() * 0.5f;
                const float xx = p.reverse ? w.getRight() - x : w.getX() + x;
                g.drawVerticalLine ((int) xx, w.getCentreY() - hh, w.getCentreY() + hh);
            }
        }
    }
    g.setColour (sel ? juce::Colours::white : c.withAlpha (has ? 0.9f : 0.35f));
    g.drawRoundedRectangle (b.reduced (sel ? 1.5f : 0.5f), 8, sel ? 2.5f : 1.0f);
    g.setColour (has ? col::text : col::dim);
    g.setFont (font (12, true));
    g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + owner.bank)) + juce::String (slot + 1), b.reduced (8, 5), juce::Justification::topLeft);
    g.setColour (col::dim);
    g.setFont (font (10.5f));
    g.drawText (juce::String::charToString ((juce::juce_wchar) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) kKeys[slot])), b.reduced (8, 5), juce::Justification::topRight);
    if (has)
    {
        g.setColour (col::text.withAlpha (0.85f));
        g.drawText (p.name, b.reduced (8, 4), juce::Justification::bottomLeft, true);
    }
}

void PadsPanel::Pad::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { owner.padMenu (index()); return; }
    owner.select (index(), e.mods);
    if (e.mods.isCommandDown() || e.mods.isShiftDown()) return;   // choosing pads, not playing them
    down = true;
    flash = 1;
    owner.hit (index(), juce::jlimit (0.3f, 1.0f, 1.05f - e.position.y / juce::jmax (1, getHeight())));
    owner.grabKeyboardFocus();
    repaint();
}

void PadsPanel::Pad::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! down) return;
    down = false;
    owner.release (index());
    repaint();
    if (isLongPress (e)) owner.padMenu (index());   // touch: hold a pad for its menu
}

void PadsPanel::Wave::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (col::bg);
    g.fillRoundedRectangle (b, 6);
    const auto p = owner.view.st.pad (owner.track, owner.selected);
    if (p.file.empty())
    {
        g.setColour (col::dim);
        g.setFont (font (13));
        g.drawText ("Empty pad: press Sample, Load sound..., or drag a sound file onto a pad", getLocalBounds(), juce::Justification::centred);
        return;
    }
    auto peaks = owner.view.st.padPeaks (owner.track, owner.selected);
    const auto c = kBankColour[owner.selected / 16];
    const float xa = b.getX() + (float) p.start * b.getWidth(), xz = b.getX() + (float) p.end * b.getWidth();
    g.setColour (c.withAlpha (0.12f));
    g.fillRect (xa, b.getY(), xz - xa, b.getHeight());
    for (int x = 0; x < getWidth(); ++x)
    {
        if (peaks.empty()) break;
        const size_t k0 = peaks.size() * (size_t) x / (size_t) getWidth(), k1 = juce::jmax (k0 + 1, peaks.size() * (size_t) (x + 1) / (size_t) getWidth());
        float m = 0;
        for (size_t k = k0; k < k1 && k < peaks.size(); ++k) m = juce::jmax (m, peaks[k]);
        const bool in = x >= xa && x <= xz;
        g.setColour (in ? c.brighter (0.5f) : col::dim.withAlpha (0.4f));
        const float hh = m * b.getHeight() * 0.46f;
        g.drawVerticalLine (x, b.getCentreY() - hh, b.getCentreY() + hh);
    }
    for (float x : { xa, xz })
    {
        g.setColour (juce::Colours::white);
        g.fillRect (x - 1, b.getY(), 2.0f, b.getHeight());
        g.fillRoundedRectangle (x - 5, b.getY(), 10, 12, 3);
    }
    g.setColour (col::dim);
    g.setFont (font (11));
    const double secs = owner.view.st.padSeconds (owner.track, owner.selected);
    g.drawText (juce::String ((p.end - p.start) * secs, 2) + " s" + (p.reverse ? "  (reversed)" : ""), getLocalBounds().reduced (8, 4), juce::Justification::bottomRight);
}

void PadsPanel::Wave::mouseDown (const juce::MouseEvent& e)
{
    const auto p = owner.view.st.pad (owner.track, owner.selected);
    if (p.file.empty()) return;
    const float xa = (float) p.start * getWidth(), xz = (float) p.end * getWidth();
    dragging = std::abs (e.position.x - xa) < std::abs (e.position.x - xz) ? 1 : 2;
    owner.view.st.beginEdit();
}

void PadsPanel::Wave::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const double f = juce::jlimit (0.0, 1.0, (double) e.position.x / juce::jmax (1, getWidth()));
    owner.edit ([this, f] (PadSettings& p) {
        if (dragging == 1) p.start = juce::jmin (f, p.end - 0.002);
        else p.end = juce::jmax (f, p.start + 0.002);
    }, false);
}

void PadsPanel::Wave::mouseUp (const juce::MouseEvent&)
{
    if (dragging) { owner.hit (owner.selected, 0.8f); juce::Timer::callAfterDelay (400, [sp = juce::Component::SafePointer<PadsPanel> (&owner)] { if (sp) sp->release (sp->selected); }); }
    dragging = 0;
}

} // namespace roomtone::ui
