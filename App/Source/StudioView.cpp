#include "StudioView.h"
#include "Tour.h"
#include "RoomtoneFonts.h"
#include "FxPanel.h"
#include "LiveSession.h"
#include "PianoRoll.h"
#include "KeysPanel.h"
#include "DrumGrid.h"
#include "LoopBrowser.h"
#include "SamplerPanel.h"
#include "SoundPanel.h"
#include "CommunityView.h"
#include "LooperPanel.h"
#include "PadsPanel.h"
#include <cmath>
#include <map>
#include <set>

namespace roomtone::ui {

static const char* kNoteNames[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
static const char* kSupportUrl = "https://buymeacoffee.com/gcda3rd";

// ============================================================================ View

double View::gridSeconds() const
{
    const double beat = st.beatsToSeconds (1);
    const double bar = beat * st.timeSigNumerator() * 4.0 / st.timeSigDenominator();
    return beat * pps < 18 ? bar : beat;
}

double View::snapTime (double t) const
{
    if (! snap)
        return juce::jmax (0.0, t);
    const double beat = st.beatsToSeconds (1);
    const double g = gridBeats > 0 ? beat * gridBeats
                   : gridBeats < 0 ? beat * st.timeSigNumerator() * 4.0 / st.timeSigDenominator()   // a bar
                   : gridSeconds();
    return juce::jmax (0.0, std::round (t / g) * g);
}

// ============================================================================ Ruler

void Ruler::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (col::panel.brighter (0.03f), 0, 0, col::panel.darker (0.12f), 0, (float) getHeight(), false));
    g.fillAll();
    auto& st = view.st;
    const double beat = st.beatsToSeconds (1);
    const int perBar = juce::jmax (1, st.timeSigNumerator());
    const double bar = beat * perBar * 4.0 / st.timeSigDenominator();
    const float w = (float) getWidth(), h = (float) getHeight();

    if (st.looping() || st.punch() || st.loopEnd() > st.loopStart() + 0.01)
    {
        float a = view.timeToX (st.loopStart()), b = view.timeToX (st.loopEnd());
        if (st.punch())
        {
            // the punch range, and the pre-roll / post-roll either side of it
            const double barS = bar;
            const float pa = view.timeToX (juce::jmax (0.0, st.loopStart() - st.preRoll() * barS)), pb = view.timeToX (st.loopEnd() + st.postRoll() * barS);
            g.setColour (col::record.withAlpha (0.16f));
            g.fillRoundedRectangle (pa, 2, pb - pa, h * 0.42f, 3);
            g.setColour (col::record.withAlpha (0.6f));
            g.fillRoundedRectangle (a, 2, b - a, h * 0.42f, 3);
            g.setColour (juce::Colours::white);
            g.setFont (font (10.5f, true));
            if (b - a > 40) g.drawText ("PUNCH", (int) a + 4, 2, (int) (b - a) - 8, (int) (h * 0.42f), juce::Justification::centredLeft);
        }
        else
        {
            g.setColour ((st.looping() ? col::accent : col::dim).withAlpha (st.looping() ? 0.45f : 0.18f));
            g.fillRoundedRectangle (a, 2, b - a, h * 0.42f, 3);
        }
    }
    const int barStep = bar * view.pps < 40 ? (bar * view.pps < 12 ? 8 : 4) : 1;
    const int first = (int) std::floor (view.viewStart / bar);
    for (int b = juce::jmax (0, first); ; ++b)
    {
        const float x = view.timeToX (b * bar);
        if (x > w) break;
        if (b % barStep == 0)
        {
            g.setColour (col::text.withAlpha (0.75f));
            g.setFont (font (11.5f, true));
            g.drawText (juce::String (b + 1), (int) x + 4, (int) (h * 0.45f), 40, (int) (h * 0.5f), juce::Justification::centredLeft);
            g.setColour (col::dim);
            g.drawLine (x, h * 0.45f, x, h);
        }
        if (beat * view.pps > 14)
            for (int k = 1; k < perBar; ++k)
            {
                const float bx = view.timeToX (b * bar + k * bar / perBar);
                g.setColour (col::line.brighter (0.2f));
                g.drawLine (bx, h * 0.75f, bx, h);
            }
    }
    g.setColour (col::line);
    g.drawLine (0, h - 0.5f, w, h - 0.5f);
}

void Ruler::mouseDown (const juce::MouseEvent& e)
{
    dragFrom = view.snapTime (view.xToTime ((float) e.x));
    if (e.y > getHeight() / 2)   // lower half: move the playhead
    {
        view.st.setPosition (juce::jmax (0.0, view.xToTime ((float) e.x)));
        dragFrom = -1;
    }
}

void Ruler::mouseDrag (const juce::MouseEvent& e)
{
    if (dragFrom < 0)
    {
        view.st.setPosition (juce::jmax (0.0, view.xToTime ((float) e.x)));
        return;
    }
    const double t = view.snapTime (view.xToTime ((float) e.x));
    view.st.setLoop (! view.st.punch(), juce::jmin (dragFrom, t), juce::jmax (dragFrom, t));   // punching: the punch range
    repaint();
}

void Ruler::mouseUp (const juce::MouseEvent& e)
{
    if (dragFrom >= 0 && ! e.mouseWasDraggedSinceMouseDown() && ! view.st.punch())   // a click in the upper half: loop on/off
        view.st.setLoop (! view.st.looping(), view.st.loopStart(), view.st.loopEnd());
    dragFrom = -1;
    if (view.changed) view.changed();
}

// ============================================================================ TrackHeader

TrackHeader::TrackHeader (View& v, int t) : track (t), view (v)
{
    name.setEditable (false, true);
    name.setFont (font (15, true));
    name.onTextChange = [this] { view.st.setTrackName (track, name.getText().toStdString()); };
    addAndMakeVisible (name);
    for (auto* b : { &mute, &solo, &arm })
    {
        b->setClickingTogglesState (true);
        b->setColour (juce::TextButton::buttonColourId, col::line);
        addAndMakeVisible (*b);
    }
    mute.setColour (juce::TextButton::buttonOnColourId, col::mute);
    solo.setColour (juce::TextButton::buttonOnColourId, col::solo);
    arm.setColour (juce::TextButton::buttonOnColourId, col::record);
    mute.setTooltip ("Mute");
    solo.setTooltip ("Solo");
    arm.setTooltip ("Record-arm (records from your audio input)");
    mute.onClick = [this] { view.st.setTrackMute (track, mute.getToggleState()); };
    solo.onClick = [this] { view.st.setTrackSolo (track, solo.getToggleState()); };
    arm.onClick = [this] {
        if (! view.st.setTrackArmed (track, arm.getToggleState()))
        {
            arm.setToggleState (false, juce::dontSendNotification);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No audio input",
                "No audio input was found. Choose one in Menu > Audio settings, then arm the track again.");
        }
    };
    input.setColour (juce::TextButton::buttonColourId, col::line);
    input.setTooltip ("Which input this track records from: one input on its own (mono, heard in the middle - a mic) "
                      "or two together (stereo - a keyboard or stereo source)");
    input.onClick = [this] { showInputs(); };
    addChildComponent (input);
    monitor.setClickingTogglesState (true);
    monitor.setColour (juce::TextButton::buttonColourId, col::line);
    monitor.setColour (juce::TextButton::buttonOnColourId, col::play.darker (0.25f));
    monitor.setTooltip ("Monitoring: hear your input through this track while it's armed. Turn it off if you hear yourself "
                        "twice or late (for example when your interface has its own direct monitoring).");
    monitor.onClick = [this] { view.st.setTrackMonitoring (track, monitor.getToggleState()); };
    addChildComponent (monitor);
    sound.setColour (juce::TextButton::buttonColourId, col::line);
    sound.setTooltip ("This instrument's sound: click to edit it (layers, macros, morph wheel) or choose another");
    sound.onClick = [this] {
        if (view.st.isPadTrack (track)) { if (view.openPads) view.openPads (track); return; }
        if (view.st.isFullBlendaTrack (track) || view.st.isPluginInstrumentTrack (track)) { if (view.openEdition) view.openEdition (track, -1); return; }
        if (view.st.samplerInfo (track).mode >= 0) { if (view.openSampler) view.openSampler (track); return; }
        if (view.st.canEditSound (track) && view.openSound) { view.openSound (track); return; }
        if (view.chooseSound)
            view.chooseSound ([this] (std::string path) {
                if (view.st.setTrackSound (track, path) && view.changed) view.changed();
            });
    };
    addChildComponent (sound);
    eq.setTooltip ("This track's effects: the 6-band EQ, compressor, reverb, delay and more");
    eq.setColour (juce::TextButton::buttonColourId, col::line);
    eq.onClick = [this] { if (view.openEq) view.openEq (track); };
    addAndMakeVisible (eq);
    volume.setRange (-60, 6, 0.1);
    volume.setSkewFactorFromMidPoint (-12);
    volume.setDoubleClickReturnValue (true, 0);
    volume.onValueChange = [this] { view.st.setTrackVolumeDb (track, (float) volume.getValue()); };
    volume.onDragStart = [this] { view.st.beginEdit(); };
    volume.setTextValueSuffix (" dB");
    volume.setPopupDisplayEnabled (true, true, nullptr);
    addAndMakeVisible (volume);
    pan.setRange (-1, 1, 0.01);
    pan.setDoubleClickReturnValue (true, 0);
    pan.onValueChange = [this] { view.st.setTrackPan (track, (float) pan.getValue()); };
    pan.onDragStart = [this] { view.st.beginEdit(); };
    pan.setPopupDisplayEnabled (true, true, nullptr);
    pan.setTooltip ("Pan");
    addAndMakeVisible (pan);
    update();
}

void TrackHeader::update()
{
    info = view.st.trackInfo (track);
    if (! name.isBeingEdited())
        name.setText (info.name, juce::dontSendNotification);
    mute.setToggleState (info.mute, juce::dontSendNotification);
    solo.setToggleState (info.solo, juce::dontSendNotification);
    arm.setToggleState (info.armed, juce::dontSendNotification);
    if (! volume.isMouseButtonDown()) volume.setValue (info.volumeDb, juce::dontSendNotification);
    if (! pan.isMouseButtonDown()) pan.setValue (info.pan, juce::dontSendNotification);
    const auto snd = view.st.trackSound (track);
    sound.setVisible (info.instrument);
    input.setVisible (! info.instrument && ! info.bus);   // a bus has no input of its own: tracks play into it
    monitor.setVisible (! info.instrument && ! info.bus);
    arm.setVisible (! info.bus);
    if (! info.instrument && ! info.bus)
    {
        const auto ins = view.st.audioInputs();
        const int i = view.st.trackInput (track);
        auto label = ins.empty() ? juce::String ("No input") : juce::String (ins[(size_t) juce::jlimit (0, (int) ins.size() - 1, i)]);
        input.setButtonText (label.replace ("Inputs ", "In ").replace ("Input ", "In ").replace (" + ", "+"));
        monitor.setToggleState (view.st.trackMonitoring (track), juce::dontSendNotification);
    }
    sound.setButtonText (view.st.isPadTrack (track) ? juce::String ("Open the pads") :
                         view.st.isFullBlendaTrack (track) ? (snd.empty() || snd == "New patch" ? juce::String ("Open Blenda") : juce::String (snd)) : snd.empty() ? juce::String ("Choose sound") : juce::String (snd));
    repaint();
}

void TrackHeader::paint (juce::Graphics& g)
{
    const bool sel = view.selectedTrack == track;
    auto card = getLocalBounds().toFloat().reduced (4, 3);
    g.fillAll (col::panel.darker (0.15f));
    g.setGradientFill (juce::ColourGradient (sel ? col::panel3 : col::panel2, 0, card.getY(), sel ? col::panel2 : col::panel, 0, card.getBottom(), false));
    g.fillRoundedRectangle (card, 7);
    g.setColour (sel ? juce::Colour (info.colour).withAlpha (0.55f) : juce::Colours::white.withAlpha (0.04f));
    g.drawRoundedRectangle (card.reduced (0.5f), 7, 1.0f);
    g.setColour (juce::Colour (info.colour));
    g.fillRoundedRectangle (card.getX() + 3, card.getY() + 6, 4, card.getHeight() - 12, 2);
    if (dropHover)
    {
        g.setColour (col::accent.withAlpha (0.25f));
        g.fillRect (getLocalBounds());
        g.setColour (col::accent);
        g.drawRect (getLocalBounds(), 2);
    }
    // the meter, under the volume slider: green, then yellow, red near the top; the input's level while armed
    {
        const float x0 = 16, x1 = (float) getWidth() - 72, y = 55;
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (x0, y, x1 - x0, 5, 1.5f);
        auto bar = [&] (float v, float hold, float yy) {
            const float wv = (x1 - x0) * juce::jlimit (0.0f, 1.0f, v);
            juce::ColourGradient gr (col::play, x0, 0, col::record, x1, 0, false);
            gr.addColour (0.7, juce::Colour (0xfff2d35a));
            g.setGradientFill (gr);
            g.fillRect (x0, yy, wv, 2.0f);
            if (hold > 0.01f) { g.setColour (hold > 0.97f ? col::record : col::text.withAlpha (0.7f)); g.fillRect (x0 + (x1 - x0) * hold - 1, yy, 2.0f, 2.0f); }
        };
        bar (meterL, holdL, y + 0.5f);
        bar (meterR, holdR, y + 2.5f);
        if (meterIsInput)
        {
            g.setColour (meterL > 0.02f || meterR > 0.02f ? col::record : col::dim);
            g.setFont (font (9.5f, true));
            g.drawText ("IN", (int) x1 + 2, (int) y - 4, 18, 12, juce::Justification::centredLeft);
        }
    }
}

void TrackHeader::setLevel (Level l, bool fromInput)
{
    meterIsInput = fromInput;
    // dB to 0..1 over -60..+6 dB, falling smoothly
    auto toPos = [] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f); };
    const float l0 = toPos (l.leftDb), r0 = toPos (l.rightDb);
    meterL = juce::jmax (l0, meterL - 0.035f);
    meterR = juce::jmax (r0, meterR - 0.035f);
    holdL = juce::jmax (l0, holdL - 0.006f);
    holdR = juce::jmax (r0, holdR - 0.006f);
    repaint (14, 50, getWidth() - 50, 12);
}

void TrackHeader::showInputs()
{
    juce::PopupMenu ins;
    auto names = view.st.audioInputs();
    bool anyMono = false, anyStereo = false;
    for (auto& n : names) (juce::String (n).contains ("(mono)") ? anyMono : anyStereo) = true;
    if (anyMono) ins.addSectionHeader ("One input (mono) - a mic or guitar");
    for (int i = 0; i < (int) names.size(); ++i)
        if (juce::String (names[(size_t) i]).contains ("(mono)"))
            ins.addItem (100 + i, names[(size_t) i], true, view.st.trackInput (track) == i);
    if (anyStereo) ins.addSectionHeader ("Two inputs (stereo) - a keyboard or stereo source");
    for (int i = 0; i < (int) names.size(); ++i)
        if (! juce::String (names[(size_t) i]).contains ("(mono)"))
            ins.addItem (100 + i, names[(size_t) i], true, view.st.trackInput (track) == i);
    if (names.empty()) ins.addItem (99, "No audio inputs - see Menu > Audio settings", false);
    ins.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&input), [this] (int r) {
        if (r >= 100) { view.st.setTrackInput (track, r - 100); update(); if (view.changed) view.changed(); }
    });
}

void TrackHeader::resized()
{
    name.setBounds (14, 6, getWidth() - 110, 24);
    const int bx = getWidth() - 94;
    mute.setBounds (bx, 8, 26, 22);
    solo.setBounds (bx + 30, 8, 26, 22);
    arm.setBounds (bx + 60, 8, 26, 22);
    volume.setBounds (14, 31, getWidth() - 70, 22);
    eq.setBounds (getWidth() - 94, getHeight() - 26, 40, 20);
    sound.setBounds (14, getHeight() - 26, getWidth() - 116, 20);
    input.setBounds (14, getHeight() - 26, getWidth() - 116, 20);
    monitor.setBounds (getWidth() - 50, getHeight() - 26, 38, 20);
    pan.setBounds (getWidth() - 50, 32, 34, 34);
}

bool TrackHeader::isInterestedInDragSource (const SourceDetails& d)
{
    return ! LoopBrowser::effectFor (d.description).empty() || ! LoopBrowser::soundFor (d.description).empty();
}
void TrackHeader::itemDragEnter (const SourceDetails&) { dropHover = true; repaint(); }
void TrackHeader::itemDragExit (const SourceDetails&) { dropHover = false; repaint(); }
void TrackHeader::itemDropped (const SourceDetails& d)
{
    dropHover = false;
    repaint();
    const auto snd = LoopBrowser::soundFor (d.description);
    if (! snd.empty()) { if (view.dropSound) view.dropSound (snd, track); return; }
    if (view.dropEffect) view.dropEffect (track, LoopBrowser::effectFor (d.description));
}

// plays the track's instrument note by note and makes a Roomtone sound of it (My Instruments)
void sampleInstrument (View& view, int track)
{
    auto* w = new juce::AlertWindow ("Sample this instrument",
        "Roomtune plays the instrument on this track note by note (as it sounds now: load the sound you want first), "
        "records each note and makes it a sound in My Instruments, for any song.\n"
        "For your own music: sounds from paid plug-ins stay under their makers' licences.", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", juce::String (view.st.trackInfo (track).name) + " sampled", "Name");
    w->addComboBox ("range", { "C2 to C7 (most instruments)", "C1 to C5 (basses)", "C3 to C8 (leads, bells)", "C0 to C8 (everything)" }, "Notes");
    w->addComboBox ("step", { "Every 3 notes (good)", "Every note (best, slower)", "Every 6 notes (quick)", "Every octave (quickest)" }, "How many");
    w->addComboBox ("layers", { "1 loudness", "2 loudnesses (soft and hard)", "3 loudnesses" }, "Loudness layers");
    w->addComboBox ("len", { "2 s held, 1.5 s ring (most)", "1 s held, 0.5 s ring (short sounds)", "4 s held, 3 s ring (pads)" }, "Note length");
    w->addComboBox ("fx", { "Just the instrument", "With this track's effects" }, "Effects");
    for (auto* id : { "range", "step", "layers", "len", "fx" }) w->getComboBoxComponent (id)->setSelectedItemIndex (0);
    w->addButton ("Sample it", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([&view, track, w] (int res) {
        if (res != 1) return;
        Studio::SampleSettings s;
        s.name = w->getTextEditorContents ("name").trim().toStdString();
        const int range = w->getComboBoxComponent ("range")->getSelectedItemIndex();
        const int lo[] = { 36, 24, 48, 12 }, hi[] = { 96, 72, 108, 108 };
        s.lowNote = lo[range]; s.highNote = hi[range];
        const int steps[] = { 3, 1, 6, 12 };
        s.step = steps[w->getComboBoxComponent ("step")->getSelectedItemIndex()];
        s.layers = w->getComboBoxComponent ("layers")->getSelectedItemIndex() + 1;
        const int len = w->getComboBoxComponent ("len")->getSelectedItemIndex();
        s.noteSeconds = len == 1 ? 1.0 : len == 2 ? 4.0 : 2.0;
        s.tailSeconds = len == 1 ? 0.5 : len == 2 ? 3.0 : 1.5;
        s.withEffects = w->getComboBoxComponent ("fx")->getSelectedItemIndex() == 1;
        juce::MouseCursor::showWaitCursor();
        std::string err;
        const auto preset = view.st.sampleInstrument (track, s, &err);
        juce::MouseCursor::hideWaitCursor();
        if (preset.empty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't sample it", juce::String (err));
        else
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Done: \"" + juce::String (s.name) + "\"",
                "It's in the sounds list under My Instruments (Add track > Roomtune instrument), saved in Documents\\Roomtone\\My Instruments.");
        if (view.changed) view.changed();
    }), true);
}

void TrackHeader::mouseUp (const juce::MouseEvent& e)
{
    if (isLongPress (e)) mouseDown (asRightClick (e));
}

void TrackHeader::mouseDown (const juce::MouseEvent& e)
{
    view.selectedTrack = track;
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.addItem (1, "Rename");
        if (info.instrument)
        {
            juce::PopupMenu rp, ch;
            rp.addItem (300, "Off", true, view.st.noteRepeat (track) == 0);
            for (size_t i = 0; i < divisions().size(); ++i) rp.addItem (301 + (int) i, divisions()[i].name, true, view.st.noteRepeat (track) == (int) i + 1);
            for (size_t i = 0; i < chordTypes().size(); ++i) ch.addItem (400 + (int) i, chordTypes()[i].name, true, view.st.chordType (track) == (int) i);
            m.addSubMenu ("Note repeat", rp);
            m.addSubMenu ("Chords", ch);
        }
        if (info.instrument)   // swing, this track only: the off-beats play late, the notes stay where they are
        {
            juce::PopupMenu sw;
            const int cur = view.st.trackSwing (track), g = view.st.trackSwingGrid (track);
            for (int a : { 50, 54, 56, 58, 60, 62, 64, 66, 68, 70, 72, 75 })
                sw.addItem (700 + a, a == 50 ? juce::String ("Off (50%, straight)") : juce::String (a) + "%", true, cur == a);
            sw.addSeparator();
            sw.addItem (790, "On 1/8 notes", true, g == 8);
            sw.addItem (791, "On 1/16 notes", true, g == 16);
            m.addSubMenu (cur > 50 ? "Swing  (" + juce::String (cur) + "%)" : juce::String ("Swing"), sw);
        }
        if (info.instrument)   // a MIDI channel of its own: an MPC track (or a keyboard split) on that channel plays it
        {
            juce::PopupMenu chM;
            const int cur = view.st.trackMidiChannel (track);
            chM.addItem (950, "None  (plays when it's selected)", true, cur == 0);
            for (int c = 1; c <= 16; ++c) chM.addItem (950 + c, "Channel " + juce::String (c), true, cur == c);
            m.addSubMenu (cur > 0 ? "MIDI channel  (" + juce::String (cur) + ")" : juce::String ("MIDI channel"), chM);
        }
        {
            const double nm = view.st.trackNudgeMs (track);
            m.addItem (940, nm == 0 ? juce::String ("Nudge (ms)...") : "Nudge (" + juce::String (nm > 0 ? "+" : "") + juce::String (nm, 1) + " ms)...");
        }
        {   // where the track plays to: the master or a bus
            juce::PopupMenu outM;
            const int cur = view.st.trackOutput (track);
            outM.addItem (800, "Master", true, cur < 0);
            for (int t = 0; t < view.st.numTracks(); ++t)
                if (t != track && view.st.isBus (t)) outM.addItem (801 + t, juce::String (view.st.trackInfo (t).name), true, cur == t);
            outM.addSeparator();
            outM.addItem (799, "New bus...");
            m.addSubMenu (cur < 0 ? juce::String ("Plays into: Master") : "Plays into: " + juce::String (view.st.trackInfo (cur).name), outM);
        }
        // automation: which lane is shown over the regions
        juce::PopupMenu am;
        const auto aps = view.st.automationParams (track);
        const auto shown = view.st.shownAutomation (track);
        am.addItem (600, "Hide automation", ! shown.empty());
        am.addSeparator();
        std::map<std::string, std::map<std::string, juce::PopupMenu>> groups;   // plug-in > first word > knobs
        std::map<std::string, int> groupSize;
        for (auto& p : aps) ++groupSize[p.group];
        for (size_t i = 0; i < aps.size(); ++i)
        {
            const auto& p = aps[i];
            const juce::String label = juce::String (p.name) + (p.hasPoints ? "  *" : "");
            if (p.group == "Track") { am.addItem (601 + (int) i, label, true, shown == p.id); continue; }
            const auto sub = groupSize[p.group] > 40 ? juce::String (p.name).upToFirstOccurrenceOf (" ", false, false).toStdString() : std::string();
            groups[p.group][sub].addItem (601 + (int) i, label, true, shown == p.id);
        }
        for (auto& [g, subs] : groups)
        {
            if (subs.size() == 1 && subs.begin()->first.empty()) { am.addSubMenu (g, subs.begin()->second); continue; }
            juce::PopupMenu gm;
            for (auto& [s, sm] : subs) gm.addSubMenu (s.empty() ? juce::String ("Other") : juce::String (s), sm);
            am.addSubMenu (g, gm);
        }
        am.addSeparator();
        am.addItem (599, "Write automation while playing (moves of faders and knobs)", true, view.st.automationWrite());
        m.addSubMenu ("Automation", am);
        m.addItem (4, "Duplicate track");
        if (info.instrument) m.addItem (5, "Sample this instrument (make it a Roomtune sound)...");
        m.addItem (2, "Delete track");
        if (! view.st.trackSound (track).empty() && ! view.st.isFullBlendaTrack (track) && view.st.samplerInfo (track).mode < 0)
            m.addItem (3, "Replace with Blenda (your plugins)...");
        if (! view.st.trackInfo (track).instrument)
        {
            juce::PopupMenu ins;
            auto names = view.st.audioInputs();
            for (int i = 0; i < (int) names.size(); ++i)
                ins.addItem (100 + i, names[(size_t) i], true, view.st.trackInput (track) == i);
            if (names.empty()) ins.addItem (99, "No audio inputs - see Menu > Audio settings", false);
            m.addSubMenu ("Input", ins);
        }
        juce::PopupMenu colours;
        const uint32_t pal[] = { 0xff8a7cf0, 0xff4fc3c9, 0xfff2a65a, 0xffe8607a, 0xff7cc96b, 0xff5a9cf2, 0xffd47ce0, 0xfff2d35a };
        for (int i = 0; i < 8; ++i)
            colours.addColouredItem (10 + i, "Colour " + juce::String (i + 1), juce::Colour (pal[i]));
        m.addSubMenu ("Colour", colours);
        m.showMenuAsync ({}, [this, aps, pal = std::vector<uint32_t> (pal, pal + 8)] (int r) {
            if (r == 1) name.showEditor();
            else if (r == 599) view.st.setAutomationWrite (! view.st.automationWrite());
            else if (r == 600) view.st.showAutomation (track, {});
            else if (r >= 601 && r < 601 + (int) aps.size()) view.st.showAutomation (track, aps[(size_t) (r - 601)].id);
            else if (r == 3) { if (view.st.openInFullBlenda (track) && view.openEdition) view.openEdition (track, -1); }
            else if (r == 2) { view.st.deleteTrack (track); view.selectedTrack = -1; }
            else if (r == 4) { const int t = view.st.duplicateTrack (track); if (t >= 0) view.selectedTrack = t; }
            else if (r == 5) sampleInstrument (view, track);
            else if (r == 940)   // nudge the whole track a few milliseconds later or earlier
            {
                struct NudgeBox : juce::Component
                {
                    juce::Label title;
                    juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
                    NudgeBox (View& v, int tr)
                    {
                        title.setText ("Nudge: + plays later, - plays earlier (double-click for 0)", juce::dontSendNotification);
                        title.setFont (font (12.5f));
                        addAndMakeVisible (title);
                        slider.setRange (-100.0, 100.0, 0.1);
                        slider.setTextValueSuffix (" ms");
                        slider.setDoubleClickReturnValue (true, 0.0);
                        slider.setValue (v.st.trackNudgeMs (tr), juce::dontSendNotification);
                        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 24);
                        slider.onValueChange = [&v, tr, this] { if (! slider.isMouseButtonDown()) { v.st.setTrackNudgeMs (tr, slider.getValue()); if (v.changed) v.changed(); } };
                        slider.onDragEnd = [&v, tr, this] { v.st.setTrackNudgeMs (tr, slider.getValue()); if (v.changed) v.changed(); };
                        addAndMakeVisible (slider);
                        setSize (380, 70);
                    }
                    void resized() override { auto b = getLocalBounds().reduced (10, 6); title.setBounds (b.removeFromTop (20)); slider.setBounds (b); }
                };
                auto box = std::make_unique<NudgeBox> (view, track);
                juce::CallOutBox::launchAsynchronously (std::move (box), getScreenBounds(), nullptr);
            }
            else if (r >= 950 && r <= 966) { view.st.setTrackMidiChannel (track, r - 950); if (view.changed) view.changed(); }
            else if (r == 800) { view.st.setTrackOutput (track, -1); if (view.changed) view.changed(); }
            else if (r == 799)
            {
                int n = 1;
                for (int t = 0; t < view.st.numTracks(); ++t) if (view.st.isBus (t)) ++n;
                const int b = view.st.addBusTrack ("Bus " + std::to_string (n));
                view.st.setTrackOutput (track, b);
                if (view.changed) view.changed();
            }
            else if (r >= 801 && r < 900)
            {
                if (! view.st.setTrackOutput (track, r - 801))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Can't send it there",
                                                            "That bus already plays into this track, so the sound would loop.");
                if (view.changed) view.changed();
            }
            else if (r >= 750 && r <= 775) { view.st.setTrackSwing (track, r - 700, view.st.trackSwingGrid (track)); if (view.changed) view.changed(); }
            else if (r == 790 || r == 791) { view.st.setTrackSwing (track, view.st.trackSwing (track), r == 790 ? 8 : 16); if (view.changed) view.changed(); }
            else if (r >= 300 && r < 400) view.st.setNoteRepeat (track, r - 300);
            else if (r >= 400 && r < 500) view.st.setChordType (track, r - 400);
            else if (r >= 100) view.st.setTrackInput (track, r - 100);
            else if (r >= 10) view.st.setTrackColour (track, pal[(size_t) (r - 10)]);
            if (r && view.changed) view.changed();
        });
    }
    if (view.changed) view.changed();
}

// ============================================================================ Lane

Lane::Lane (View& v, int t) : track (t), view (v) { setRepaintsOnMouseActivity (false); }

const Region* Lane::regionAt (float x) const
{
    const double t = view.xToTime (x);
    for (auto it = regions.rbegin(); it != regions.rend(); ++it)
        if (t >= it->start && t <= it->start + it->length)
            return &*it;
    return nullptr;
}

Lane::Drag Lane::zoneOf (const Region& r, float x) const
{
    const float a = view.timeToX (r.start), b = view.timeToX (r.start + r.length);
    if (x - a < 7 && b - a > 20) return Drag::trimLeft;
    if (b - x < 7 && b - a > 20) return Drag::trimRight;
    return Drag::move;
}

void Lane::paint (juce::Graphics& g)
{
    regions = view.st.regions (track);
    const auto info = view.st.trackInfo (track);
    const auto tc = juce::Colour (info.colour);
    const float w = (float) getWidth(), h = (float) getHeight();
    g.fillAll (view.selectedTrack == track ? col::bg.brighter (0.03f) : col::bg);

    // grid
    const double gs = view.gridSeconds();
    const double beat = view.st.beatsToSeconds (1);
    const double bar = beat * view.st.timeSigNumerator() * 4.0 / view.st.timeSigDenominator();
    if (gs * view.pps > 6)
        for (double t = std::floor (view.viewStart / gs) * gs; view.timeToX (t) < w; t += gs)
        {
            const bool isBar = std::abs (std::fmod (t + 1e-6, bar)) < 1e-4 || std::abs (std::fmod (t + 1e-6, bar) - bar) < 1e-4;
            g.setColour (isBar ? col::line : col::line.withAlpha (0.45f));
            g.drawVerticalLine ((int) view.timeToX (t), 0, h);
        }
    if (view.st.looping())
    {
        g.setColour (col::accent.withAlpha (0.06f));
        const float a = view.timeToX (view.st.loopStart()), b = view.timeToX (view.st.loopEnd());
        g.fillRect (a, 0.0f, b - a, h);
    }

    // what's being recorded on this track right now: a red take with its waveform, growing as it comes in
    if (auto it = view.liveTakes.find (track); it != view.liveTakes.end() && it->second.size() > 1)
    {
        const auto& pts = it->second;
        const float x0 = view.timeToX (pts.front().first), x1 = view.timeToX (pts.back().first);
        g.setColour (col::record.withAlpha (0.18f));
        g.fillRoundedRectangle (x0, 4, juce::jmax (3.0f, x1 - x0), h - 8, 5);
        g.setColour (col::record.withAlpha (0.8f));
        g.drawRoundedRectangle (x0, 4, juce::jmax (3.0f, x1 - x0), h - 8, 5, 1.2f);
        juce::Path wave;
        const float mid = h * 0.5f, amp = (h - 16) * 0.5f;
        wave.startNewSubPath (x0, mid);
        for (auto& [t, p] : pts) wave.lineTo (view.timeToX (t), mid - amp * std::sqrt (p));
        for (auto r = pts.rbegin(); r != pts.rend(); ++r) wave.lineTo (view.timeToX (r->first), mid + amp * std::sqrt (r->second));
        wave.closeSubPath();
        g.setColour (col::record.withAlpha (0.75f));
        g.fillPath (wave);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.setFont (font (11, true));
        g.drawText ("Recording", (int) x0 + 6, 6, 80, 14, juce::Justification::centredLeft);
    }

    // an instrument track being recorded: a red take with the notes as they're played (held notes grow)
    if (view.st.isRecording() && view.st.trackInfo (track).armed && view.st.trackInfo (track).instrument)
    {
        const auto notes = view.st.liveRecordedNotes (track);
        const double now = view.st.position();
        const double from = notes.empty() ? view.st.recordStartedAt() : juce::jmin (view.st.recordStartedAt(), notes.front().start);
        const float x0 = view.timeToX (from), x1 = view.timeToX (now);
        if (x1 > x0)
        {
            g.setColour (col::record.withAlpha (0.18f));
            g.fillRoundedRectangle (x0, 4, juce::jmax (3.0f, x1 - x0), h - 8, 5);
            g.setColour (col::record.withAlpha (0.8f));
            g.drawRoundedRectangle (x0, 4, juce::jmax (3.0f, x1 - x0), h - 8, 5, 1.2f);
            int lo = 127, hi = 0;
            for (auto& n : notes) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
            if (hi - lo < 12) { const int mid = (lo + hi) / 2; lo = mid - 6; hi = mid + 6; }
            const float top = 22, bottom = h - 8.0f, rowH = juce::jmax (2.0f, (bottom - top) / (float) (hi - lo + 1));
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            for (auto& n : notes)
            {
                const float nx0 = view.timeToX (n.start), nx1 = view.timeToX (n.end < 0 ? now : n.end);
                const float y = bottom - (float) (n.pitch - lo + 1) * rowH;
                g.fillRoundedRectangle (nx0, y, juce::jmax (2.0f, nx1 - nx0), juce::jmax (2.0f, rowH - 1), 1.5f);
            }
            g.setFont (font (11, true));
            g.drawText ("Recording", (int) x0 + 6, 6, 80, 14, juce::Justification::centredLeft);
        }
    }

    auto drawRegion = [&] (const Region& r, double start, double len, float alpha) {
        const float x = view.timeToX (start), rw = (float) (len * view.pps);
        if (x > w || x + rw < 0) return;
        auto box = juce::Rectangle<float> (x, 4, juce::jmax (3.0f, rw), h - 8);
        const bool sel = r.id == view.selected;
        g.setGradientFill (juce::ColourGradient (tc.withAlpha (0.34f * alpha), 0, box.getY(), tc.withAlpha (0.16f * alpha), 0, box.getBottom(), false));
        g.fillRoundedRectangle (box, 6);
        g.setGradientFill (juce::ColourGradient (tc.brighter (0.12f).withAlpha (alpha), 0, box.getY(), tc.withAlpha (alpha), 0, box.getY() + 16, false));
        g.fillRoundedRectangle (box.withHeight (16), 6);
        g.fillRect (box.withHeight (8).withY (box.getY() + 8));
        if (sel)
        {
            g.setColour (juce::Colours::white.withAlpha (0.18f));
            g.drawRoundedRectangle (box.expanded (1.5f), 7, 3.0f);
        }
        g.setColour (sel ? juce::Colours::white : tc.brighter (0.35f).withAlpha (0.8f * alpha));
        g.drawRoundedRectangle (box, 6, sel ? 1.6f : 1.0f);
        g.setColour ((tc.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white).withAlpha (0.85f * alpha));
        g.setFont (font (11.5f, true));
        juce::String label (r.name);
        if (std::abs (r.transpose) > 0.001f) label << "  " << (r.transpose > 0 ? "+" : "") << juce::String (r.transpose, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") << " st";
        if (r.reversed) label << "  (reversed)";
        if (std::abs (r.gainDb) > 0.05f) label << "  " << juce::String (r.gainDb, 1) << " dB";
        auto title = box.withHeight (16).reduced (6, 0);
        const float visR = juce::jmin (box.getRight(), w), visL = juce::jmax (box.getX(), 0.0f);
        if (visR - visL >= 56)   // the clip's own FX button (lit when it has effects of its own), at the right of what's on screen
        {
            const auto fx = juce::Rectangle<float> (visR - 30, box.getY() + 2, 24, 12);
            const int n = view.st.numClipEffects (r.id);
            g.setColour (n > 0 ? col::accent.withAlpha (alpha) : juce::Colours::black.withAlpha (0.28f * alpha));
            g.fillRoundedRectangle (fx, 3);
            g.setColour (juce::Colours::white.withAlpha ((n > 0 ? 1.0f : 0.75f) * alpha));
            g.setFont (font (9.5f, true));
            g.drawText ("FX", fx, juce::Justification::centred);
            title.setRight (fx.getX() - 4);
        }
        g.setColour ((tc.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white).withAlpha (0.85f * alpha));
        g.setFont (font (11.5f, true));
        g.drawText (label, title.toNearestInt(), juce::Justification::centredLeft, true);
        if (r.fadeIn > 0 || r.fadeOut > 0)   // fade shapes
        {
            g.setColour (juce::Colours::white.withAlpha (0.6f * alpha));
            const float fi = (float) (r.fadeIn * view.pps), fo = (float) (r.fadeOut * view.pps);
            if (fi > 1) g.drawLine (box.getX(), box.getBottom(), box.getX() + fi, box.getY() + 16, 1.2f);
            if (fo > 1) g.drawLine (box.getRight() - fo, box.getY() + 16, box.getRight(), box.getBottom(), 1.2f);
        }

        auto body = box.withTrimmedTop (18).reduced (2, 3);
        g.saveState();
        g.reduceClipRegion (body.toNearestInt());
        if (! r.midi && ! r.file.empty())
        {
            const int pps = 200;
            auto& pk = view.st.peaks (r.file, pps);
            const float mid = body.getCentreY(), half = body.getHeight() * 0.5f;
            g.setColour (tc.brighter (0.55f).withAlpha (0.95f * alpha));
            const int x0 = juce::jmax ((int) body.getX(), 0), x1 = juce::jmin ((int) body.getRight(), (int) w);
            const double offsetHere = r.offset + (start - r.start) * 0.0;   // same source offset while dragging
            for (int px = x0; px < x1; ++px)
            {
                double tt = offsetHere + (view.xToTime ((float) px) - start) * r.rate;   // where in the source
                if (r.loopLength > 0) tt = std::fmod (tt, r.loopLength);                // loops repeat
                const int i0 = (int) (tt * pps), i1 = juce::jmax (i0 + 1, (int) ((tt + r.rate / view.pps) * pps));
                float m = 0;
                for (int i = juce::jmax (0, i0); i < juce::jmin ((int) pk.size(), i1); ++i)
                    m = juce::jmax (m, pk[(size_t) i]);
                if (m > 0.002f)
                    g.drawVerticalLine (px, mid - m * half, mid + m * half);
            }
        }
        else if (r.midi)
        {
            auto notes = view.st.regionNotes (r.id);
            if (! notes.empty())
            {
                int lo = 127, hi = 0;
                for (auto& n : notes) lo = juce::jmin (lo, n.pitch), hi = juce::jmax (hi, n.pitch);
                const float rows = (float) juce::jmax (8, hi - lo + 1);
                const double startBeat = view.st.secondsToBeats (r.start);
                g.setColour (tc.brighter (0.6f).withAlpha (alpha));
                for (auto& n : notes)
                {
                    const double ns = view.st.beatsToSeconds (startBeat + n.startBeat) - r.start + start;
                    const double ne = view.st.beatsToSeconds (startBeat + n.startBeat + n.lengthBeats) - r.start + start;
                    const float ny = body.getBottom() - (n.pitch - lo + 1) * body.getHeight() / rows;
                    g.fillRoundedRectangle (juce::Rectangle<float> (view.timeToX (ns), ny, juce::jmax (2.0f, (float) ((ne - ns) * view.pps) - 1),
                                                                    juce::jmax (2.0f, body.getHeight() / rows - 1)), 1.5f);
                }
            }
        }
        g.restoreState();
    };

    for (auto& r : regions)
    {
        if (drag != Drag::none && r.id == dragged.id && ! copying)
            continue;
        drawRegion (r, r.start, r.length, 1.0f);   // Alt+drag: the original stays where it is
    }
    if (drag != Drag::none && previewTrack == track)
    {
        drawRegion (dragged, previewStart, previewLen, 0.85f);
        if (copying)
        {
            g.setColour (juce::Colours::white);
            g.setFont (font (16, true));
            g.drawText ("+", (int) view.timeToX (previewStart) + 4, getHeight() - 22, 18, 18, juce::Justification::centred);
        }
    }
    else if (drag != Drag::none && ! copying)
        drawRegion (dragged, dragged.start, dragged.length, 0.3f);
    if (ghostOn)
    {
        Region gr = dragged;
        g.setColour (col::accent.withAlpha (0.25f));
        g.fillRoundedRectangle (view.timeToX (ghostStart), 4, (float) (ghostLen * view.pps), h - 8, 5);
    }
    if (dropHover && dropEffect)
    {
        g.setColour (col::accent.withAlpha (0.18f));
        g.fillRect (getLocalBounds());
        g.setColour (col::accent.brighter (0.3f));
        g.setFont (font (13, true));
        g.drawText ("Drop to add the effect to this track", getLocalBounds(), juce::Justification::centred);
    }
    else if (dropHover)
    {
        g.setColour (col::accent.withAlpha (0.8f));
        g.drawVerticalLine ((int) view.timeToX (dropTime), 0, h);
        g.setFont (font (12));
        g.drawText ("Drop to import here", (int) view.timeToX (dropTime) + 6, 6, 200, 18, juce::Justification::centredLeft);
    }
    paintAutomation (g);
    g.setColour (col::line);
    g.drawLine (0, h - 0.5f, w, h - 0.5f);
}

int Lane::autoPointAt (juce::Point<float> p) const
{
    for (int i = (int) autoPts.size() - 1; i >= 0; --i)
        if (p.getDistanceFrom ({ view.timeToX (autoPts[(size_t) i].time), autoY (autoPts[(size_t) i].value) }) < 7.0f) return i;
    return -1;
}

void Lane::paintAutomation (juce::Graphics& g)
{
    autoId = view.st.shownAutomation (track);
    if (autoId.empty()) { autoPts.clear(); return; }
    if (autoDrag < 0) autoPts = view.st.automation (track, autoId);
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setColour (juce::Colours::black.withAlpha (0.35f));   // the regions stay visible underneath
    g.fillRect (getLocalBounds());
    const auto c = col::accent.brighter (0.4f);
    std::string name = autoId;
    for (auto& p : view.st.automationParams (track)) if (p.id == autoId) { name = p.name; break; }
    juce::Path line;
    if (autoPts.empty())
    {
        const float y = autoY (view.st.automationValue (track, autoId));
        line.startNewSubPath (0, y); line.lineTo (w, y);
    }
    else
    {
        line.startNewSubPath (0, autoY (autoPts.front().value));
        for (auto& p : autoPts) line.lineTo (view.timeToX (p.time), autoY (p.value));
        line.lineTo (w, autoY (autoPts.back().value));
    }
    g.setColour (c.withAlpha (0.12f));
    juce::Path fill (line);
    fill.lineTo (w, h); fill.lineTo (0, h); fill.closeSubPath();
    g.fillPath (fill);
    g.setColour (c);
    g.strokePath (line, juce::PathStrokeType (2.0f));
    for (size_t i = 0; i < autoPts.size(); ++i)
    {
        const float x = view.timeToX (autoPts[i].time);
        if (x < -8 || x > w + 8) continue;
        g.setColour ((int) i == autoDrag ? juce::Colours::white : c);
        g.fillEllipse (x - 4.5f, autoY (autoPts[i].value) - 4.5f, 9, 9);
        g.setColour (col::bg);
        g.drawEllipse (x - 4.5f, autoY (autoPts[i].value) - 4.5f, 9, 9, 1.2f);
    }
    const float v = autoDrag >= 0 && autoDrag < (int) autoPts.size() ? autoPts[(size_t) autoDrag].value : view.st.automationValue (track, autoId);
    g.setFont (font (11.5f, true));
    g.setColour (c);
    const juce::String label = juce::String (name) + "   " + view.st.automationText (track, autoId, v)
                             + (view.st.automationWrite() ? "   - writing" : "");
    g.drawText (label, 8, 3, (int) w - 16, 15, juce::Justification::centredLeft);
}

bool Lane::autoMouseDown (const juce::MouseEvent& e)
{
    if (autoId.empty()) return false;
    const auto p = e.position;
    const int hit = autoPointAt (p);
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.addItem (1, "Delete point", hit >= 0);
        m.addItem (2, "Clear this lane");
        m.addItem (3, "Hide automation");
        m.showMenuAsync ({}, [this, hit] (int r) {
            if (r == 1) view.st.removeAutomationPoint (track, autoId, hit);
            if (r == 2) view.st.clearAutomation (track, autoId);
            if (r == 3) view.st.showAutomation (track, {});
            if (r && view.changed) view.changed();
            repaint();
        });
        return true;
    }
    if (hit >= 0 && e.getNumberOfClicks() > 1) { view.st.removeAutomationPoint (track, autoId, hit); autoDrag = -1; repaint(); return true; }
    if (hit >= 0) autoDrag = hit;
    else
    {
        const double t = view.snap ? view.snapTime (view.xToTime (p.x)) : juce::jmax (0.0, view.xToTime (p.x));
        autoDrag = view.st.addAutomationPoint (track, autoId, t, autoV (p.y));
        autoPts = view.st.automation (track, autoId);
    }
    drag = Drag::autoPoint;
    repaint();
    return true;
}

void Lane::mouseMove (const juce::MouseEvent& e)
{
    if (! autoId.empty())
    {
        setMouseCursor (autoPointAt (e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor);
        return;
    }
    auto* r = regionAt ((float) e.x);
    const auto z = r ? zoneOf (*r, (float) e.x) : Drag::none;
    setMouseCursor (z == Drag::trimLeft || z == Drag::trimRight ? juce::MouseCursor::LeftRightResizeCursor
                    : z == Drag::move ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void Lane::mouseDown (const juce::MouseEvent& e)
{
    view.selectedTrack = track;
    if (autoMouseDown (e)) return;   // the automation lane is shown: clicks edit its points
    auto* r = regionAt ((float) e.x);
    if (! r)
    {
        view.selected = 0;
        if (! e.mods.isPopupMenu())
            view.st.setPosition (view.snapTime (view.xToTime ((float) e.x)));
        if (view.changed) view.changed();
        return;
    }
    view.selected = r->id;
    if (! e.mods.isPopupMenu())   // its FX button: effects on this clip only
    {
        const float x = view.timeToX (r->start), visR = juce::jmin (x + (float) (r->length * view.pps), (float) getWidth()), visL = juce::jmax (x, 0.0f);
        if (visR - visL >= 56 && e.position.x >= visR - 30 && e.position.x <= visR - 6 && e.position.y >= 5 && e.position.y <= 19)
        {
            const int key = view.st.clipEffectsKey (r->id);
            if (key != 0 && view.openEq) view.openEq (key);
            repaint();
            return;
        }
    }
    if (e.mods.isPopupMenu())
    {
        showRegionMenu (*r);
        repaint();
        return;
    }
    dragged = *r;
    drag = zoneOf (*r, (float) e.x);
    copying = e.mods.isAltDown() && drag != Drag::none;
    if (copying) drag = Drag::move;   // Alt+drag anywhere on it: a copy
    grabOffset = view.xToTime ((float) e.x) - r->start;
    previewStart = r->start;
    previewLen = r->length;
    previewTrack = track;
    repaint();
}

void Lane::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none)
        return;
    if (drag == Drag::autoPoint)
    {
        if (autoDrag < 0 || autoDrag >= (int) autoPts.size()) return;
        double t = view.snap && ! e.mods.isShiftDown() ? view.snapTime (view.xToTime (e.position.x)) : juce::jmax (0.0, view.xToTime (e.position.x));
        float v = autoV (e.position.y);
        if (e.mods.isShiftDown()) t = autoPts[(size_t) autoDrag].time;   // Shift: only up and down
        autoDrag = view.st.moveAutomationPoint (track, autoId, autoDrag, t, v);
        autoPts = view.st.automation (track, autoId);
        repaint();
        return;
    }
    const double t = view.xToTime ((float) e.x);
    if (drag == Drag::move)
    {
        previewStart = view.snapTime (t - grabOffset);
        if (! view.snap) previewStart = juce::jmax (0.0, t - grabOffset);
        const int over = trackAtY ? trackAtY (e.getEventRelativeTo (getParentComponent()).y) : track;
        if (over != previewTrack && ghost)
        {
            if (previewTrack != track) ghost (previewTrack, 0, 0, false);
            previewTrack = over;
        }
        if (previewTrack != track && ghost)
            ghost (previewTrack, previewStart, previewLen, true);
    }
    else if (drag == Drag::trimLeft)
    {
        const double end = dragged.start + dragged.length;
        double s = view.snapTime (t);
        s = juce::jlimit (juce::jmax (0.0, dragged.start - dragged.offset), end - 0.05, s);   // not before the recording
        previewStart = s;
        previewLen = end - s;
    }
    else
    {
        double en = juce::jmax (dragged.start + 0.05, view.snapTime (t));
        previewStart = dragged.start;
        previewLen = en - dragged.start;
    }
    repaint();
}

void Lane::mouseUp (const juce::MouseEvent& e)
{
    if (isLongPress (e))   // touch: hold still = the region's menu
    {
        drag = Drag::none;
        mouseDown (asRightClick (e));
        return;
    }
    if (drag == Drag::none)
        return;
    if (drag == Drag::autoPoint) { drag = Drag::none; autoDrag = -1; repaint(); if (view.changed) view.changed(); return; }
    const auto d = drag;
    drag = Drag::none;
    if (ghost && previewTrack != track) ghost (previewTrack, 0, 0, false);
    bool changed = false;
    if (d == Drag::move && copying && (std::abs (previewStart - dragged.start) > 1e-6 || previewTrack != track))
    {
        if (const auto id = view.st.copyRegion (dragged.id, previewStart, previewTrack)) { view.selected = id; changed = true; }
    }
    else if (d == Drag::move && (std::abs (previewStart - dragged.start) > 1e-6 || previewTrack != track))
        changed = view.st.moveRegion (dragged.id, previewStart, previewTrack);
    else if (d != Drag::move && (std::abs (previewStart - dragged.start) > 1e-6 || std::abs (previewLen - dragged.length) > 1e-6))
        changed = view.st.trimRegion (dragged.id, previewStart, previewLen);
    if (changed && view.changed) view.changed();
    repaint();
}

void Lane::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! autoId.empty()) return;   // points: handled in mouseDown
    if (auto* r = regionAt ((float) e.x))
    {
        if (r->midi && view.openPianoRoll) view.openPianoRoll (r->id);   // instrument region: its piano roll
        else view.st.setPosition (r->start);                                // audio: play from its start
        return;
    }
    if (view.st.trackInfo (track).instrument)   // double-click empty space on an instrument track: a new 1-bar region
    {
        const double beats = view.st.timeSigNumerator() * 4.0 / view.st.timeSigDenominator();
        const double barSec = view.st.beatsToSeconds (beats);
        const double at = std::floor (view.xToTime ((float) e.x) / barSec) * barSec;
        if (view.st.addMidiRegion (track, view.st.secondsToBeats (at), beats, {}))
        {
            auto rs = view.st.regions (track);
            for (auto& rr : rs) if (std::abs (rr.start - at) < 1e-6 && view.openPianoRoll) view.openPianoRoll (rr.id);
        }
        if (view.changed) view.changed();
    }
}

namespace {
    // the region's own settings, in a pop-up next to it
    struct RegionSettings : juce::Component
    {
        RegionSettings (View& v, const Region& rg) : view (v), r (rg)
        {
            auto setup = [this] (juce::Slider& s, juce::Label& l, const char* name, double lo, double hi, double val, const char* suffix, double step) {
                s.setSliderStyle (juce::Slider::LinearHorizontal);
                s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
                s.setRange (lo, hi, step);
                s.setValue (val, juce::dontSendNotification);
                s.setTextValueSuffix (suffix);
                s.onDragStart = [this] { view.st.beginEdit(); };
                l.setText (name, juce::dontSendNotification);
                l.setFont (font (12));
                addAndMakeVisible (s); addAndMakeVisible (l);
            };
            setup (gain, gainL, "Gain", -30, 12, r.gainDb, " dB", 0.1);
            gain.onValueChange = [this] { view.st.setRegionGain (r.id, (float) gain.getValue()); changed(); };
            setup (transpose, transL, r.midi ? "Transpose (notes)" : "Transpose", -24, 24, r.transpose, " st", r.midi ? 1.0 : 0.01);
            if (! r.midi && (r.keyRoot >= 0 || r.note >= 0))
            {
                key.setFont (font (12, true));
                key.setColour (juce::Label::textColourId, col::accent.brighter (0.3f));
                addAndMakeVisible (key);
            }
            showKey();
            transpose.onValueChange = [this] {
                showKey();
                if (r.midi) { const float by = (float) transpose.getValue() - lastMidi; lastMidi = (float) transpose.getValue(); view.st.setRegionTranspose (r.id, by); }
                else view.st.setRegionTranspose (r.id, (float) transpose.getValue());
                changed();
            };
            if (! r.midi)
            {
                setup (fadeIn, inL, "Fade in", 0, juce::jmin (10.0, r.length), r.fadeIn, " s", 0.01);
                setup (fadeOut, outL, "Fade out", 0, juce::jmin (10.0, r.length), r.fadeOut, " s", 0.01);
                fadeIn.onValueChange = fadeOut.onValueChange = [this] { view.st.setRegionFades (r.id, fadeIn.getValue(), fadeOut.getValue()); changed(); };
                reverse.setClickingTogglesState (true);
                reverse.setToggleState (r.reversed, juce::dontSendNotification);
                reverse.onClick = [this] { view.st.setRegionReversed (r.id, reverse.getToggleState()); changed(); };
                addAndMakeVisible (reverse);
            }
            setSize (380, r.midi ? 80 : 210);
        }
        void changed() { if (view.changed) view.changed(); }
        void showKey()
        {
            if (! key.isVisible()) return;
            SampleAnalysis a; a.keyRoot = r.keyRoot; a.minor = r.minor; a.note = r.note;
            const int semis = (int) std::round (transpose.getValue());
            key.setText ("Key: " + juce::String (transposedName (a, 0)) + (semis ? "  ->  " + juce::String (transposedName (a, semis)) : juce::String())
                         + (r.bpm > 0 ? "   (stays on tempo)" : ""), juce::dontSendNotification);
        }
        void resized() override
        {
            auto b = getLocalBounds().reduced (10);
            for (auto [s, l] : { std::pair { &gain, &gainL }, std::pair { &transpose, &transL }, std::pair { &fadeIn, &inL }, std::pair { &fadeOut, &outL } })
            {
                if (! s->isVisible()) continue;
                auto row = b.removeFromTop (30);
                l->setBounds (row.removeFromLeft (120));
                s->setBounds (row);
                if (s == &transpose && key.isVisible()) key.setBounds (b.removeFromTop (20).withTrimmedLeft (120));
            }
            if (reverse.isVisible()) reverse.setBounds (b.removeFromTop (28).withWidth (100));
        }
        View& view;
        Region r;
        float lastMidi = 0;
        juce::Slider gain, transpose, fadeIn, fadeOut;
        juce::Label gainL, transL, inL, outL, key;
        juce::TextButton reverse { "Reverse" };
    };
}

void Lane::showRegionMenu (const Region& r)
{
    juce::PopupMenu m;
    const double ph = view.st.position();
    m.addItem (1, "Split at playhead", ph > r.start && ph < r.start + r.length);
    m.addItem (2, "Duplicate");
    m.addItem (3, "Delete");
    m.addItem (12, "Effects on this clip only" + juce::String (view.st.numClipEffects (r.id) > 0
                                 ? " (" + juce::String (view.st.numClipEffects (r.id)) + ")..." : juce::String ("...")));
    m.addSeparator();
    m.addItem (4, "Play from here");
    if (r.midi) m.addItem (5, "Edit notes (piano roll)");
    if (r.midi && (view.st.noteRepeat (track) > 0 || view.st.chordType (track) > 0))
        m.addItem (9, "Make the repeats / chords into notes");
    if (! r.midi && ! r.file.empty())
    {
        if (r.bpm > 0) m.addItem (11, "Play at its own speed (stop following the song's tempo)");
        else m.addItem (10, "Match to the song's tempo (stretch)");
    }
    if (! r.midi && ! r.file.empty()) m.addItem (7, "Make a sampler from this audio");
    if (! r.midi && ! r.file.empty()) m.addItem (8, "Turn the melody into MIDI notes");
    m.addItem (6, "Region settings (gain, transpose" + juce::String (r.midi ? ")..." : ", fades, reverse)..."));
    const auto id = r.id; const auto start = r.start;
    m.showMenuAsync ({}, [this, id, start, ph] (int res) {
        bool ch = false;
        if (res == 1) ch = view.st.splitRegion (id, ph);
        if (res == 2) ch = view.st.duplicateRegion (id);
        if (res == 3) { ch = view.st.deleteRegion (id); view.selected = 0; }
        if (res == 4) view.st.setPosition (start);
        if (res == 5 && view.openPianoRoll) view.openPianoRoll (id);
        if (res == 9) ch = view.st.bakeLivePlay (id);
        if (res == 12) { const int key = view.st.clipEffectsKey (id); if (key != 0 && view.openEq) view.openEq (key); }
        if (res == 11) ch = view.st.warpRegion (id, 0, 0);
        if (res == 10)
            for (auto& rg : view.st.regions (track))
                if (rg.id == id)
                {
                    const auto& a = Studio::analysis (rg.file);
                    view.st.setRegionAnalysis (id, a);
                    if (a.bpm > 0 && a.beats >= 2) ch = view.st.warpRegion (id, a.bpm, a.beats);
                    else   // no steady beat: taken to be at the song's tempo now, so it follows tempo changes from here
                        ch = view.st.warpRegion (id, view.st.tempo(), rg.length * view.st.tempo() / 60.0);
                }
        if (res == 8)
        {
            juce::MouseCursor::showWaitCursor();
            const int nt = view.st.audioToMidi (id);   // onto a new Blenda track: load the instrument you want
            juce::MouseCursor::hideWaitCursor();
            if (nt < 0)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No melody found",
                    "Roomtune couldn't hear a clear melody here. It works on one note at a time: singing, humming, a bass line or a lead, not chords or drums.");
            else
            {
                view.selectedTrack = nt;
                if (view.changed) view.changed();
            }
        }
        if (res == 7)
            for (auto& rg : view.st.regions (track))
                if (rg.id == id && view.makeSampler) view.makeSampler (rg.file, rg.name);
        if (res == 6)
            for (auto& rg : view.st.regions (track))
                if (rg.id == id)
                {
                    const float x = view.timeToX (rg.start + rg.length * 0.5);
                    juce::CallOutBox::launchAsynchronously (std::make_unique<RegionSettings> (view, rg),
                                                            localAreaToGlobal (juce::Rectangle<int> ((int) x, 4, 1, getHeight() - 8)), nullptr);
                }
        if (ch && view.changed) view.changed();
    });
}

bool Lane::isInterestedInDragSource (const SourceDetails& d)
{
    return LoopBrowser::loopFor (d.description) != nullptr || ! LoopBrowser::effectFor (d.description).empty()
           || ! LoopBrowser::soundFor (d.description).empty();
}

void Lane::itemDragMove (const SourceDetails& d)
{
    dropEffect = ! LoopBrowser::effectFor (d.description).empty();
    dropHover = true;
    dropTime = view.snapTime (view.xToTime ((float) d.localPosition.x));
    repaint();
}

void Lane::itemDragExit (const SourceDetails&) { dropHover = false; repaint(); }

void Lane::itemDropped (const SourceDetails& d)
{
    dropHover = false;
    repaint();
    if (auto* l = LoopBrowser::loopFor (d.description))
        if (view.dropLoop) view.dropLoop (*l, track, view.snapTime (view.xToTime ((float) d.localPosition.x)));
    const auto fx = LoopBrowser::effectFor (d.description);
    if (! fx.empty() && view.dropEffect) view.dropEffect (track, fx);
    const auto snd = LoopBrowser::soundFor (d.description);
    if (! snd.empty() && view.dropSound) view.dropSound (snd, track);
}

bool Lane::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"))
            return true;
    return false;
}

void Lane::fileDragMove (const juce::StringArray&, int x, int)
{
    dropHover = true;
    dropTime = view.snapTime (view.xToTime ((float) x));
    repaint();
}

void Lane::fileDragExit (const juce::StringArray&) { dropHover = false; repaint(); }

juce::PropertiesFile& appSettings()
{
    static juce::PropertiesFile p ([] {
        juce::PropertiesFile::Options o;
        o.applicationName = "Roomtone"; o.filenameSuffix = ".settings"; o.folderName = "Roomtone"; o.osxLibrarySubFolder = "Application Support";
        return o; }());
    return p;
}

// favourites: sounds (preset files), loops and transitions, by file name (the same on every computer)
namespace {
    juce::StringArray& favs()
    {
        static juce::StringArray f = [] { juce::StringArray a; a.addTokens (appSettings().getValue ("favorites"), "|", ""); a.removeEmptyStrings(); return a; }();
        return f;
    }
    juce::String favKey (const std::string& path) { auto f = juce::File (juce::String (path)); return f.getParentDirectory().getFileName() + "/" + f.getFileName(); }
}
bool isFavorite (const std::string& path) { return favs().contains (favKey (path)); }
void toggleFavorite (const std::string& path)
{
    const auto k = favKey (path);
    if (favs().contains (k)) favs().removeString (k); else favs().add (k);
    appSettings().setValue ("favorites", favs().joinIntoString ("|"));
    appSettings().saveIfNeeded();
}

namespace {

// a sample just dragged in: what it is, and (if it has a beat) whether it should follow the song's tempo
void afterDrop (View& view, uint64_t id, const std::string& file)
{
    juce::MouseCursor::showWaitCursor();
    const auto a = Studio::analysis (file);
    juce::MouseCursor::hideWaitCursor();
    view.st.setRegionAnalysis (id, a);
    if (a.note >= 0 || a.seconds < 1.0) { if (view.changed) view.changed(); return; }   // a one-shot (a hit or a single note)
    // no steady beat found (a vocal, a pad, a melody): it's taken to be at the song's tempo now, so it still follows tempo changes
    const bool guessed = a.bpm <= 0 || a.beats < 2;
    auto w = a;
    if (guessed) { w.bpm = view.st.tempo(); w.beats = a.seconds * w.bpm / 60.0; }
    const auto choice = appSettings().getValue ("stretchDropped", "ask");
    auto match = [&view, id, w] { view.st.warpRegion (id, w.bpm, w.beats); if (view.changed) view.changed(); };
    if (choice == "always") { match(); return; }
    if (choice == "never") { if (view.changed) view.changed(); return; }
    const auto key = transposedName (a, 0);
    auto opts = juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
        .withTitle ("Match it to the song?")
        .withMessage ((guessed ? juce::String ("This sample has no steady beat") + (key.empty() ? juce::String() : " (" + juce::String (key) + ")")
                                 + ", so Roomtune takes it as being at the song's tempo now. "
                               : "This sample is about " + juce::String (a.bpm, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM ("
                                 + juce::String (a.beats, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " beats"
                                 + (key.empty() ? juce::String() : ", " + juce::String (key)) + "). ") + "The song is at "
                      + juce::String (view.st.tempo(), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM.\n\n"
                      "Stretch it to the song's tempo? It keeps its pitch, follows tempo changes, and stays on tempo when you change its key "
                      "(Region settings > Transpose).")
        .withButton ("Stretch to the song", 1).withButton ("Always stretch", 2).withButton ("Keep its speed", 3).withButton ("Never ask", 4);
    juce::AlertWindow::showAsync (opts, [&view, id, w] (int r) {
        if (r == 2) { appSettings().setValue ("stretchDropped", "always"); appSettings().saveIfNeeded(); }
        if (r == 4) { appSettings().setValue ("stretchDropped", "never"); appSettings().saveIfNeeded(); }
        if (r == 1 || r == 2) view.st.warpRegion (id, w.bpm, w.beats);
        if (view.changed) view.changed();
    });
}
} // namespace

void Lane::filesDropped (const juce::StringArray& files, int x, int)
{
    dropHover = false;
    double at = view.snapTime (view.xToTime ((float) x));
    int t = track;
    bool any = false;
    for (auto& f : files)
    {
        juce::File file (f);
        if (! file.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"))
            continue;
        if (view.st.trackInfo (t).instrument)   // audio goes on an audio track
            t = view.st.addAudioTrack (file.getFileNameWithoutExtension().toStdString());
        const auto before = view.st.regions (t);
        if (view.st.addAudioRegion (t, f.toStdString(), at))
        {
            any = true;
            for (auto& rg : view.st.regions (t))   // the new one
                if (std::none_of (before.begin(), before.end(), [&rg] (const Region& o) { return o.id == rg.id; }))
                    afterDrop (view, rg.id, f.toStdString());
        }
        t = view.st.addAudioTrack (file.getFileNameWithoutExtension().toStdString());   // next file: its own track
    }
    if (any && view.st.regions (t).empty()) view.st.deleteTrack (t);   // the spare track made for a next file
    if (view.changed) view.changed();
}

// ============================================================================ TracksArea

TracksArea::TracksArea (View& v) : view (v)
{
    addTrack.onClick = [this] { if (addTrackMenu) addTrackMenu(); };
    addAndMakeVisible (addTrack);
}

void TracksArea::rebuild()
{
    headers.clear();
    lanes.clear();
    for (int i = 0; i < view.st.numTracks(); ++i)
    {
        auto* h = headers.add (new TrackHeader (view, i));
        auto* l = lanes.add (new Lane (view, i));
        l->trackAtY = [this] (int y) { return juce::jlimit (0, juce::jmax (0, lanes.size() - 1), y / rowH); };
        l->ghost = [this] (int t, double s, double len, bool on) {
            if (auto* other = lanes[t]) other->setGhost (s, len, on);
        };
        addAndMakeVisible (h);
        addAndMakeVisible (l);
    }
    resized();
    repaint();
}

void TracksArea::update()
{
    for (auto* h : headers) h->update();
    for (auto* l : lanes) l->repaint();
}

void TracksArea::meters()
{
    const bool rec = view.st.isRecording();
    if (! rec && ! view.liveTakes.empty()) { view.liveTakes.clear(); for (auto* l : lanes) l->repaint(); }
    const double now = view.st.position();
    for (auto* h : headers)
    {
        const auto info = view.st.trackInfo (h->track);
        const bool fromInput = info.armed && ! info.instrument;
        const auto lv = fromInput ? view.st.trackInputLevel (h->track) : view.st.trackLevel (h->track);
        h->setLevel (lv, fromInput);
        if (rec && info.armed && info.instrument && h->track < lanes.size())
            lanes[h->track]->repaint();   // the notes being played in, drawn as they come
        if (rec && fromInput)
        {
            auto& take = view.liveTakes[h->track];
            const float peak = juce::Decibels::decibelsToGain (juce::jmax (lv.leftDb, lv.rightDb), -100.0f);
            if (take.empty() || now > take.back().first) take.push_back ({ now, juce::jlimit (0.0f, 1.0f, peak) });
            if (h->track < lanes.size()) lanes[h->track]->repaint();
        }
    }
}

void TracksArea::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    if (headers.isEmpty())
    {
        g.setColour (col::dim);
        g.setFont (font (16));
        g.drawText ("Add a track to start: a voice or audio track, an instrument, or drag an audio file here.",
                    getLocalBounds().withTrimmedTop (rowH).withHeight (40), juce::Justification::centred);
    }
}

void TracksArea::resized()
{
    for (int i = 0; i < headers.size(); ++i)
    {
        headers[i]->setBounds (0, i * rowH, headerW, rowH);
        lanes[i]->setBounds (headerW, i * rowH, getWidth() - headerW, rowH);
    }
    addTrack.setBounds (12, headers.size() * rowH + 12, headerW - 24, 32);
}

// ============================================================================ Playhead

void Playhead::paint (juce::Graphics& g)
{
    const float x = view.timeToX (view.st.position());
    if (x < 0 || x > getWidth()) return;
    g.setColour (col::playhead.withAlpha (0.9f));
    g.drawLine (x, 0, x, (float) getHeight(), 1.5f);
    juce::Path tri;
    tri.addTriangle (x - 6, 0, x + 6, 0, x, 8);
    g.fillPath (tri);
}

// ============================================================================ Mixer

MixerStrip::MixerStrip (View& v, int t) : track (t), view (v)
{
    name.setJustificationType (juce::Justification::centred);
    name.setFont (font (13, true));
    addAndMakeVisible (name);
    fader.setRange (-60, 6, 0.1);
    fader.setSkewFactorFromMidPoint (-12);
    fader.setDoubleClickReturnValue (true, 0);
    fader.setTextValueSuffix (" dB");
    fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
    fader.onDragStart = [this] { view.st.beginEdit(); };
    fader.onValueChange = [this] {
        if (track < 0) view.st.setMasterVolumeDb ((float) fader.getValue());
        else view.st.setTrackVolumeDb (track, (float) fader.getValue());
    };
    addAndMakeVisible (fader);
    fx.setTooltip (track < 0 ? "Effects on the whole mix (the master)" : "This track's effects (EQ, reverb, your plug-ins...)");
    fx.onClick = [this] { if (view.openEq) view.openEq (track < 0 ? Studio::masterTrack : track); };
    fx.setColour (juce::TextButton::buttonColourId, col::line);
    addAndMakeVisible (fx);
    if (track >= 0)
    {
        out.setTooltip ("Where this track plays to: the master, or a bus");
        out.onClick = [this] {
            juce::PopupMenu m;
            const int cur = view.st.trackOutput (track);
            m.addItem (1, "Master", true, cur < 0);
            for (int t = 0; t < view.st.numTracks(); ++t)
                if (t != track && view.st.isBus (t))
                    m.addItem (100 + t, juce::String (view.st.trackInfo (t).name), true, cur == t);
            m.addSeparator();
            m.addItem (2, "New bus...");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&out), [this] (int r) {
                if (r == 1) view.st.setTrackOutput (track, -1);
                else if (r == 2)
                {
                    int n = 1;
                    for (int t = 0; t < view.st.numTracks(); ++t) if (view.st.isBus (t)) ++n;
                    const int b = view.st.addBusTrack ("Bus " + std::to_string (n));
                    view.st.setTrackOutput (track, b);
                }
                else if (r >= 100 && ! view.st.setTrackOutput (track, r - 100))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Can't send it there",
                                                            "That bus already plays into this one, so the sound would loop.");
                if (r > 0 && view.changed) view.changed();
            });
        };
        out.setColour (juce::TextButton::buttonColourId, col::line);
        addAndMakeVisible (out);
    }
    if (track < 0)
    {
        master.setTooltip ("Master the song: tone, glue compression, width and loudness on the whole mix");
        master.onClick = [this] { if (view.openMastering) view.openMastering(); };
        addAndMakeVisible (master);
    }
    if (track >= 0)
    {
        pan.setRange (-1, 1, 0.01);
        pan.setDoubleClickReturnValue (true, 0);
        pan.onValueChange = [this] { view.st.setTrackPan (track, (float) pan.getValue()); };
        pan.onDragStart = [this] { view.st.beginEdit(); };
        addAndMakeVisible (pan);
        for (auto* b : { &mute, &solo }) { b->setClickingTogglesState (true); b->setColour (juce::TextButton::buttonColourId, col::line); addAndMakeVisible (*b); }
        mute.setColour (juce::TextButton::buttonOnColourId, col::mute);
        solo.setColour (juce::TextButton::buttonOnColourId, col::solo);
        mute.onClick = [this] { view.st.setTrackMute (track, mute.getToggleState()); if (view.changed) view.changed(); };
        solo.onClick = [this] { view.st.setTrackSolo (track, solo.getToggleState()); if (view.changed) view.changed(); };
    }
    update();
}

void MixerStrip::update()
{
    if (track < 0)
    {
        name.setText ("Master", juce::dontSendNotification);
        fx.setButtonText (view.st.trackEffects (Studio::masterTrack).empty() ? "FX" : "FX " + juce::String ((int) view.st.trackEffects (Studio::masterTrack).size()));
        if (! fader.isMouseButtonDown()) fader.setValue (view.st.masterVolumeDb(), juce::dontSendNotification);
        return;
    }
    auto info = view.st.trackInfo (track);
    name.setText (info.name, juce::dontSendNotification);
    name.setColour (juce::Label::textColourId, juce::Colour (info.colour).brighter (0.3f));
    if (! fader.isMouseButtonDown()) fader.setValue (info.volumeDb, juce::dontSendNotification);
    if (! pan.isMouseButtonDown()) pan.setValue (info.pan, juce::dontSendNotification);
    mute.setToggleState (info.mute, juce::dontSendNotification);
    solo.setToggleState (info.solo, juce::dontSendNotification);
    out.setButtonText (info.output < 0 ? juce::String ("Out: Master") : "Out: " + juce::String (view.st.trackInfo (info.output).name));
    fx.setButtonText (view.st.trackEffects (track).empty() ? "FX" : "FX " + juce::String ((int) view.st.trackEffects (track).size()));
    if (info.bus) name.setText (info.name + "  (bus)", juce::dontSendNotification);
}

void MixerStrip::paint (juce::Graphics& g)
{
    auto card = getLocalBounds().toFloat().reduced (3);
    g.setGradientFill (juce::ColourGradient (track < 0 ? col::panel3 : col::panel2.brighter (0.03f), 0, card.getY(), col::panel.darker (0.05f), 0, card.getBottom(), false));
    g.fillRoundedRectangle (card, 8);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawRoundedRectangle (card.reduced (0.5f), 8, 1);
    auto m = meterArea.toFloat();
    g.setColour (col::bg);
    g.fillRoundedRectangle (m, 2);
    auto bar = [&] (float db, juce::Rectangle<float> r) {
        const float v = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
        auto lit = r.withTrimmedTop (r.getHeight() * (1 - v));
        g.setGradientFill (juce::ColourGradient (col::record, r.getX(), r.getY(), col::play, r.getX(), r.getBottom(), false));
        g.fillRect (lit);
    };
    bar (level.leftDb, m.withWidth (m.getWidth() / 2 - 1));
    bar (level.rightDb, m.withTrimmedLeft (m.getWidth() / 2 + 1));
    g.setColour (col::bg.withAlpha (0.55f));   // LED segments
    for (float y = m.getY() + 3; y < m.getBottom(); y += 3) g.drawHorizontalLine ((int) y, m.getX(), m.getRight());
    g.setColour (col::dim.withAlpha (0.7f));   // 0 dB mark
    const float zero = m.getBottom() - m.getHeight() * (60.0f / 66.0f);
    g.drawHorizontalLine ((int) zero, m.getX() - 3, m.getRight());
}

void MixerStrip::resized()
{
    auto r = getLocalBounds().reduced (8);
    name.setBounds (r.removeFromTop (20));
    fx.setBounds (r.removeFromTop (24).reduced (2, 0)); r.removeFromTop (3);
    if (track >= 0)
    {
        out.setBounds (r.removeFromBottom (22).reduced (2, 0)); r.removeFromBottom (3);
        auto row = r.removeFromTop (24);
        mute.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 0));
        solo.setBounds (row.reduced (2, 0));
        pan.setBounds (r.removeFromTop (44).withSizeKeepingCentre (40, 40));
    }
    else
    {
        master.setBounds (r.removeFromTop (26).reduced (2, 0));
        r.removeFromTop (15);
        r.removeFromBottom (25);
    }
    meterArea = r.removeFromRight (14).withTrimmedBottom (22);
    fader.setBounds (r);
}

void Mixer::rebuild()
{
    strips.clear();
    for (int i = 0; i < view.st.numTracks(); ++i)
        addAndMakeVisible (strips.add (new MixerStrip (view, i)));
    addAndMakeVisible (strips.add (new MixerStrip (view, -1)));
    resized();
}

void Mixer::update() { for (auto* s : strips) s->update(); }

void Mixer::meters()
{
    for (auto* s : strips)
        s->setLevel (s->track < 0 ? view.st.masterLevel() : view.st.trackLevel (s->track));
}

void Mixer::resized()
{
    int x = 6;
    for (auto* s : strips)
    {
        if (s->track < 0) { s->setBounds (getWidth() - 106, 0, 100, getHeight()); continue; }
        s->setBounds (x, 0, 96, getHeight());
        x += 98;
    }
}

// ============================================================================ TopBar

TopBar::TopBar (View& v) : view (v)
{
    for (auto* b : { &menu, &undo, &redo, &toStart, &play, &rec, &loop, &click, &snap, &add, &mixerButton, &keysButton, &loopsButton, &samplerButton, &communityButton })
        addAndMakeVisible (*b);
    communityButton.onClick = [this] { if (onOpenCommunity) onOpenCommunity(); };
    addChildComponent (liveButton);
    liveButton.setColour (juce::TextButton::buttonColourId, col::record.darker (0.15f));
    liveButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    liveButton.setTooltip ("You're in a live session: others see your changes as you make them. Click for who's here, or to leave.");
    liveButton.onClick = [this] { if (onLive) onLive(); };
    addAndMakeVisible (support);
    support.setTooltip (juce::String::fromUTF8 ("Roomtune is free. If it helps you make music, a coffee keeps it going \xe2\x98\x95 (opens buymeacoffee.com)"));
    support.onClick = [] { juce::URL (kSupportUrl).launchInDefaultBrowser(); };
    communityButton.setTooltip ("Community: publish songs, the feed, comments, follows, remixes, and making songs together");
    samplerButton.onClick = [this] { if (onOpenSampler) onOpenSampler(); };
    samplerButton.setTooltip ("Sampler: sample, chop and play on 64 pads (opens your Pads track, or makes one)");
    for (auto* b : { &loop, &click, &mixerButton, &keysButton, &loopsButton })
        b->setClickingTogglesState (true);
    rec.setColour (juce::TextButton::buttonOnColourId, col::record);
    play.setColour (juce::TextButton::buttonOnColourId, col::play.darker (0.2f));
    menu.onClick = [this] { if (onMenu) onMenu(); };
    undo.onClick = [this] { view.st.undo(); if (view.changed) view.changed(); };
    redo.onClick = [this] { view.st.redo(); if (view.changed) view.changed(); };
    toStart.onClick = [this] { view.st.setPosition (0); view.viewStart = 0; if (view.viewMoved) view.viewMoved(); };
    play.onClick = [this] { view.st.isPlaying() ? view.st.stop() : view.st.play(); };
    rec.onClick = [this] { if (onRecord) onRecord(); };
    loop.onClick = [this] {
        double a = view.st.loopStart(), b = view.st.loopEnd();
        if (b <= a + 0.01)   // no loop set yet: loop the first 4 bars
            a = 0, b = view.st.beatsToSeconds (4.0 * view.st.timeSigNumerator() * 4.0 / view.st.timeSigDenominator());
        view.st.setLoop (loop.getToggleState(), a, b);
        if (view.changed) view.changed();
    };
    click.onClick = [this] { view.st.setMetronome (click.getToggleState()); };
    addAndMakeVisible (recMode);
    recMode.setColour (juce::TextButton::buttonColourId, col::line);
    recMode.setTooltip ("Recording options: overdub or replace, punch in/out with pre-roll and post-roll, auto crossfades, "
                        "low-latency monitoring");
    recMode.onClick = [this] {
        auto& st = view.st;
        juce::PopupMenu m;
        m.addSectionHeader ("Recording");
        m.addItem (1, "Overdub  (record on top: both play)", true, st.overdub());
        m.addItem (2, "Replace  (record over what's there)", true, ! st.overdub());
        m.addSeparator();
        juce::PopupMenu count, vol;
        const int counts[] { 0, 1, 2, 4, 8 };
        for (int i = 0; i < 5; ++i)
            count.addItem (40 + i, counts[i] == 0 ? juce::String ("Off") : juce::String (counts[i]) + (counts[i] == 1 ? " bar" : " bars"), true, Studio::countInBars() == counts[i]);
        const float vols[] { 0.25f, 0.5f, 0.75f, 1.0f };
        for (int i = 0; i < 4; ++i)
            vol.addItem (50 + i, juce::String (juce::roundToInt (vols[i] * 100)) + "%", true, std::abs (st.metronomeVolume() - vols[i]) < 0.06f);
        m.addSubMenu ("Count-in before recording  (clicks first, then records)", count);
        m.addItem (8, "Metronome  (click while playing and recording)", true, st.metronome());
        m.addItem (9, "Metronome only while recording", st.metronome(), st.metronomeRecordingOnly());
        m.addSubMenu ("Metronome volume", vol);
        m.addSeparator();
        m.addItem (3, "Punch in / out  (record only inside the range on the ruler)", true, st.punch());
        juce::PopupMenu pre, post;
        const std::pair<double, const char*> rolls[] { { 0.0, "Off" }, { 0.25, "1 beat" }, { 0.5, "2 beats" }, { 1.0, "1 bar" }, { 2.0, "2 bars" }, { 4.0, "4 bars" } };
        for (int i = 0; i < 6; ++i)
        {
            pre.addItem (10 + i, rolls[i].second, true, std::abs (st.preRoll() - rolls[i].first) < 1e-6);
            post.addItem (20 + i, rolls[i].second, true, std::abs (st.postRoll() - rolls[i].first) < 1e-6);
        }
        m.addSubMenu ("Pre-roll  (play before the punch)", pre);
        m.addSubMenu ("Post-roll  (keep playing after it)", post);
        m.addSeparator();
        m.addItem (4, "Auto crossfades  (no clicks where takes meet)", true, st.autoCrossfade());
        m.addItem (5, "Low-latency monitoring  (bypass delaying plug-ins while recording)", true, st.lowLatencyMonitoring());
        m.addSeparator();
        m.addItem (6, "Write automation  (moving faders and knobs while playing records them)", true, st.automationWrite());
        m.addSeparator();
        m.addItem (7, "Monitoring on for tracks  (hear what you play or sing through armed tracks)", true, Studio::defaultMonitoring());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&recMode), [this, rolls] (int r) {
            auto& st = view.st;
            if (r == 1) st.setOverdub (true);
            if (r == 2) st.setOverdub (false);
            if (r == 3) st.setPunch (! st.punch());
            if (r >= 40 && r < 45)
            {
                const int counts[] { 0, 1, 2, 4, 8 };
                Studio::setCountInBars (counts[r - 40]);
                appSettings().setValue ("countInBars", counts[r - 40]);
                appSettings().saveIfNeeded();
            }
            if (r == 8) { st.setMetronome (! st.metronome()); click.setToggleState (st.metronome(), juce::dontSendNotification); }
            if (r == 9) st.setMetronomeRecordingOnly (! st.metronomeRecordingOnly());
            if (r >= 50 && r < 54) { const float vols[] { 0.25f, 0.5f, 0.75f, 1.0f }; st.setMetronomeVolume (vols[r - 50]); }
            if (r >= 10 && r < 16) st.setPreRoll (rolls[r - 10].first);
            if (r >= 20 && r < 26) st.setPostRoll (rolls[r - 20].first);
            if (r == 4) st.setAutoCrossfade (! st.autoCrossfade());
            if (r == 5) st.setLowLatencyMonitoring (! st.lowLatencyMonitoring());
            if (r == 6) st.setAutomationWrite (! st.automationWrite());
            if (r == 7)
            {
                const bool on = ! Studio::defaultMonitoring();
                Studio::setDefaultMonitoring (on);
                appSettings().setValue ("monitorDefault", on);
                appSettings().saveIfNeeded();
                for (int t = 0; t < st.numTracks(); ++t) st.setTrackMonitoring (t, on);   // every track follows the setting
            }
            update();
            if (view.changed) view.changed();
        });
    };
    // Snap: a small menu with snap on/off and the global grid; the button shows the grid ("1/16")
    snap.onClick = [this] {
        juce::PopupMenu m;
        m.addItem (1000, "Snap to the grid", true, view.snap);
        m.addSeparator();
        m.addSectionHeader ("Grid for the whole song");
        for (int i = 0; i < gridBox.getNumItems(); ++i)
            m.addItem (gridBox.getItemId (i), gridBox.getItemText (i).fromFirstOccurrenceOf ("Grid: ", false, false), true, gridBox.getSelectedId() == gridBox.getItemId (i));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&snap), [this] (int r) {
            if (r == 1000) view.snap = ! view.snap;
            else if (r > 0) { gridBox.setSelectedId (r); view.snap = true; }
            snap.setToggleState (view.snap, juce::dontSendNotification);
            if (view.viewMoved) view.viewMoved();
        });
    };
    // the global grid: what clips snap to, and what the piano roll, step grid and Quantize start with
    gridBox.addItem ("Grid: auto", 1);
    gridBox.addItem ("Grid: 1 bar", 2);
    for (size_t i = 0; i < divisions().size(); ++i) gridBox.addItem ("Grid: " + juce::String (divisions()[i].name), 3 + (int) i);
    gridBox.setTooltip ("The grid for the whole song: clips snap to it, and the piano roll, step grid and Quantize use it");
    gridBox.onChange = [this] {
        const int id = gridBox.getSelectedId();
        view.gridBeats = id == 2 ? -1.0 : id >= 3 ? divisions()[(size_t) (id - 3)].beats : 0.0;
        appSettings().setValue ("globalGrid", id);
        snap.setButtonText (id == 1 ? juce::String ("Snap") : gridBox.getText().fromFirstOccurrenceOf ("Grid: ", false, false).replace (" triplet", "T").replace (" dotted", "."));
        appSettings().saveIfNeeded();
        if (view.gridChanged) view.gridChanged();
        if (view.viewMoved) view.viewMoved();
    };
    gridBox.setSelectedId (juce::jlimit (1, 2 + (int) divisions().size(), appSettings().getIntValue ("globalGrid", 1)));
    snap.setButtonText (gridBox.getSelectedId() == 1 ? juce::String ("Snap") : gridBox.getText().fromFirstOccurrenceOf ("Grid: ", false, false).replace (" triplet", "T").replace (" dotted", "."));
    add.onClick = [this] { if (onAddTrack) onAddTrack(); };
    mixerButton.onClick = [this] { if (onToggleMixer) onToggleMixer(); };
    keysButton.onClick = [this] { if (onToggleKeys) onToggleKeys(); };
    loopsButton.onClick = [this] { if (onToggleLoops) onToggleLoops(); };
    loopsButton.setTooltip ("Loops: drum grooves, bass lines, chords and arps that follow your song's tempo and key");
    keysButton.setTooltip ("Play the selected instrument from the computer keyboard or the on-screen keys");
    undo.setTooltip ("Undo (Ctrl+Z)");
    redo.setTooltip ("Redo (Ctrl+Y)");
    play.setTooltip ("Play / stop (Space)");
    rec.setTooltip ("Record on armed tracks (R)");
    loop.setTooltip ("Loop (L). Drag in the top of the ruler to set the loop");
    click.setTooltip ("Metronome");
    snap.setTooltip ("Snap and the grid (1 bar .. 1/64, dotted, triplet): clips snap to it, and the piano roll, step grid and Quantize start with it");

    addAndMakeVisible (time);
    rec.iconColour = col::record;
    menu.setTooltip ("Menu: songs, export, sharing, mixing tools, audio settings");
    toStart.setTooltip ("Back to the start");
    add.setTooltip ("Add a track: voice/audio, instrument, drums, pads, sampler");
    mixerButton.setTooltip ("Mixer: levels, pan and effects for every track");
    tempo.setEditable (false, true);
    tempo.setFont (font (15, true));
    tempo.setJustificationType (juce::Justification::centred);
    tempo.setColour (juce::Label::backgroundColourId, col::panel2);
    tempo.setTooltip ("Tempo: double-click to type");
    addAndMakeVisible (tap);
    tap.setColour (juce::TextButton::buttonColourId, col::line);
    tap.setTooltip ("Tap tempo: tap in time (4 or more taps) and the song's tempo follows. Or press T.");
    tap.onClick = [this] { tapTempo(); };
    tempo.onTextChange = [this] {
        auto v = tempo.getText().retainCharacters ("0123456789.").getDoubleValue();
        if (v >= 20 && v <= 400) view.st.setTempo (v);
        if (view.changed) view.changed();
    };
    addAndMakeVisible (tempo);
    for (int r = 0; r < 12; ++r)
    {
        key.addItem (juce::String (kNoteNames[r]) + " major", 1 + r * 2);
        key.addItem (juce::String (kNoteNames[r]) + " minor", 2 + r * 2);
    }
    key.addSeparator();
    key.addItem ("Detect from the song", 100);
    key.onChange = [this] {
        if (key.getSelectedId() == 100)   // the key from what's in the song; then it keeps following by itself
        {
            view.st.setSongTag ("keySet", "");
            int r = 0; bool m = false;
            if (view.st.detectKey (r, m)) view.st.setKey (r, m);
            else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Not enough to tell",
                "Roomtune works out the key from the notes of your instrument parts and the keys in your samples and pads. "
                "Add some, and it sets the key by itself (until you choose one here).");
            update();
            if (view.changed) view.changed();
            return;
        }
        const int id = key.getSelectedId() - 1;
        if (id >= 0) { view.st.setKey (id / 2, id % 2 == 1); view.st.setSongTag ("keySet", "user"); }   // your choice: no more detecting
    };
    addAndMakeVisible (key);
    const char* sigs[] = { "2/4", "3/4", "4/4", "5/4", "6/8", "7/8", "12/8" };
    for (int i = 0; i < 7; ++i) sig.addItem (sigs[i], i + 1);
    sig.onChange = [this] {
        auto t = sig.getText();
        view.st.setTimeSignature (t.upToFirstOccurrenceOf ("/", false, false).getIntValue(),
                                  t.fromFirstOccurrenceOf ("/", false, false).getIntValue());
        if (view.changed) view.changed();
    };
    addAndMakeVisible (sig);
    snap.setToggleState (true, juce::dontSendNotification);
    update();
}

void TopBar::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! taps.empty() && now - taps.back() > 2000) taps.clear();   // a pause: start again
    taps.push_back (now);
    if (taps.size() > 8) taps.erase (taps.begin());
    if (taps.size() >= 3)
    {
        // the median gap between taps (one late or early tap doesn't throw it)
        std::vector<double> gaps;
        for (size_t i = 1; i < taps.size(); ++i) gaps.push_back (taps[i] - taps[i - 1]);
        std::sort (gaps.begin(), gaps.end());
        const double gap = gaps[gaps.size() / 2];
        const double bpm = juce::jlimit (30.0, 300.0, std::round (60000.0 / gap * 10) / 10);
        view.st.setTempo (bpm);
        update();
        if (view.changed) view.changed();
    }
    tap.setButtonText (juce::String ((int) taps.size()));
    juce::Timer::callAfterDelay (2100, [sp = juce::Component::SafePointer<TopBar> (this)] {
        if (sp && (sp->taps.empty() || juce::Time::getMillisecondCounterHiRes() - sp->taps.back() > 2000)) sp->tap.setButtonText ("Tap"); });
}

void TopBar::update()
{
    if (! tempo.isBeingEdited())
        tempo.setText (juce::String (view.st.tempo(), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM",
                       juce::dontSendNotification);
    key.setSelectedId (1 + view.st.keyRoot() * 2 + (view.st.keyMinor() ? 1 : 0), juce::dontSendNotification);
    sig.setText (juce::String (view.st.timeSigNumerator()) + "/" + juce::String (view.st.timeSigDenominator()),
                 juce::dontSendNotification);
    loop.setToggleState (view.st.looping(), juce::dontSendNotification);
    click.setToggleState (view.st.metronome(), juce::dontSendNotification);
    {
        const bool od = view.st.overdub(), pu = view.st.punch();
        const bool small = recMode.getWidth() < 60;
        recMode.setButtonText (pu ? (small ? "PUN" : "Punch") : od ? (small ? "OVR" : "Overdub") : (small ? "REPL" : "Replace"));
        recMode.setColour (juce::TextButton::buttonColourId, pu || ! od ? col::record.darker (0.4f) : col::line);
    }
    undo.setEnabled (view.st.canUndo());
    redo.setEnabled (view.st.canRedo());
}

void TopBar::tick()
{
    const double t = view.st.position();
    const double beats = view.st.secondsToBeats (t);
    const int per = juce::jmax (1, view.st.timeSigNumerator());
    const double beatUnit = 4.0 / view.st.timeSigDenominator();
    const int bar = (int) std::floor (beats / (per * beatUnit)) + 1;
    const int beat = (int) std::floor (std::fmod (beats / beatUnit, per)) + 1;
    const int mins = (int) (t / 60), secs = (int) std::fmod (t, 60.0), tenths = (int) (std::fmod (t, 1.0) * 10);
    time.bars = juce::String (bar) + "." + juce::String (beat);
    time.clock = juce::String (mins) + ":" + juce::String (secs).paddedLeft ('0', 2) + "." + juce::String (tenths);
    time.playing = view.st.isPlaying();
    time.recording = view.st.isRecording();
    time.repaint();
    play.icon = view.st.isPlaying() ? Icon::stop : Icon::play;
    play.setToggleState (view.st.isPlaying(), juce::dontSendNotification);
    rec.setToggleState (view.st.isRecording(), juce::dontSendNotification);
}

void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto& laf = getLookAndFeel();
    laf.drawButtonBackground (g, *this, findColour (getToggleState() ? buttonOnColourId : buttonColourId), over, down);
    auto r = getLocalBounds().toFloat().reduced (6, 5);
    const auto c = (getToggleState() && icon != Icon::record ? juce::Colours::white : iconColour).withMultipliedAlpha (isEnabled() ? 1.0f : 0.35f);
    if (getButtonText().isEmpty())
    {
        drawIcon (g, icon, r.withSizeKeepingCentre (juce::jmin (r.getWidth(), 18.0f), juce::jmin (r.getHeight(), 18.0f)), c);
        return;
    }
    auto f = font (13.5f, true);
    const float tw = juce::GlyphArrangement::getStringWidth (f, getButtonText());
    if (16 + 6 + tw > r.getWidth())   // narrow (an iPad): the icon over a small name
    {
        auto sf = font (10.5f, true);
        drawIcon (g, icon, { r.getCentreX() - 7, r.getY() + 1, 14, 14 }, c);
        g.setFont (sf);
        g.setColour ((getToggleState() ? juce::Colours::white : col::text).withMultipliedAlpha (isEnabled() ? 1.0f : 0.45f));
        g.drawFittedText (getButtonText(), getLocalBounds().withTrimmedTop (getHeight() / 2 + 2).reduced (1, 0), juce::Justification::centredTop, 1, 0.8f);
        return;
    }
    const float total = 16 + 6 + tw, x0 = r.getCentreX() - total / 2;
    drawIcon (g, icon, { x0, r.getCentreY() - 8, 16, 16 }, c);
    g.setFont (f);
    g.setColour ((getToggleState() ? juce::Colours::white : col::text).withMultipliedAlpha (isEnabled() ? 1.0f : 0.45f));
    g.drawText (getButtonText(), juce::Rectangle<float> (x0 + 22, r.getY(), tw + 4, r.getHeight()), juce::Justification::centredLeft);
}

void SupportButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    const juce::Colour yellow (0xffffdd00);   // Buy Me a Coffee's yellow
    g.setColour (yellow.withMultipliedBrightness (down ? 0.85f : over ? 1.06f : 1.0f));
    g.fillRoundedRectangle (r, r.getHeight() / 2);
    if (over)
    {
        g.setColour (yellow.withAlpha (0.35f));
        g.drawRoundedRectangle (r.expanded (1.0f), r.getHeight() / 2 + 1, 2.0f);
    }
    // a cup with steam
    const auto ink = juce::Colour (0xff1a1a1a);
    const float h = r.getHeight(), cx = compact ? r.getCentreX() - 2 : r.getX() + 16, cy = r.getCentreY() + 2;
    juce::Path cup;
    cup.addRoundedRectangle (cx - 6, cy - 4, 12, 9, 2.5f);
    g.setColour (ink);
    g.fillPath (cup);
    g.drawEllipse (cx + 4.5f, cy - 2.5f, 5, 5, 1.6f);
    juce::Path steam;
    for (float sx : { -2.5f, 1.5f })
    {
        steam.startNewSubPath (cx + sx, cy - 6);
        steam.cubicTo (cx + sx - 2, cy - 8, cx + sx + 2, cy - 10, cx + sx, cy - 12);
    }
    g.strokePath (steam, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (! compact)
    {
        g.setFont (font (13.5f, true));
        g.drawText ("Support", r.withTrimmedLeft (30).withTrimmedRight (8), juce::Justification::centredLeft);
    }
    juce::ignoreUnused (h);
}

void TimeDisplay::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::bg);
    g.fillRoundedRectangle (r, 8);
    g.setColour (recording ? col::record.withAlpha (0.7f) : playing ? col::play.withAlpha (0.55f) : juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r.reduced (0.5f), 8, 1.2f);
    auto t = r.reduced (12, 4);
    g.setColour (col::text);
    g.setFont (font (21, true));
    g.drawText (bars, t.removeFromLeft (t.getWidth() * 0.46f), juce::Justification::centredLeft);
    g.setColour (col::dim);
    g.setFont (font (15));
    g.drawText (clock, t, juce::Justification::centredRight);
}

void TopBar::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (col::panel.brighter (0.04f), 0, 0, col::panel.darker (0.1f), 0, (float) getHeight(), false));
    g.fillAll();
    // the logo, then the name
    static const auto logo = juce::ImageCache::getFromMemory (RoomtoneFonts::RoomtoneIcon256_png, RoomtoneFonts::RoomtoneIcon256_pngSize);
    g.drawImage (logo, juce::Rectangle<float> (50, (float) getHeight() / 2 - 14, 28, 28), juce::RectanglePlacement::centred);
    if (getWidth() >= 1860)
    {
        g.setColour (col::text);
        g.setFont (font (17, true));
        g.drawText ("Roomtune", 84, 0, 100, getHeight(), juce::Justification::centredLeft);
    }
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawLine (0, (float) getHeight() - 0.5f, (float) getWidth(), (float) getHeight() - 0.5f);
}

void TopBar::resized()
{
    // narrow screens (an iPad, a small window): the tool buttons show just their icons
    const bool compact = getWidth() < 1860;
    // every tool button keeps its name: beside the icon, or under it when space is short
    auto r = getLocalBounds().reduced (8, 9);
    menu.setBounds (r.removeFromLeft (36));
    r.removeFromLeft (compact ? 40 : 144);   // the mark (and name)
    support.compact = compact;
    support.setBounds (r.removeFromLeft (compact ? 40 : 104).withSizeKeepingCentre (compact ? 40 : 104, 32));
    r.removeFromLeft (compact ? 8 : 16);
    undo.setBounds (r.removeFromLeft (36)); r.removeFromLeft (4);
    redo.setBounds (r.removeFromLeft (36)); r.removeFromLeft (compact ? 10 : 16);
    toStart.setBounds (r.removeFromLeft (38)); r.removeFromLeft (4);
    play.setBounds (r.removeFromLeft (46)); r.removeFromLeft (4);
    rec.setBounds (r.removeFromLeft (46)); r.removeFromLeft (4);
    loop.setBounds (r.removeFromLeft (38)); r.removeFromLeft (4);
    click.setBounds (r.removeFromLeft (38)); r.removeFromLeft (4);
    recMode.setBounds (r.removeFromLeft (compact ? 40 : 70).withSizeKeepingCentre (compact ? 40 : 70, 30)); r.removeFromLeft (compact ? 8 : 12);
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<TopBar> (this)] { if (sp) sp->update(); });   // its label fits its width
    time.setBounds (r.removeFromLeft (compact ? 136 : 176)); r.removeFromLeft (compact ? 6 : 12);
    tempo.setBounds (r.removeFromLeft (compact ? 80 : 86)); r.removeFromLeft (2);
    tap.setBounds (r.removeFromLeft (compact ? 34 : 40).withSizeKeepingCentre (compact ? 34 : 40, 30)); r.removeFromLeft (6);
    key.setBounds (r.removeFromLeft (compact ? 98 : 104)); r.removeFromLeft (6);
    sig.setBounds (r.removeFromLeft (compact ? 62 : 68));
    const int gap = compact ? 4 : 6;
    const int tw = compact ? juce::jlimit (40, 66, (r.getWidth() - 12 - 6 * gap) / 7) : 0;
    {
        auto cb = r.removeFromRight (compact ? tw + 4 : 124);
        communityButton.setBounds (cb);
        r.removeFromRight (compact ? gap + 4 : 14);
        if (liveButton.isVisible())
        {
            liveButton.setBounds (r.removeFromRight (compact ? 52 : 74).withSizeKeepingCentre (compact ? 52 : 74, 30));
            r.removeFromRight (gap);
        }
    }
    mixerButton.setBounds (r.removeFromRight (compact ? tw : 84)); r.removeFromRight (gap);
    samplerButton.setBounds (r.removeFromRight (compact ? tw : 98)); r.removeFromRight (gap);
    keysButton.setBounds (r.removeFromRight (compact ? tw : 72)); r.removeFromRight (gap);
    loopsButton.setBounds (r.removeFromRight (compact ? tw : 88)); r.removeFromRight (gap);
    add.setBounds (r.removeFromRight (compact ? tw : 112)); r.removeFromRight (gap);
    snap.setBounds (r.removeFromRight (compact ? tw : 72));
}

// ============================================================================ StudioView

StudioView::StudioView (Studio& s) : st (s)
{
    Studio::setDefaultMonitoring (appSettings().getBoolValue ("monitorDefault", true));   // Recording menu setting
    Studio::setCountInBars (appSettings().getIntValue ("countInBars", 0));
    if (appSettings().getBoolValue ("followMidiClock", false)) st.setFollowMidiClock (true);
    if (appSettings().getBoolValue ("autoMpcChannels", false)) st.setAutoMpcChannels (true);
    st.onAutoTrack = [this] (int t, int) { view.selectedTrack = t; refresh(); };   // a new MPC channel's track
    setLookAndFeel (nullptr);
    // the first time: offer the tour (once; it's in the menu after that)
    juce::Timer::callAfterDelay (1500, [sp = juce::Component::SafePointer<StudioView> (this)] {
        if (! sp || appSettings().getBoolValue ("tourSeen", false) || std::getenv ("ROOMTONE_NO_TOUR")) return;
        appSettings().setValue ("tourSeen", true);
        appSettings().saveIfNeeded();
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::NoIcon, "Welcome to Roomtune Studio Suite",
            "Want a quick tour of the studio? It takes about a minute, and it's always in Menu > Tutorial.",
            "Show me around", "Not now", sp.getComponent(),
            juce::ModalCallbackFunction::create ([sp] (int yes) { if (yes && sp) sp->startTour(); }));
    });
    addAndMakeVisible (top);
    addAndMakeVisible (ruler);
    scroller.setViewedComponent (&tracks, false);
    scroller.setScrollBarsShown (true, false);
    addAndMakeVisible (scroller);
    addAndMakeVisible (playhead);
    addAndMakeVisible (hbar);
    addChildComponent (mixer);
    status.setFont (font (12));
    status.setColour (juce::Label::textColourId, col::dim);
    addAndMakeVisible (status);
    hbar.setAutoHide (false);
    struct HListener : juce::ScrollBar::Listener
    {
        explicit HListener (StudioView& o) : owner (o) {}
        void scrollBarMoved (juce::ScrollBar*, double start) override
        {
            owner.view.viewStart = start;
            if (owner.view.viewMoved) owner.view.viewMoved();
        }
        StudioView& owner;
    };
    static std::unique_ptr<HListener> hl;   // one studio window per app
    hl = std::make_unique<HListener> (*this);
    hbar.addListener (hl.get());

    view.changed = [this] { refresh(); };
    view.viewMoved = [this] { updateScroll(); ruler.repaint(); tracks.update(); playhead.repaint(); };
    st.onChange = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
        if (sp) sp->refresh(); }); };
    st.onPluginClosing = [this] (juce::AudioProcessor* p) {
        if (p == nullptr) closePanels();   // the song is closing: nothing may keep showing it
        closeEditions (p);
    };
    top.onMenu = [this] { showMenu(); };
    top.onAddTrack = [this] { showAddTrack(); };
    tracks.addTrackMenu = [this] { showAddTrack(); };
    view.openEq = [this] (int t) { showEq (t); };
    view.openMastering = [this] { openMastering(); };
    view.dropEffect = [this] (int t, const std::string& kind) {
        const int i = st.addTrackEffect (t, kind);
        if (i < 0) return;
        view.selectedTrack = t;
        if (! (eqPanel && eqPanel->track == t)) showEq (t);
        if (eqPanel) eqPanel->select (i + 1);
        refresh();
    };
    view.openPianoRoll = [this] (uint64_t id) {
        for (int t = 0; t < st.numTracks(); ++t)
            for (auto& r : st.regions (t))
                if (r.id == id && ((view.isDrums && view.isDrums (t)) || st.isPadTrack (t))) { showDrums (id); return; }
        showRoll (id);
    };
    view.isDrums = [this] (int t) {
        if (st.trackIsDrums (t)) return true;
        static std::set<std::string> kits;   // songs made with Blenda's old drum kits
        if (kits.empty()) for (auto& s : Studio::sounds()) if (s.category == "Percussion" || s.category == "Drums") kits.insert (s.name);
        return kits.count (st.trackSound (t)) > 0;
    };
    view.chooseSound = [this] (std::function<void (std::string)> f) { showSounds (std::move (f)); };
    top.onToggleKeys = [this] { toggleKeys (top.keysButton.getToggleState()); };
    top.onOpenCommunity = [this] { showCommunity(); };
    top.onLive = [this] { showLiveMenu(); };
    top.onOpenSampler = [this] {   // the selected Pads track, else the first one, else a new one
        int t = st.isPadTrack (view.selectedTrack) ? view.selectedTrack : -1;
        for (int i = 0; i < st.numTracks() && t < 0; ++i)
            if (st.isPadTrack (i)) t = i;
        if (t < 0)
        {
            t = st.addPadTrack ("Pads " + std::to_string (st.numTracks() + 1));
            if (t < 0) return;
            st.setTrackColour (t, 0xfff2a65a);
            const int per = st.timeSigNumerator();
            st.addMidiRegion (t, std::floor (st.secondsToBeats (st.position()) / per) * per, per * 4.0, {});
            refresh();
        }
        view.selectedTrack = t;
        showPads (t);
    };
    top.onToggleLoops = [this] {
        if (loopBrowser) { removeChildComponent (loopBrowser.get()); loopBrowser.reset(); }
        if (top.loopsButton.getToggleState())
        {
            loopBrowser = std::make_unique<LoopBrowser> (view);
            loopBrowser->addSound = [this] (const std::string& what) { dropSoundOn (what, -1); };   // always its own new track
            loopBrowser->addAtPlayhead = [this] (const LoopEntry& l) {
                double at = st.position();
                if (l.endsOnDrop)   // a riser / build: ends on the next bar line (the drop), so it starts that much earlier
                {
                    const double barBeats = st.timeSigNumerator() * 4.0 / st.timeSigDenominator();
                    const double nowBeats = st.secondsToBeats (at);
                    const double drop = std::ceil (nowBeats / barBeats - 1e-6) * barBeats;
                    at = juce::jmax (0.0, st.beatsToSeconds (drop - l.beats));
                }
                addLoopAt (l, -1, at);
            };
            loopBrowser->openLooper = [this] { showLooper(); };
            loopBrowser->addEffect = [this] (const std::string& kind) {
                if (view.selectedTrack >= 0 && view.selectedTrack < st.numTracks()) view.dropEffect (view.selectedTrack, kind);
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Effects", "Select a track first (click its name), or drag the effect onto a track.");
            };
            addAndMakeVisible (*loopBrowser);
        }
        resized();
    };
    view.dropLoop = [this] (const LoopEntry& l, int t, double at) { addLoopAt (l, t, at); };
    view.dropSound = [this] (const std::string& what, int t) { dropSoundOn (what, t); };
    view.openSampler = [this] (int t) { showSampler (t); };
    view.openSound = [this] (int t) { showSound (t); };
    view.openPads = [this] (int t) { showPads (t); };
    view.openEdition = [this] (int t, int fx) {
        const auto fxs = st.trackEffects (t);
        const juce::String what = fx < 0 ? juce::String (st.isPluginInstrumentTrack (t) ? st.trackSound (t) : std::string ("Blenda")) : juce::isPositiveAndBelow (fx, (int) fxs.size()) && fxs[(size_t) fx].kind == "plugin"
                                                                       ? juce::String (fxs[(size_t) fx].name)
                             : juce::isPositiveAndBelow (fx, (int) fxs.size()) && fxs[(size_t) fx].kind == "masterSession" ? juce::String ("Master Session") : juce::String ("Lyricore");
        if (fx >= 0 && ! st.hostedEdition (t, fx))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, what,
                what.contains ("not installed") ? "This plug-in isn't installed on this computer or iPad, so the track plays without it. "
                                                  "Its settings are kept: install it, scan again and reopen the song."
                                                : "It's still opening. Try again in a moment.");
            return;
        }
        showEdition (t, fx, what + " - " + (t == Studio::masterTrack ? juce::String ("Master") : juce::String (st.trackInfo (t).name)));
    };
    view.makeInstrument = [this] (const std::string& file, const std::string& name, int mode) {
        std::string src = file;
        if (mode == 0)
        {
            src = st.oneShotFrom (file, 0);
            if (src.empty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No hit found", "Couldn't find a clear hit or note in " + juce::String (name) + "."); return; }
        }
        const int t = st.addSamplerTrack ((mode == 0 ? "One-shot: " : "Slices: ") + name, src, mode);
        if (t < 0) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't load", juce::String (src)); return; }
        const int per = st.timeSigNumerator();
        st.addMidiRegion (t, std::floor (st.secondsToBeats (st.position()) / per) * per, per * 4.0, {});
        view.selectedTrack = t;
        closePanels();
        refresh();
        showSampler (t);
    };
    view.chopToNewPads = [this] (const std::string& file, const std::string& name) {
        const int t = st.addPadTrack ("Pads: " + name);
        if (t < 0) return;
        const int made = st.chopToPads (t, file, 0, 0);
        if (made == 0) st.chopToPads (t, file, 0, 1);   // no clear hits: 8 equal parts
        view.selectedTrack = t;
        closePanels();
        refresh();
        showPads (t);
    };
    view.makeSampler = [this] (const std::string& file, const std::string& name) {
        // short sounds play across the keys; longer ones (a loop, a phrase) are sliced at their hits
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (file)));
        const double secs = r ? r->lengthInSamples / r->sampleRate : 0;
        const int t = st.addSamplerTrack ("Sampler: " + name, file, secs < 1.5 ? 0 : 1);
        if (t < 0) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't load", juce::String (file)); return; }
        const int per = st.timeSigNumerator();
        st.addMidiRegion (t, std::floor (st.secondsToBeats (st.position()) / per) * per, per * 4.0, {});
        view.selectedTrack = t;
        refresh();
        showSampler (t);
    };
    top.onToggleMixer = [this] {
        closePanels();
        showMixer = top.mixerButton.getToggleState();
        mixer.setVisible (showMixer);
        if (showMixer) mixer.rebuild();
        resized();
    };
    top.onRecord = [this] {
        if (st.isRecording()) { st.stop(); return; }
        bool anyArmed = false;
        for (int i = 0; i < st.numTracks(); ++i) anyArmed |= st.trackInfo (i).armed;
        if (! anyArmed)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Nothing to record on",
                "Press R on an audio track first (record-arm), then press Rec.");
            return;
        }
        st.record();
    };
    addKeyListener (this);
    setWantsKeyboardFocus (true);
    refresh();
    startTimerHz (30);
    setSize (1400, 860);
}

StudioView::~StudioView()
{
    st.onChange = nullptr;
    st.onPluginClosing = nullptr;
    removeKeyListener (this);
}

juce::File StudioView::songsFolder() const
{
    auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Roomtone");
    d.createDirectory();
    return d;
}

void StudioView::refresh()
{
    // the song's key follows what's in it (notes, samples, pads) until you choose one yourself
    if (st.songTag ("keySet") != "user")
    {
        int r = 0; bool m = false;
        if (st.detectKey (r, m) && (r != st.keyRoot() || m != st.keyMinor())) st.setKey (r, m);
    }
    if (st.numTracks() != lastTrackCount)
    {
        lastTrackCount = st.numTracks();
        if (eqPanel && eqPanel->track >= lastTrackCount) closePanels();
        if (view.selectedTrack >= lastTrackCount) view.selectedTrack = -1;
        tracks.rebuild();
        if (showMixer) mixer.rebuild();
        resized();
    }
    tracks.update();
    mixer.update();
    if (eqPanel) eqPanel->refresh();
    // the selected instrument track is the one you play live
    if (view.selectedTrack >= 0 && view.selectedTrack < st.numTracks() && st.trackInfo (view.selectedTrack).instrument
        && st.liveTrack() != view.selectedTrack)
        st.setLiveTrack (view.selectedTrack);
    if (st.liveTrack() >= st.numTracks()) st.setLiveTrack (-1);
    if (keysPanel) keysPanel->refresh();
    if (looperPanel) looperPanel->refresh();
    if (padsPanel)
    {
        if (padsPanel->track < st.numTracks() && st.isPadTrack (padsPanel->track)) padsPanel->refresh();
        else { closePanels(); resized(); }
    }
    if (soundPanel)
    {
        if (soundPanel->track < st.numTracks() && st.canEditSound (soundPanel->track)) soundPanel->refresh();
        else { closePanels(); resized(); }
    }
    if (samplerPanel)
    {
        if (samplerPanel->track < st.numTracks() && st.samplerInfo (samplerPanel->track).mode >= 0) samplerPanel->refresh();
        else { closePanels(); resized(); }
    }
    if (roll)
    {
        bool exists = false;
        for (int t = 0; t < st.numTracks() && ! exists; ++t)
            for (auto& r : st.regions (t)) exists |= r.id == roll->region;
        if (exists) roll->refresh(); else { closePanels(); resized(); }
    }
    if (drumPanel)
    {
        bool exists = false;
        for (int t = 0; t < st.numTracks() && ! exists; ++t)
            for (auto& r : st.regions (t)) exists |= r.id == drumPanel->region;
        if (exists) drumPanel->refresh(); else { closePanels(); resized(); }
    }
    top.update();
    ruler.repaint();
    updateScroll();
    auto name = juce::File (st.projectPath()).getFileNameWithoutExtension();
    status.setText (name + (st.hasChanges() ? "  (not saved)" : "") + "     " + juce::String (st.numTracks()) + " tracks"
                    + "     Space play/stop  ·  Ctrl+wheel zoom  ·  Shift+wheel scroll  ·  S split  ·  Del delete  ·  Ctrl+D duplicate  ·  Alt+drag copy  ·  T tap tempo",
                    juce::dontSendNotification);
    if (auto* w = findParentComponentOfClass<juce::DocumentWindow>())
        w->setName (name + (st.hasChanges() ? " *" : "") + " - Roomtune Studio Suite");
}

void StudioView::toggleKeys (bool on)
{
    if (keysPanel) { removeChildComponent (keysPanel.get()); keysPanel.reset(); }
    if (on)
    {
        if (st.liveTrack() < 0)   // nothing chosen yet: the selected instrument, or the first one
            for (int t : { view.selectedTrack, 0, 1, 2, 3, 4, 5, 6, 7 })
                if (t >= 0 && t < st.numTracks() && st.trackInfo (t).instrument) { st.setLiveTrack (t); view.selectedTrack = t; break; }
        keysPanel = std::make_unique<KeysPanel> (view);
        keysPanel->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
            if (sp) { sp->top.keysButton.setToggleState (false, juce::dontSendNotification); sp->toggleKeys (false); } }); };
        addAndMakeVisible (*keysPanel);
    }
    top.keysButton.setToggleState (on, juce::dontSendNotification);
    resized();
    grabKeyboardFocus();
}

// a sound (a Roomtone instrument preset) or "vsti:<id>" (one of your plug-in instruments): onto an instrument track,
// replacing its instrument; anywhere else, on a new track
void StudioView::dropSoundOn (const std::string& what, int t)
{
    const bool vst = what.rfind ("vsti:", 0) == 0;
    std::string name;
    if (vst) { for (auto& u : Studio::userPlugins()) if (u.id == what.substr (5)) name = u.name; }
    else name = juce::File (juce::String (what)).getFileNameWithoutExtension().toStdString();
    const bool drums = ! vst && juce::File (juce::String (what)).getParentDirectory().getFileName() == "Drums";
    const bool replace = t >= 0 && t < st.numTracks() && st.trackInfo (t).instrument && ! st.isPadTrack (t) && st.samplerInfo (t).mode < 0;
    if (! replace)
    {
        t = vst ? st.addAudioTrack (name) : st.addInstrumentTrack (name, what);
        if (t < 0) return;
        if (drums) { st.setTrackIsDrums (t, true); st.setTrackColour (t, 0xffe8607a); }
        const int per = st.timeSigNumerator();
        const double at = std::floor (st.secondsToBeats (st.position()) / per) * per;
        if (vst) st.setTrackPluginInstrument (t, what.substr (5));
        st.addMidiRegion (t, at, per * 4.0, drums ? DrumPanel::starterBeat (4, per) : std::vector<Note> {});
    }
    else
    {
        const bool namedAfterIt = st.trackInfo (t).name == st.trackSound (t);   // not renamed by you: the name follows the instrument
        if (vst) st.setTrackPluginInstrument (t, what.substr (5));
        else st.setTrackSound (t, what);
        if (drums) st.setTrackIsDrums (t, true);
        if (namedAfterIt) st.setTrackName (t, name);
    }
    view.selectedTrack = t;
    st.setLiveTrack (t);
    refresh();
    if (vst && view.openEdition) view.openEdition (t, -1);   // its own window
}

void StudioView::addLoopAt (const LoopEntry& l, int t, double at)
{
    if (l.transition && (t < 0 || t >= st.numTracks()))   // transitions share one "Transitions" track while there's room
    {
        const double len = l.oneShot ? l.seconds : st.beatsToSeconds (st.secondsToBeats (at) + l.beats) - at;
        for (int i = 0; i < st.numTracks() && t < 0; ++i)
            if (st.trackInfo (i).name == "Transitions")
            {
                bool room = true;
                for (auto& r : st.regions (i)) if (r.start < at + len - 1e-6 && r.start + r.length > at + 1e-6) room = false;
                if (room) t = i;
            }
        if (t < 0) t = st.addAudioTrack ("Transitions");
        if (! st.addLoop (t, l, at))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't add it", juce::String (l.name));
        view.selectedTrack = t;
        refresh();
        return;
    }
    // audio tracks take loops; dropped on an instrument track (or nowhere), it gets its own new track
    if (t < 0 || t >= st.numTracks() || st.trackInfo (t).instrument || ! st.regions (t).empty())
    {
        bool reuse = false;
        if (t >= 0 && t < st.numTracks() && ! st.trackInfo (t).instrument)   // an audio track with room at that spot
        {
            reuse = true;
            const double len = st.beatsToSeconds (st.secondsToBeats (at) + l.beats) - at;
            for (auto& r : st.regions (t))
                if (r.start < at + len - 1e-6 && r.start + r.length > at + 1e-6) reuse = false;
        }
        if (! reuse) t = st.addAudioTrack (l.transition ? "Transitions" : l.category == "Drums" ? "Drum loop" : l.category == "Bass" ? "Bass loop" : "Loop");
    }
    if (! st.addLoop (t, l, at))
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't add the loop", juce::String (l.name));
    view.selectedTrack = t;
    refresh();
}

void StudioView::chooseSample (std::function<void (juce::File)> picked)
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a sample", songsFolder(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [picked] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) picked (fc.getResult()); });
}

void StudioView::showLooper()
{
    closePanels();
    looperPanel = std::make_unique<LooperPanel> (view);
    looperPanel->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
        if (sp) { sp->closePanels(); sp->resized(); } }); };
    showMixer = false;
    top.mixerButton.setToggleState (false, juce::dontSendNotification);
    mixer.setVisible (false);
    addAndMakeVisible (*looperPanel);
    refresh();
    resized();
}

// A plug-in's window (Blenda, Lyricore, your plug-ins): it stays in front of Roomtone while you play the keys or
// work in the song, until you close it; it only goes behind when you switch to another app.
struct StudioView::EditionWindow : juce::DocumentWindow, private juce::Timer
{
    EditionWindow (const juce::String& title, juce::AudioProcessor* p)
        : DocumentWindow (title, col::bg, DocumentWindow::closeButton | DocumentWindow::minimiseButton), proc (p)
    {
        startTimer (400);
        setUsingNativeTitleBar (true);
        if (auto* ed = p->createEditorIfNeeded())
        {
            setContentOwned (ed, true);
            setResizable (ed->isResizable(), false);
        }
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        toFront (true);
    }
    ~EditionWindow() override
    {
        if (auto* ed = dynamic_cast<juce::AudioProcessorEditor*> (getContentComponent()))
            proc->editorBeingDeleted (ed);
        clearContentComponent();
    }
    void closeButtonPressed() override { if (onClose) onClose (this); }
    void timerCallback() override
    {
        const bool front = juce::Process::isForegroundProcess();
        if (isAlwaysOnTop() != front) setAlwaysOnTop (front);
    }
    juce::AudioProcessor* proc;
    std::function<void (EditionWindow*)> onClose;
};

void StudioView::showEdition (int t, int fx, const juce::String& title)
{
    auto* p = st.hostedEdition (t, fx);
    if (! p) return;
    for (auto* w : editions) if (w->proc == p) { w->setVisible (true); w->toFront (true); return; }
    auto* w = editions.add (new EditionWindow (title, p));
    w->onClose = [this] (EditionWindow* win) {
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this), win] { if (sp) sp->editions.removeObject (win); });
    };
}

void StudioView::closeEditions (juce::AudioProcessor* p)
{
    for (int i = editions.size(); --i >= 0;)
        if (p == nullptr || editions[i]->proc == p) editions.remove (i);
}

void StudioView::checkEditions()
{
    // a window whose instrument or effect is gone (deleted, undone, another song) closes
    for (int i = editions.size(); --i >= 0;)
    {
        bool alive = false;
        for (int t = 0; t < st.numTracks() && ! alive; ++t)
        {
            if (st.hostedEdition (t, -1) == editions[i]->proc) alive = true;
            for (int f = 0; f < (int) st.trackEffects (t).size() && ! alive; ++f)
                if (st.hostedEdition (t, f) == editions[i]->proc) alive = true;
        }
        for (int f = 0; f < (int) st.trackEffects (Studio::masterTrack).size() && ! alive; ++f)   // the master's (Master Session)
            if (st.hostedEdition (Studio::masterTrack, f) == editions[i]->proc) alive = true;
        for (int t = 0; t < st.numTracks() && ! alive; ++t)   // one clip's own (your plug-in on a clip)
            for (auto& r : st.regions (t))
            {
                if (alive || st.numClipEffects (r.id) == 0) continue;
                const int key = st.clipEffectsKey (r.id);
                for (int f = 0; f < (int) st.trackEffects (key).size() && ! alive; ++f)
                    if (st.hostedEdition (key, f) == editions[i]->proc) alive = true;
            }
        if (! alive) editions.remove (i);
    }
}

void StudioView::showPads (int t)
{
    closePanels();
    view.selectedTrack = t;
    padsPanel = std::make_unique<PadsPanel> (view, t);
    padsPanel->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
        if (sp) { sp->closePanels(); sp->resized(); } }); };
    showMixer = false;
    top.mixerButton.setToggleState (false, juce::dontSendNotification);
    mixer.setVisible (false);
    addAndMakeVisible (*padsPanel);
    resized();
    padsPanel->grabKeyboardFocus();
}

void StudioView::showSampler (int t)
{
    closePanels();
    view.selectedTrack = t;
    samplerPanel = std::make_unique<SamplerPanel> (view, t);
    samplerPanel->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
        if (sp) { sp->closePanels(); sp->resized(); } }); };
    samplerPanel->onLoad = [this, t] {
        chooseSample ([this, t] (juce::File f) { st.setSamplerFile (t, f.getFullPathName().toStdString()); refresh(); });
    };
    showMixer = false;
    top.mixerButton.setToggleState (false, juce::dontSendNotification);
    mixer.setVisible (false);
    addAndMakeVisible (*samplerPanel);
    resized();
}

void StudioView::showSound (int t)
{
    closePanels();
    view.selectedTrack = t;
    soundPanel = std::make_unique<SoundPanel> (view, t);
    soundPanel->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
        if (sp) { sp->closePanels(); sp->resized(); } }); };
    showMixer = false;
    top.mixerButton.setToggleState (false, juce::dontSendNotification);
    mixer.setVisible (false);
    addAndMakeVisible (*soundPanel);
    resized();
}

void StudioView::closePanels()
{
    if (looperPanel) { removeChildComponent (looperPanel.get()); looperPanel.reset(); }
    if (padsPanel) { removeChildComponent (padsPanel.get()); padsPanel.reset(); }
    if (samplerPanel) { removeChildComponent (samplerPanel.get()); samplerPanel.reset(); }
    if (soundPanel) { removeChildComponent (soundPanel.get()); soundPanel.reset(); }
    if (eqPanel) { removeChildComponent (eqPanel.get()); eqPanel.reset(); }
    if (roll) { removeChildComponent (roll.get()); roll.reset(); }
    if (drumPanel) { removeChildComponent (drumPanel.get()); drumPanel.reset(); }
}

void StudioView::showDrums (uint64_t id)
{
    closePanels();
    for (int t = 0; t < st.numTracks(); ++t)   // hear the drums while editing
        for (auto& r : st.regions (t)) if (r.id == id) { view.selectedTrack = t; st.setLiveTrack (t); }
    drumPanel = std::make_unique<DrumPanel> (view, id);
    drumPanel->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
        if (sp) { sp->closePanels(); sp->resized(); } }); };
    showMixer = false;
    top.mixerButton.setToggleState (false, juce::dontSendNotification);
    mixer.setVisible (false);
    addAndMakeVisible (*drumPanel);
    resized();
}

void StudioView::showEq (int t)
{
    const bool same = eqPanel && eqPanel->track == t;
    closePanels();
    if (! same)
    {
        eqPanel = std::make_unique<FxPanel> (view, t);
        eqPanel->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
            if (sp) { sp->closePanels(); sp->resized(); } }); };
        showMixer = false;
        top.mixerButton.setToggleState (false, juce::dontSendNotification);
        mixer.setVisible (false);
        addAndMakeVisible (*eqPanel);
    }
    resized();
}

void StudioView::showRoll (uint64_t id)
{
    closePanels();
    roll = std::make_unique<PianoRoll> (view, id);
    roll->onClose = [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] {
        if (sp) { sp->closePanels(); sp->resized(); } }); };
    showMixer = false;
    top.mixerButton.setToggleState (false, juce::dontSendNotification);
    mixer.setVisible (false);
    addAndMakeVisible (*roll);
    resized();
}

void StudioView::updateScroll()
{
    const double visible = juce::jmax (1.0, (getWidth() - TracksArea::headerW) / view.pps);
    const double total = juce::jmax (st.lengthSeconds() + visible * 0.6, visible + view.viewStart, 60.0);
    hbar.setRangeLimits (0, total, juce::dontSendNotification);
    hbar.setCurrentRange (view.viewStart, visible, juce::dontSendNotification);
}

void StudioView::zoomAround (double factor, double at)
{
    const float xAt = view.timeToX (at);
    view.pps = juce::jlimit (4.0, 1200.0, view.pps * factor);
    view.viewStart = juce::jmax (0.0, at - xAt / view.pps);
    if (view.viewMoved) view.viewMoved();
}

void StudioView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto le = e.getEventRelativeTo (&tracks);
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        zoomAround (w.deltaY > 0 ? 1.2 : 1 / 1.2, view.xToTime ((float) (le.x - TracksArea::headerW)));
        return;
    }
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const double d = (std::abs (w.deltaX) > 0 ? -w.deltaX : -w.deltaY) * 300 / view.pps;
        view.viewStart = juce::jmax (0.0, view.viewStart + d);
        if (view.viewMoved) view.viewMoved();
        return;
    }
    Component::mouseWheelMove (e, w);
}

void StudioView::paint (juce::Graphics& g) { g.fillAll (col::bg); }

void StudioView::showCommunity()
{
    if (! community)
    {
        CommunityHost h;
        h.songsFolder = [this] { return songsFolder(); };
        h.saveSong = [this] { return st.save(); };
        h.confirmDiscard = [this] (std::function<void()> go) { confirmDiscard (std::move (go)); };
        h.openSongFile = [this] (const juce::File& f) {
            if (juce::File (st.projectPath()) != f) endLive();   // a live session follows one open song
            if (juce::File (st.projectPath()) != f && ! st.openProject (f.getFullPathName().toStdString()))
            { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't open", f.getFileName()); return; }
            view.selected = 0; view.selectedTrack = -1; view.viewStart = 0;
            lastTrackCount = -1;
            refresh();
            if (community) community->setVisible (false);   // to the studio, with the song open
        };
        h.close = [this] { if (community) community->setVisible (false); };
        h.goLive = [this] (const juce::String& pid, const juce::String& t) { goLive (pid, t); };
        h.endLive = [this] { endLive(); };
        h.liveProject = [this] { return live ? live->projectId : juce::String(); };
        community = std::make_unique<CommunityView> (st, std::move (h));
        addChildComponent (*community);
    }
    community->setVisible (true);
    community->toFront (true);
    community->refresh();
    resized();
}

void StudioView::resized()
{
    if (tour) tour->setBounds (getLocalBounds());
    auto r = getLocalBounds();
    top.setBounds (r.removeFromTop (54));
    if (community) community->setBounds (getLocalBounds().withTrimmedTop (54));
    status.setBounds (r.removeFromBottom (22).reduced (10, 0));
    if (loopBrowser)
        loopBrowser->setBounds (r.removeFromRight (310));
    if (keysPanel)
        keysPanel->setBounds (r.removeFromBottom (150));
    if (eqPanel)
        eqPanel->setBounds (r.removeFromBottom (juce::jmin (400, r.getHeight() - 160)));
    else if (roll)
        roll->setBounds (r.removeFromBottom (juce::jmin (420, r.getHeight() / 2 + 60)));
    else if (padsPanel)
        padsPanel->setBounds (r.removeFromBottom (juce::jmin (420, r.getHeight() - 150)));
    else if (looperPanel)
        looperPanel->setBounds (r.removeFromBottom (juce::jmin (340, r.getHeight() - 160)));
    else if (soundPanel)
        soundPanel->setBounds (r.removeFromBottom (juce::jmin (getWidth() < 1500 ? 470 : 380, r.getHeight() - 140)));
    else if (samplerPanel)
        samplerPanel->setBounds (r.removeFromBottom (juce::jmin (330, r.getHeight() - 160)));
    else if (drumPanel)
        drumPanel->setBounds (r.removeFromBottom (juce::jmin (12 * DrumSteps::rowH + 90, r.getHeight() - 140)));
    else if (showMixer)
        mixer.setBounds (r.removeFromBottom (300));
    hbar.setBounds (r.removeFromBottom (12).withTrimmedLeft (TracksArea::headerW));
    auto rul = r.removeFromTop (30);
    ruler.setBounds (rul.withTrimmedLeft (TracksArea::headerW));
    scroller.setBounds (r);
    const int contentH = juce::jmax (r.getHeight(), (st.numTracks() + 1) * TracksArea::rowH + 20);
    tracks.setSize (r.getWidth() - (contentH > r.getHeight() ? scroller.getScrollBarThickness() : 0), contentH);
    playhead.setBounds (rul.getX() + TracksArea::headerW, rul.getY(),
                        r.getWidth() - TracksArea::headerW - scroller.getScrollBarThickness(), rul.getHeight() + r.getHeight());
    updateScroll();
}

void StudioView::timerCallback()
{
    top.tick();
    if (const auto now = juce::Time::getMillisecondCounter(); now - lastMpcCheck > 2000) { lastMpcCheck = now; checkForMpc(); }
    if (! editions.isEmpty() && ++editionTicks % 15 == 0) checkEditions();
    playhead.repaint();
    if (st.isPlaying())   // keep the playhead in view
    {
        const double visible = (getWidth() - TracksArea::headerW) / view.pps;
        const double p = st.position();
        if (p > view.viewStart + visible * 0.92 || p < view.viewStart)
        {
            view.viewStart = juce::jmax (0.0, p - visible * 0.1);
            if (view.viewMoved) view.viewMoved();
        }
    }
    if (showMixer) mixer.meters();
    tracks.meters();
    st.tick();
    if (roll && st.isPlaying()) roll->tick();
    if (drumPanel && st.isPlaying()) drumPanel->tick();
    static int n = 0;
    if (st.isRecording() && ++n % 15 == 0) tracks.update();   // recorded regions grow
    if (st.isPlaying() && n % 3 == 0) tracks.repaintAutomation();   // the lanes' values follow (and grow while writing)
    if (st.isPlaying()) ++n;
}

bool StudioView::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    const auto cmd = k.getModifiers().isCommandDown();
    const int c = k.getKeyCode();
    if (c == juce::KeyPress::spaceKey) { st.isPlaying() ? st.stop() : st.play(); return true; }
    if (keysPanel && keysPanel->keyPressed (k)) return true;   // computer keys play notes while Keys is open
    if (cmd && (c == 'Z' || c == 'z')) { k.getModifiers().isShiftDown() ? st.redo() : st.undo(); refresh(); return true; }
    if (cmd && (c == 'Y' || c == 'y')) { st.redo(); refresh(); return true; }
    if (cmd && (c == 'S' || c == 's')) { saveSong (k.getModifiers().isShiftDown()); return true; }
    if (cmd && (c == 'O' || c == 'o')) { openSong(); return true; }
    if (cmd && (c == 'N' || c == 'n')) { newSong(); return true; }
    if (cmd && k.getModifiers().isShiftDown() && (c == 'D' || c == 'd') && view.selectedTrack >= 0)
    {
        const int t = st.duplicateTrack (view.selectedTrack);
        if (t >= 0) view.selectedTrack = t;
        lastTrackCount = -1;
        refresh();
        return true;
    }
    if (cmd && (c == 'D' || c == 'd') && view.selected) { st.duplicateRegion (view.selected); refresh(); return true; }
    if ((c == juce::KeyPress::deleteKey || c == juce::KeyPress::backspaceKey) && view.selected)
    {
        st.deleteRegion (view.selected);
        view.selected = 0;
        refresh();
        return true;
    }
    if (! cmd && (c == 'S' || c == 's') && view.selected) { st.splitRegion (view.selected, st.position()); refresh(); return true; }
    if (! cmd && (c == 'T' || c == 't')) { top.tapTempo(); return true; }   // tap tempo
    if (! cmd && (c == 'L' || c == 'l'))
    {
        st.setLoop (! st.looping(), st.loopStart(), st.loopEnd() > st.loopStart() + 0.01 ? st.loopEnd() : st.beatsToSeconds (16));
        refresh();
        return true;
    }
    if (! cmd && (c == 'R' || c == 'r')) { top.onRecord(); return true; }
    if (c == juce::KeyPress::homeKey) { st.setPosition (0); view.viewStart = 0; view.viewMoved(); return true; }
    if (c == '=' || c == '+') { zoomAround (1.25, st.position()); return true; }
    if (c == '-') { zoomAround (0.8, st.position()); return true; }
    return false;
}

bool StudioView::keyStateChanged (bool, juce::Component*)
{
    if (keysPanel) { keysPanel->keysChanged(); return true; }
    return false;
}

void StudioView::showAddTrack()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Add track");
    m.addItem (1, "Voice / Audio  (record or import)");
    m.addItem (7, "Roomtune instrument  (pianos, strings, synths, drum kits...)");
    m.addItem (8, "Your VST3 / AU instrument  (on its own)");
    m.addItem (2, "Instrument  (Blenda: your VST3 / AUv3 instruments, blended)");
    m.addItem (20, "Instrument with a starter chord part");
    m.addItem (4, "Drums  (step sequencer for a drum plugin)");
    m.addItem (6, "Pads  (sample, chop and play - 64 pads)");
    m.addItem (5, "Sampler  (one sound across the keys)");
    m.addItem (3, "Import audio file...");
    m.addSeparator();
    m.addItem (9, "Bus track  (send tracks into it; its FX work on all of them)");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (top.mixerButton), [this] (int r) {
        if (r == 9)
        {
            int n = 1;
            for (int t = 0; t < st.numTracks(); ++t) if (st.isBus (t)) ++n;
            view.selectedTrack = st.addBusTrack ("Bus " + std::to_string (n));
            refresh();
            return;
        }
        // a new track starts armed (record button on) and the others are disarmed, ready to record; imported files don't
        const int before = st.numTracks();
        auto armNew = [this] (int from) {
            if (from >= st.numTracks()) return;   // nothing was added
            for (int t = 0; t < from; ++t) if (st.trackInfo (t).armed) st.setTrackArmed (t, false);
            for (int t = from; t < st.numTracks(); ++t) st.setTrackArmed (t, true);
            refresh();
        };
        const juce::ScopeGuard armAtEnd { [armNew, before, r] { if (r != 3) armNew (before); } };
        if (r == 1) view.selectedTrack = st.addAudioTrack ("Audio " + std::to_string (st.numTracks() + 1));
        auto newInstrument = [this] (const std::string& name, bool drums) {
            const int t = st.addFullBlendaTrack (name);
            if (t < 0) return -1;
            if (drums) st.setTrackIsDrums (t, true);
            view.selectedTrack = t;
            st.setLiveTrack (t);
            return t;
        };
        if (r == 8)
        {
            juce::PopupMenu pm;
            std::vector<Studio::UserPlugin> ins;
            for (auto& u : Studio::userPlugins()) if (u.instrument) ins.push_back (u);
            for (size_t i = 0; i < ins.size(); ++i) pm.addItem ((int) i + 1, juce::String (ins[i].name) + "   (" + juce::String (ins[i].maker) + ")");
            if (ins.empty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No instruments found yet",
                    "Find your plug-ins first: Browse > Effects > \"Find your plug-ins\" (double-click). Then they're listed here and in Browse > Instruments.");
                return;
            }
            pm.showMenuAsync ({}, [this, ins, armNew] (int k) {
                if (k <= 0) return;
                const int b = st.numTracks();
                dropSoundOn ("vsti:" + ins[(size_t) k - 1].id, -1);
                armNew (b);
            });
        }
        if (r == 7)
            showSounds ([this] (std::string path) {
                const auto f = juce::File (juce::String (path));
                const bool drums = f.getParentDirectory().getFileName() == "Drums";
                const int t = st.addInstrumentTrack (f.getFileNameWithoutExtension().toStdString(), path);
                if (t < 0) return;
                for (int o = 0; o < st.numTracks(); ++o) if (o != t && st.trackInfo (o).armed) st.setTrackArmed (o, false);
                st.setTrackArmed (t, true);
                if (drums) { st.setTrackIsDrums (t, true); st.setTrackColour (t, 0xffe8607a); }
                const int per = st.timeSigNumerator();
                const double at = std::floor (st.secondsToBeats (st.position()) / per) * per;
                st.addMidiRegion (t, at, per * 4.0, drums ? DrumPanel::starterBeat (4, per) : std::vector<Note> {});
                view.selectedTrack = t;
                st.setLiveTrack (t);
                refresh();
            });
        if (r == 2)
        {
            const int t = newInstrument ("Instrument " + std::to_string (st.numTracks() + 1), false);
            if (t >= 0)
            {
                const int per = st.timeSigNumerator();
                st.addMidiRegion (t, std::floor (st.secondsToBeats (st.position()) / per) * per, per * 4.0, {});
                refresh();
                if (view.openEdition) view.openEdition (t, -1);   // Blenda opens: load your instruments into its slots
            }
        }
        if (r == 4)
        {
            const int t = newInstrument ("Drums", true);
            if (t < 0) return;
            st.setTrackColour (t, 0xffe8607a);
            const int per = st.timeSigNumerator();
            const double at = std::floor (st.secondsToBeats (st.position()) / per) * per;
            st.addMidiRegion (t, at, per * 4.0, DrumPanel::starterBeat (4, per));   // standard (GM) drum notes
            for (auto& rg : st.regions (t)) showDrums (rg.id);
            refresh();
            if (view.openEdition) view.openEdition (t, -1);
        }
        if (r == 6)
        {
            const int t = st.addPadTrack ("Pads " + std::to_string (st.numTracks() + 1));
            if (t >= 0)
            {
                st.setTrackColour (t, 0xfff2a65a);
                const int per = st.timeSigNumerator();
                st.addMidiRegion (t, std::floor (st.secondsToBeats (st.position()) / per) * per, per * 4.0, {});
                view.selectedTrack = t;
                refresh();
                showPads (t);
            }
        }
        if (r == 5)
            chooseSample ([this] (juce::File f) { if (view.makeSampler) view.makeSampler (f.getFullPathName().toStdString(), f.getFileNameWithoutExtension().toStdString()); });
        if (r == 20)
        {
            int t = newInstrument ("Chords " + std::to_string (st.numTracks() + 1), false);
            if (t < 0) return;
            // a starter chord region, so the track makes sound (the piano roll comes in the next update)
            const int per = st.timeSigNumerator();
            std::vector<Note> notes;
            const int root = 48 + st.keyRoot();
            const bool minor = st.keyMinor();
            for (int bar = 0; bar < 4; ++bar)
            {
                const int deg[] = { 0, minor ? 8 : 9, minor ? 3 : 5, minor ? 10 : 7 };   // i-VI-III-VII / I-vi-IV-V
                const int r0 = root + deg[bar];
                for (int iv : { 0, (minor ? (bar == 0 ? 3 : 4) : (bar == 1 ? 3 : 4)), 7 })
                    notes.push_back ({ r0 + iv, bar * (double) per, per - 0.1, 90 });
            }
            st.addMidiRegion (t, st.secondsToBeats (st.position()), per * 4.0, notes);
            refresh();
            if (view.openEdition) view.openEdition (t, -1);
        }
        if (r == 3)
        {
            chooser = std::make_unique<juce::FileChooser> ("Import audio", songsFolder(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this] (const juce::FileChooser& fc) {
                for (auto& f : fc.getResults())
                {
                    int t = st.addAudioTrack (f.getFileNameWithoutExtension().toStdString());
                    if (! st.addAudioRegion (t, f.getFullPathName().toStdString(), st.position()))
                    {
                        st.deleteTrack (t);
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't import",
                                                                f.getFileName() + " isn't an audio file Roomtune can read.");
                    }
                }
                refresh();
            });
        }
        refresh();
    });
}

bool StudioView::confirmDiscard (std::function<void()> then)
{
    if (! st.hasChanges() || st.numTracks() == 0) { then(); return true; }
    auto opts = juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                    .withTitle ("Save changes?").withMessage ("This song has changes that aren't saved.")
                    .withButton ("Save", 1).withButton ("Don't save", 2).withButton ("Cancel", 0);
    juce::AlertWindow::showAsync (opts, [this, then] (int r) {
        if (r == 1) { st.save(); then(); }
        else if (r == 2) then();
    });
    return false;
}

void StudioView::newSong()
{
    confirmDiscard ([this] {
        auto f = songsFolder().getNonexistentChildFile ("Untitled", ".roomtone", false);
        endLive();   // a live session follows one open song
        st.newProject (f.getFullPathName().toStdString());
        view.selected = 0; view.selectedTrack = -1; view.viewStart = 0;
        lastTrackCount = -1;
        refresh();
    });
}

void StudioView::openSong()
{
    confirmDiscard ([this] {
        chooser = std::make_unique<juce::FileChooser> ("Open a song", songsFolder(), "*.roomtone;*.roomtonepack;*.tracktionedit");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (f.hasFileExtension ("roomtonepack"))
            {   // a song from another device: unpacked into its own folder in Documents/Roomtone
                if (st.importPack (f.getFullPathName().toStdString(), songsFolder().getFullPathName().toStdString()).empty())
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't open", f.getFileName() + " isn't a Roomtune pack.");
            }
            else if ((endLive(), ! st.openProject (f.getFullPathName().toStdString())))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't open", f.getFileName());
            view.selected = 0; view.selectedTrack = -1; view.viewStart = 0;
            lastTrackCount = -1;
            refresh();
        });
    });
}

void StudioView::sharePack()
{
    auto song = juce::File (st.projectPath());
    chooser = std::make_unique<juce::FileChooser> ("Save the song as one file, to open on another device",
                                                   song.withFileExtension ("roomtonepack"), "*.roomtonepack");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc) {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        f = f.withFileExtension ("roomtonepack");
        int n = 0;
        juce::MouseCursor::showWaitCursor();
        const bool ok = st.exportPack (f.getFullPathName().toStdString(), &n);
        juce::MouseCursor::hideWaitCursor();
        refresh();
        juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
            ok ? "Ready to share" : "Couldn't save the pack",
            ok ? f.getFileName() + " has the song and its " + juce::String (n) + " sound" + (n == 1 ? "" : "s") + " (" + juce::File::descriptionOfSizeInBytes (f.getSize()) + ").\n\n"
                 "Move it to your iPad or another PC (iCloud Drive, OneDrive, Google Drive, AirDrop, email, or a cable), "
                 "then open it in Roomtune there: Menu > Open..."
               : juce::String ("Check there's space where you saved it."));
    });
}

void StudioView::saveSong (bool askName)
{
    const bool untitled = juce::File (st.projectPath()).getFileNameWithoutExtension().startsWith ("Untitled");
    if (! askName && ! untitled) { st.save(); refresh(); return; }
    chooser = std::make_unique<juce::FileChooser> ("Save song as", juce::File (st.projectPath()), "*.roomtone");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc) {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        st.saveAs (f.withFileExtension ("roomtone").getFullPathName().toStdString());
        refresh();
    });
}

void StudioView::showSounds (std::function<void (std::string)> picked)
{
    auto all = Studio::sounds();
    if (all.empty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "No instruments yet",
            "Roomtune's instruments come as Roomtone-Instruments zip files. Put them in Documents\\Roomtone (or leave them in "
            "Downloads) and reopen Roomtune: it unpacks them by itself and they appear here.");
        return;
    }
    juce::PopupMenu m, favMenu;
    std::map<std::string, juce::PopupMenu> cats;
    std::map<std::string, std::map<std::string, juce::PopupMenu>> packCats;   // pack > category
    std::vector<std::string> paths;
    const auto star = juce::String::fromUTF8 ("\xe2\x98\x85 ");
    for (auto& s : all)
    {
        paths.push_back (s.path);
        const bool fav = isFavorite (s.path);
        (s.pack.empty() ? cats[s.category] : packCats[s.pack][s.category]).addItem ((int) paths.size(), (fav ? star : juce::String()) + juce::String (s.name));
        if (fav) favMenu.addItem ((int) paths.size(), juce::String (s.name) + "   (" + juce::String (s.category) + ")");
    }
    m.addSectionHeader (star + "Favourites   (Shift+click any sound to star or unstar it)");
    if (favMenu.getNumItems() > 0) m.addSubMenu ("Favourites", favMenu);
    else m.addItem (-1, "None yet", false);
    m.addSeparator();
    for (auto& [pack, pc] : packCats)
    {
        m.addSectionHeader (pack);
        for (auto& [c, sub] : pc) m.addSubMenu (c, sub);
        m.addSeparator();
    }
    if (! cats.empty())
    {
        m.addSectionHeader (Studio::sampleLibrary().empty() ? "Blenda sounds (sample library not found: Menu > Sample library)" : "Blenda sounds");
        for (auto& [c, sub] : cats) m.addSubMenu (c, sub);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withMinimumWidth (220), [this, paths, picked] (int r) {
        if (r <= 0 || r > (int) paths.size()) return;
        if (juce::ModifierKeys::currentModifiers.isShiftDown())   // Shift+click: star / unstar, and the menu comes back
        {
            toggleFavorite (paths[(size_t) r - 1]);
            juce::Component::SafePointer<StudioView> sp (this);
            juce::MessageManager::callAsync ([sp, picked] { if (sp) sp->showSounds (picked); });
            return;
        }
        picked (paths[(size_t) r - 1]);
    });
}

void StudioView::chooseLibrary()
{
    chooser = std::make_unique<juce::FileChooser> ("Find the Blenda Library folder (it has folders like Pianos, Strings...)",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc) {
        auto d = fc.getResult();
        if (d == juce::File()) return;
        if (Studio::setSampleLibrary (d.getFullPathName().toStdString()))
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "Roomtone"; o.filenameSuffix = ".settings"; o.folderName = "Roomtone"; o.osxLibrarySubFolder = "Application Support";
            juce::PropertiesFile p (o);
            p.setValue ("blendaLibrary", d.getFullPathName());
            p.saveIfNeeded();
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Sample library found",
                "Roomtune will use " + d.getFullPathName() + ". Sounds chosen from now on use it; reopen a song to reload its sounds.");
        }
        else
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Not a Blenda library",
                "No instruments (.sfz) were found in that folder's subfolders.");
    });
}

void StudioView::exportMix()
{
    auto def = songsFolder().getChildFile (juce::File (st.projectPath()).getFileNameWithoutExtension() + ".wav");
    chooser = std::make_unique<juce::FileChooser> ("Export the mix", def, "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc) {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        st.stop();
        const bool ok = st.renderTo (f.withFileExtension ("wav").getFullPathName().toStdString());
        juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
            ok ? "Exported" : "Export failed", ok ? f.withFileExtension ("wav").getFullPathName() : "The mix could not be written.");
    });
}

void StudioView::exportStems()
{
    const auto song = juce::File (st.projectPath()).getFileNameWithoutExtension();
    chooser = std::make_unique<juce::FileChooser> ("Choose where the stems go (a \"" + song + " Stems\" folder is made there)", songsFolder());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this, song] (const juce::FileChooser& fc) {
        auto d = fc.getResult();
        if (! d.isDirectory()) return;
        auto dir = d.getNonexistentChildFile (song + " Stems", {}, false);
        st.stop();
        juce::MouseCursor::showWaitCursor();
        const int n = st.renderStems (dir.getFullPathName().toStdString());
        juce::MouseCursor::hideWaitCursor();
        juce::AlertWindow::showMessageBoxAsync (n > 0 ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
            n > 0 ? "Stems exported" : "Export failed",
            n > 0 ? juce::String (n) + " stems (one WAV per track, with its own effects and level; the master's mastering left off) in\n"
                        + dir.getFullPathName()
                  : "No stems could be written. Tracks that are muted or empty are skipped.");
    });
}

namespace {
// Audio settings: the device chooser (driver type - ASIO, Windows Audio, DirectSound - devices, channels, rate,
// buffer), what's open right now, a test beep and a live input meter, and help for the usual Windows problems.
struct AudioSettings : juce::Component, juce::Timer
{
    explicit AudioSettings (Studio& s) : st (s), selector (s.audioDevices(), 0, 256, 0, 256, false, false, true, false)
    {
        addAndMakeVisible (selector);
        summary.setFont (font (12.5f, true));
        summary.setColour (juce::Label::textColourId, col::text);
        addAndMakeVisible (summary);
        test.onClick = [this] { st.playTestSound(); };
        addAndMakeVisible (test);
        help.setMultiLine (true);
        help.setReadOnly (true);
        help.setCaretVisible (false);
        help.setColour (juce::TextEditor::backgroundColourId, col::panel2);
        help.setColour (juce::TextEditor::textColourId, col::dim);
        help.setFont (font (12));
        help.setText ("No sound out? Pick your speakers or interface under Output, then press Test sound.\n"
                      "Input meter not moving? Pick your microphone or interface under Input and tick its channels. On Windows also check "
                      "Settings > Privacy & security > Microphone: \"Let desktop apps access your microphone\" must be On.\n"
                      "Audio interface (Focusrite, Behringer, PreSonus...): choose ASIO as the type and your interface's ASIO driver for the "
                      "lowest delay. Close other apps that use the interface in ASIO. A smaller buffer = less delay, a bigger one = fewer clicks.\n"
                      "Each audio track records from the input chosen in its right-click menu (Input).");
        addAndMakeVisible (help);
        setSize (620, 640);
        startTimerHz (20);
    }
    void timerCallback() override
    {
        summary.setText (st.audioDeviceSummary(), juce::dontSendNotification);
        level = juce::jmax (st.inputLevel(), level * 0.85f);
        repaint (meter);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::panel);
        g.setColour (col::dim);
        g.setFont (font (12));
        g.drawText ("Input", meter.withWidth (50).translated (-56, 0), juce::Justification::centredRight);
        g.setColour (col::bg);
        g.fillRoundedRectangle (meter.toFloat(), 4);
        const float db = level > 1e-6f ? 20 * std::log10 (level) : -100;
        const float w = meter.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60) / 60);
        g.setColour (db > -3 ? col::mute : col::accent);
        g.fillRoundedRectangle (meter.toFloat().withWidth (w), 4);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        summary.setBounds (r.removeFromTop (36));
        auto row = r.removeFromTop (28);
        test.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (70);
        meter = row.reduced (0, 6);
        r.removeFromTop (8);
        help.setBounds (r.removeFromBottom (140));
        r.removeFromBottom (8);
        selector.setBounds (r);
    }
    Studio& st;
    juce::AudioDeviceSelectorComponent selector;
    juce::Label summary;
    juce::TextButton test { "Test sound" };
    juce::TextEditor help;
    juce::Rectangle<int> meter;
    float level = 0;
};
}

// the MPC's USB audio as Roomtune's sound card (ASIO first, then Windows audio): its outputs come in as inputs
void StudioView::useMpcSoundCard()
{
    auto& dm = st.audioDevices();
    juce::String found, foundType;
    for (auto* type : dm.getAvailableDeviceTypes())
    {
        type->scanForDevices();
        for (auto& name : type->getDeviceNames (false))
            if (name.containsIgnoreCase ("MPC") && (found.isEmpty() || type->getTypeName() == "ASIO")) { found = name; foundType = type->getTypeName(); }
    }
    if (found.isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No MPC found",
            "Roomtune can't see an MPC sound card. Connect the MPC by USB, set it to work with a computer (see Menu > MPC > "
            "How to set up the MPC...), then try again.");
        return;
    }
    dm.setCurrentAudioDeviceType (foundType, true);
    auto setup = dm.getAudioDeviceSetup();
    setup.outputDeviceName = found;
    if (auto* type = dm.getCurrentDeviceTypeObject())
        for (auto& in : type->getDeviceNames (true))
            if (in.containsIgnoreCase ("MPC")) setup.inputDeviceName = in;
    setup.useDefaultInputChannels = setup.useDefaultOutputChannels = true;
    const auto err = dm.setAudioDeviceSetup (setup, true);
    juce::AlertWindow::showMessageBoxAsync (err.isEmpty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
        err.isEmpty() ? "Using the MPC" : "The MPC didn't start",
        err.isEmpty() ? "Roomtune now plays through " + found + " (" + foundType + "). To record or hear the MPC's own sounds, set an audio "
                        "track's input to the MPC's outputs (the input button on the track) and turn on MON."
                      : err + "\n\nMenu > Audio settings shows the devices Roomtune can use.");
    refresh();
}

// an MPC plugged in: offer (once) to set Roomtune up for it
void StudioView::checkForMpc()
{
    juce::String mpc;
    for (auto& n : st.midiInputs()) if (st.isMpcPort (n)) { mpc = juce::String (n); break; }
    if (mpc.isEmpty() || mpcAsked || appSettings().getBoolValue ("mpcSetupDone", false) || appSettings().getBoolValue ("mpcSetupNever", false))
        return;
    mpcAsked = true;   // once per session at most
    auto opts = juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                    .withTitle ("Your MPC is connected")
                    .withMessage ("Roomtune sees " + mpc + ". Set it up for your MPC?\n\n"
                                  "  - Roomtune follows the MPC's tempo, play and stop\n"
                                  "  - Roomtune plays through the MPC, and its outputs can be recorded\n"
                                  "  - each MPC MIDI channel that starts playing gets its own track here (\"MPC ch 1\", \"MPC ch 2\"...)\n\n"
                                  "You can change these later in Menu > MPC.")
                    .withButton ("Set it up", 1).withButton ("Not now", 2).withButton ("Don't ask again", 3)
                    .withAssociatedComponent (this);
    juce::AlertWindow::showAsync (opts, [this] (int r) {
        if (r == 1) setUpForMpc();
        else if (r == 3) { appSettings().setValue ("mpcSetupNever", true); appSettings().saveIfNeeded(); }
    });
}

void StudioView::setUpForMpc()
{
    st.setFollowMidiClock (true);
    st.setAutoMpcChannels (true);
    appSettings().setValue ("followMidiClock", true);
    appSettings().setValue ("autoMpcChannels", true);
    appSettings().setValue ("mpcSetupDone", true);
    appSettings().saveIfNeeded();
    useMpcSoundCard();
}

void StudioView::mpcHelp()
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Using your MPC with Roomtune",
        "Connect the MPC to the PC with a USB-C cable and keep the MPC in standalone mode. On the MPC, set its USB-C port to "
        "work with a computer (as a device), in Preferences.\n\n"
        "1. The MPC plays Roomtune's sounds and your VSTs\n"
        "On the MPC, make a MIDI track and set its MIDI output to the computer (USB) port. The pads and keys then play the "
        "Roomtune track that's selected or armed (R), like a keyboard.\n"
        "For several at once, give each Roomtune track its own MIDI channel (Menu > MPC > One MIDI channel per track, or "
        "right-click a track's header > MIDI channel) and set each MPC MIDI track to that channel: MPC track on channel 1 "
        "plays the first, channel 2 the second, and so on, all together.\n\n"
        "2. Roomtune plays and records the MPC's own sounds\n"
        "In Roomtune: Menu > MPC > Use the MPC as the sound card. Send the MPC's tracks to its USB outputs, then in Roomtune "
        "set an audio track's input to those outputs and turn on MON to hear them, or R to record them. Roomtune's own "
        "sound plays out through the MPC.\n\n"
        "Or let Roomtune do it: with Menu > MPC > New MPC channels get their own track, each MPC channel that starts "
        "playing gets a new track here by itself.\n\n"
        "3. The MPC leads the tempo\n"
        "On the MPC, turn on sending MIDI clock to the USB port (in its sync settings). In Roomtune: Menu > MPC > Follow the "
        "MPC's clock. Roomtune takes the MPC's tempo, and starts, stops and jumps when the MPC does.\n\n"
        "The MPC's menu names can differ between OS versions; Akai's manual for your OS has the exact places.");
}

void StudioView::audioSettings()
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new AudioSettings (st));
    o.dialogTitle = "Audio settings";
    o.dialogBackgroundColour = col::panel;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}

void StudioView::openMastering()
{
    // the master's chain; the first time, with Mastering already in it
    if (st.trackEffects (Studio::masterTrack).empty()) st.addTrackEffect (Studio::masterTrack, "master");
    if (! (eqPanel && eqPanel->track == Studio::masterTrack)) showEq (Studio::masterTrack);
    if (eqPanel) eqPanel->select (1);
    refresh();
}

juce::Component* TopBar::part (const juce::String& n)
{
    if (n == "add") return &add;
    if (n == "rec") return &rec;
    if (n == "recMode") return &recMode;
    if (n == "play") return &play;
    if (n == "tempo") return &tempo;
    if (n == "tap") return &tap;
    if (n == "key") return &key;
    if (n == "menu") return &menu;
    if (n == "undo") return &undo;
    return nullptr;
}

void StudioView::startTour()
{
    closePanels();
    auto t = [this] (const char* n) { return std::function<juce::Component*()> ([this, n] { return top.part (n); }); };
    auto b = [] (juce::Component& c) { return std::function<juce::Component*()> ([&c] { return &c; }); };
    std::vector<Tour::Step> steps {
        { {}, "Welcome to Roomtune Studio Suite", "A quick look around: about a minute. Skip it any time; it's in Menu > Tutorial whenever you want it again." },
        { t ("add"), "Add a track", "Voice / audio to record or import, a Roomtune instrument (pianos, strings, drum kits...), Blenda with your own VST3 "
                                    "instruments, drums, pads or a sampler. You can also drag an audio file straight onto the timeline." },
        { t ("rec"), "Record", "Arm a track with its R button, pick its input (mono or stereo) and press record. The meter under its fader shows your "
                               "mic is coming in, and the take draws as you go." },
        { t ("recMode"), "How it records", "Overdub (layer takes) or Replace, Punch in / out with pre-roll and post-roll, auto crossfades, "
                                           "low-latency monitoring, and writing automation while you play." },
        { t ("play"), "Play, loop, metronome", "Space plays and stops. The loop button repeats the range on the ruler; drag on the ruler to set it." },
        { t ("tempo"), "Tempo and key", "Set the song's tempo (or press Tap to the beat, or the T key) and its key. Loops and samples you drag in "
                                        "follow both, and stretched samples stay on tempo when you change their key." },
        { b (top.loopsButton), "Browse", "Loops, Transitions (risers, builds, impacts, whooshes: double-click a riser and it ends right on the next bar) "
                                         "and Effects to drag onto tracks. Click the star to keep favourites." },
        { b (top.keysButton), "Keys", "Play the selected instrument with your computer keyboard, the on-screen keys or a MIDI keyboard. "
                                      "Note repeat (down to 1/64, dotted and triplet) and chords (even chords that fit your key) are here." },
        { b (top.samplerButton), "Sampler", "Drop in any sound: Roomtune finds its key. Play it across the keys or chop it into slices; the Tune knob "
                                            "shows the note you land on." },
        { b (top.mixerButton), "Mixer", "Every track's fader, pan, EQ and effects, plus mastering and Auto-mix for a quick starting balance." },
        { b (scroller), "Tracks", "Right-click a track for Automation (draw volume, pan or any plug-in knob over time), Duplicate, Input, Colour, "
                                "note repeat and chords. Alt+drag a region to copy it; double-click an instrument region for its piano roll." },
        { b (top.communityButton), "Community", "Publish songs, see Heat of the Day, enter the Weekly Challenge, post short videos, follow people, "
                                                "remix and make songs together live." },
        { t ("menu"), "Menu", "New, open, save, share a song as one file, export a WAV, audio settings, and this tutorial again. Have fun!" },
    };
    tour = std::make_unique<Tour> (*this, steps);
    tour->onFinished = [this] {
        appSettings().setValue ("tourSeen", true);
        appSettings().saveIfNeeded();
        juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<StudioView> (this)] { if (sp) sp->tour.reset(); });
    };
    addAndMakeVisible (*tour);
    tour->setBounds (getLocalBounds());
    tour->toFront (true);
}

void StudioView::showMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "New song", true, false);
    m.addItem (2, "Open...");
    m.addItem (3, "Save");
    m.addItem (4, "Save as...");
    m.addItem (12, "Share as one file (for iPad / another PC)...");
    m.addItem (13, "Community (publish, feed, make songs together)...");
    m.addSeparator();
    m.addItem (11, "Auto-mix (a starting balance for every track)");
    m.addItem (10, "Master the song (mastering on the master)...");
    m.addItem (5, "Export mix (WAV)...");
    m.addItem (16, "Export stems (one WAV per track)...");
    m.addItem (6, "Audio settings...");
    {
        juce::PopupMenu sm;
        const auto v = appSettings().getValue ("stretchDropped", "ask");
        sm.addItem (30, "Ask each time", true, v == "ask");
        sm.addItem (31, "Always stretch to the song's tempo", true, v == "always");
        sm.addItem (32, "Never (keep their own speed)", true, v == "never");
        m.addSubMenu ("Samples dragged in", sm);
    }
    {   // an MPC (or any drum machine) leading: its clock, its sound card, and how to set it up
        juce::PopupMenu mp;
        const double b = st.midiClockTempo();
        mp.addItem (40, st.followMidiClock() ? (b > 0 ? "Follow the MPC's clock  (now " + juce::String (b, 1) + " BPM from " + juce::String (st.midiClockSource()) + ")"
                                                      : juce::String ("Follow the MPC's clock  (waiting for clock)"))
                                             : juce::String ("Follow the MPC's clock  (its tempo, play and stop lead)"), true, st.followMidiClock());
        mp.addItem (41, "Use the MPC as the sound card  (its sounds in, Roomtune out through it)");
        mp.addItem (44, "New MPC channels get their own track  (\"MPC ch 5\" when channel 5 starts playing)", true, st.autoMpcChannels());
        mp.addItem (43, "One MIDI channel per track  (MPC channel 1 plays the first instrument track, 2 the second...)");
        mp.addItem (45, "Set Roomtune up for my MPC  (all of the above)");
        mp.addSeparator();
        mp.addItem (42, "How to set up the MPC...");
        m.addSubMenu ("MPC", mp);
    }
    m.addSeparator();
    m.addItem (15, "AutoSampler (sample your VST3s and hardware synths, every preset)...");
    m.addItem (14, "Tutorial (a quick tour of the studio)");
    m.addItem (7, juce::String::fromUTF8 ("\xe2\x98\x95  Support Roomtune"));
    m.addItem (8, "About Roomtune Studio Suite");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (top), [this] (int r) {
        switch (r)
        {
            case 1: newSong(); break;
            case 2: openSong(); break;
            case 3: saveSong (false); break;
            case 4: saveSong (true); break;
            case 5: exportMix(); break;
            case 16: exportStems(); break;
            case 6: audioSettings(); break;
            case 40:
                st.setFollowMidiClock (! st.followMidiClock());
                appSettings().setValue ("followMidiClock", st.followMidiClock());
                appSettings().saveIfNeeded();
                break;
            case 41: useMpcSoundCard(); break;
            case 42: mpcHelp(); break;
            case 44:
                st.setAutoMpcChannels (! st.autoMpcChannels());
                appSettings().setValue ("autoMpcChannels", st.autoMpcChannels());
                appSettings().saveIfNeeded();
                break;
            case 45: setUpForMpc(); break;
            case 43:
            {
                st.giveTracksMidiChannels();
                juce::String list;
                for (int t = 0; t < st.numTracks(); ++t)
                    if (const int c = st.trackMidiChannel (t); c > 0) list << "Channel " << c << ": " << juce::String (st.trackInfo (t).name) << "\n";
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "MIDI channels",
                    list.isEmpty() ? juce::String ("There are no instrument tracks yet: add some first.")
                                   : list + "\nOn the MPC, set each MIDI track's output to the computer port and to the channel above. "
                                            "Change a track's channel by right-clicking its header > MIDI channel.");
                refresh();
                break;
            }
            case 9: chooseLibrary(); break;
            case 10: openMastering(); break;
            case 12: sharePack(); break;
            case 13: showCommunity(); break;
            case 14: startTour(); break;
            case 15:
            {
                const auto dir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
                auto exe = dir.getChildFile ("AutoSampler").getChildFile ("AutoSampler.exe");
                if (exe.existsAsFile()) exe.startAsProcess ("--roomtone");
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "AutoSampler",
                    "AutoSampler comes with the Windows version of Roomtune (in its AutoSampler folder). It samples your VST3 instruments "
                    "(every preset, on its own) and hardware synths, and can add the results here under My Instruments.");
                break;
            }
            case 30: case 31: case 32:
                appSettings().setValue ("stretchDropped", r == 30 ? "ask" : r == 31 ? "always" : "never");
                appSettings().saveIfNeeded();
                break;
            case 11:
            {
                juce::MouseCursor::showWaitCursor();
                auto lines = st.autoMix();
                juce::MouseCursor::hideWaitCursor();
                refresh();
                juce::String text = lines.empty() ? juce::String ("There's nothing to balance yet: add some audio or notes first.")
                                                  : juce::String ("Faders and pans set (Undo puts them back):\n\n");
                for (auto& l : lines) text << l << "\n";
                if (! lines.empty()) text << "\nTracks are recognised by name (drums, bass, vocal...). This is a starting point - trust your ears.";
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Auto-mix", text);
                break;
            }
            case 7: juce::URL (kSupportUrl).launchInDefaultBrowser(); break;
            case 8:
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Roomtune Studio Suite",
                    "Version " ROOMTONE_VERSION "\nA free music studio. Built with JUCE and Tracktion Engine (GPLv3).\n\n"
                    "Roomtune is free. If you'd like to support it: " + juce::String (kSupportUrl));
                break;
            default: break;
        }
    });
}

// ============================================================================ live co-editing

void StudioView::goLive (const juce::String& pid, const juce::String& t)
{
    if (live && live->projectId == pid) return;
    if (st.songTag ("cloudProject") != pid.toStdString())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Open the song first",
            "Open the latest version of \"" + t + "\" (Shared songs > Open latest), then press Go live.");
        return;
    }
    live.reset();
    live = std::make_unique<LiveSession> (st, pid, t);
    live->songChanged = [this] { lastTrackCount = -1; refresh(); };
    live->peopleChanged = [this] {
        if (! live) return;
        top.liveButton.setButtonText (live->people.size() > 1 ? "LIVE " + juce::String (live->people.size()) : "LIVE");
        top.repaint();
    };
    top.liveButton.setButtonText ("LIVE");
    top.liveButton.setVisible (true);
    top.resized();
    if (community) community->setVisible (false);   // back to the song
}

void StudioView::endLive()
{
    live.reset();
    top.liveButton.setVisible (false);
    top.resized();
}

void StudioView::showLiveMenu()
{
    if (! live) return;
    juce::PopupMenu m;
    m.addSectionHeader ("Live: " + live->title);
    m.addItem (-1, live->status, false);
    for (auto& p : live->people) m.addItem (-1, "@" + p, false);
    m.addSeparator();
    m.addItem (1, "Leave the live session");
    m.addItem (2, "Save a version for everyone (Shared songs)...");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&top.liveButton), [this] (int r) {
        if (r == 1) endLive();
        if (r == 2) showCommunity();
    });
}

} // namespace roomtone::ui
