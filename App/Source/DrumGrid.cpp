#include "DrumGrid.h"
#include <cmath>

namespace roomtone::ui {

DrumSteps::DrumSteps (View& v, uint64_t r) : view (v), region (r)
{
    int track = -1;
    for (int t = 0; t < view.st.numTracks() && track < 0; ++t)
        for (auto& g : view.st.regions (t)) if (g.id == region) { track = t; break; }
    if (track >= 0 && view.st.isPadTrack (track))
    {   // a pad track: a row per pad with a sound (pad 1 at the bottom, like the drum rows)
        for (int p = 0; p < 64; ++p)
        {
            const auto s = view.st.pad (track, p);
            if (! s.file.empty())
                rows.insert (rows.begin(), { 36 + p, juce::String::charToString ((juce::juce_wchar) ('A' + p / 16)).toStdString() + std::to_string (p % 16 + 1) + " " + s.name });
        }
        if (rows.empty()) for (int p = 15; p >= 0; --p) rows.push_back ({ 36 + p, "A" + std::to_string (p + 1) });
        return;
    }
    // the General MIDI drum notes Blenda's kits use
    rows = { { 49, "Crash" }, { 51, "Ride" }, { 46, "Open hat" }, { 44, "Pedal hat" }, { 42, "Closed hat" },
             { 47, "High tom" }, { 45, "Mid tom" }, { 43, "Low tom" }, { 39, "Clap" }, { 37, "Side stick" },
             { 38, "Snare" }, { 36, "Kick" } };
}

double DrumSteps::regionBeats() const
{
    for (int t = 0; t < view.st.numTracks(); ++t)
        for (auto& r : view.st.regions (t))
            if (r.id == region)
                return view.st.secondsToBeats (r.start + r.length) - view.st.secondsToBeats (r.start);
    return 4;
}

int DrumSteps::widthNeeded() const { return nameW + (int) std::round (regionBeats() * stepsPerBeat) * stepW + 10; }

int DrumSteps::find (int note, double beat) const
{
    auto notes = view.st.regionNotes (region);
    const double half = 0.5 / stepsPerBeat;
    for (int i = 0; i < (int) notes.size(); ++i)
        if (notes[(size_t) i].pitch == note && std::abs (notes[(size_t) i].startBeat - beat) < half)
            return i;
    return -1;
}

bool DrumSteps::cell (juce::Point<float> p, int& row, int& step) const
{
    row = (int) (p.y / rowH);
    step = (int) ((p.x - nameW) / stepW);
    const int steps = (int) std::round (regionBeats() * stepsPerBeat);
    return p.x >= nameW && row >= 0 && row < (int) drums().size() && step >= 0 && step < steps;
}

void DrumSteps::toggle (int row, int step, int velocity)
{
    const int note = drums()[(size_t) row].note;
    const double beat = (double) step / stepsPerBeat;
    const int i = find (note, beat);
    if (i >= 0 && ! paintOn) view.st.removeNote (region, i);
    else if (i < 0 && paintOn) view.st.addNote (region, { note, beat, 1.0 / stepsPerBeat, velocity });
    if (paintOn && velocity > 0) view.st.playNote (note, velocity), view.st.playNote (note, 0);   // hear it
}

void DrumSteps::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    const int steps = (int) std::round (regionBeats() * stepsPerBeat);
    const int perBar = view.st.timeSigNumerator() * stepsPerBeat;
    auto notes = view.st.regionNotes (region);
    // the playhead's step
    int playStep = -1;
    for (int t = 0; t < view.st.numTracks(); ++t)
        for (auto& r : view.st.regions (t))
            if (r.id == region && view.st.isPlaying())
            {
                const double b = view.st.secondsToBeats (view.st.position()) - view.st.secondsToBeats (r.start);
                if (b >= 0 && b < regionBeats()) playStep = (int) (b * stepsPerBeat);
            }
    for (int row = 0; row < (int) drums().size(); ++row)
    {
        const auto& d = drums()[(size_t) row];
        const float y = (float) (row * rowH);
        g.setColour (row % 2 ? col::panel2 : col::panel2.brighter (0.03f));
        g.fillRect (0.0f, y, (float) nameW - 4, (float) rowH - 2);
        g.setColour (col::text);
        g.setFont (font (12.5f));
        g.drawText (d.name, 10, (int) y, nameW - 14, rowH - 2, juce::Justification::centredLeft);
        for (int s = 0; s < steps; ++s)
        {
            juce::Rectangle<float> c ((float) (nameW + s * stepW) + 2, y + 2, (float) stepW - 4, (float) rowH - 6);
            const bool beatStart = s % stepsPerBeat == 0, barStart = s % perBar == 0;
            g.setColour (s == playStep ? col::text.withAlpha (0.25f) : (s / stepsPerBeat) % 2 ? col::line.withAlpha (0.6f) : col::line);
            g.fillRoundedRectangle (c, 3);
            if (barStart) { g.setColour (col::dim); g.fillRect (c.getX() - 2, y, 1.0f, (float) rowH); }
            (void) beatStart;
            const double beat = (double) s / stepsPerBeat;
            for (auto& n : notes)
                if (n.pitch == d.note && std::abs (n.startBeat - beat) < 0.5 / stepsPerBeat)
                {
                    const float v = n.velocity / 127.0f;
                    g.setColour (col::accent.interpolatedWith (juce::Colour (0xfff2a65a), 1 - v).withAlpha (0.5f + 0.5f * v));
                    g.fillRoundedRectangle (c.reduced (1), 3);
                }
        }
    }
}

void DrumSteps::mouseDown (const juce::MouseEvent& e)
{
    int row, step;
    if (! cell (e.position, row, step)) return;
    view.st.beginEdit();
    const int vel = e.mods.isShiftDown() ? 127 : e.mods.isAltDown() ? 55 : 100;   // Shift: accent, Alt: ghost note
    paintOn = find (drums()[(size_t) row].note, (double) step / stepsPerBeat) < 0;
    painting = true;
    lastRow = row; lastStep = step;
    toggle (row, step, vel);
    repaint();
}

void DrumSteps::mouseDrag (const juce::MouseEvent& e)
{
    int row, step;
    if (! painting || ! cell (e.position, row, step) || (row == lastRow && step == lastStep)) return;
    lastRow = row; lastStep = step;
    toggle (row, step, e.mods.isShiftDown() ? 127 : e.mods.isAltDown() ? 55 : 100);   // drag to paint (or erase) a run
    repaint();
}

void DrumSteps::mouseUp (const juce::MouseEvent&)
{
    painting = false;
    if (view.changed) view.changed();
}

// ============================================================================ DrumPanel

std::vector<Note> DrumPanel::starterBeat (int bars, int per)
{
    std::vector<Note> n;
    for (int bar = 0; bar < bars; ++bar)
        for (int b = 0; b < per; ++b)
        {
            const double at = bar * per + b;
            if (b % 2 == 0) n.push_back ({ 36, at, 0.25, 110 });              // kick on 1 and 3
            else n.push_back ({ 38, at, 0.25, 105 });                         // snare on 2 and 4
            n.push_back ({ 42, at, 0.25, 90 });                                // eighth-note hats
            n.push_back ({ 42, at + 0.5, 0.25, 65 });
        }
    return n;
}

DrumPanel::DrumPanel (View& v, uint64_t r) : region (r), view (v), steps (v, r)
{
    scroller.setViewedComponent (&steps, false);
    scroller.setScrollBarsShown (false, true);
    addAndMakeVisible (scroller);
    title.setFont (font (15, true));
    title.setColour (juce::Label::textColourId, col::accent.brighter (0.2f));
    addAndMakeVisible (title);
    close.onClick = [this] { if (onClose) onClose(); };
    clear.onClick = [this] {
        view.st.beginEdit();
        while (! view.st.regionNotes (region).empty()) view.st.removeNote (region, 0);
        steps.repaint();
        if (view.changed) view.changed();
    };
    resolution.addItem ("16th steps", 4);
    resolution.addItem ("8th steps", 2);
    resolution.addItem ("16th triplets", 6);
    resolution.addItem ("32nd steps", 8);
    resolution.setSelectedId (4, juce::dontSendNotification);   // 16ths, unless the global grid is one of these
    {
        const double g = view.gridBeats;
        const int id = std::abs (g - 0.5) < 1e-6 ? 2 : std::abs (g - 1.0 / 6) < 1e-6 ? 6 : std::abs (g - 0.125) < 1e-6 ? 8 : 4;
        resolution.setSelectedId (id, juce::dontSendNotification);
        steps.stepsPerBeat = id;
    }
    // swing for this track (the off-beat steps play late; same as the track menu's Swing)
    swing.addItem ("Swing off", 50);
    for (int a : { 54, 56, 58, 60, 62, 64, 66, 68, 70, 72, 75 }) swing.addItem ("Swing " + juce::String (a) + "%", a);
    swing.setTooltip ("Swing for this track: the off-beat 16ths (or 8ths with 8th steps) play late. The steps stay where they are.");
    swing.onChange = [this] {
        const int t = trackOfRegion();
        if (t < 0) return;
        view.st.setTrackSwing (t, swing.getSelectedId(), steps.stepsPerBeat == 2 ? 8 : 16);
        if (view.changed) view.changed();
    };
    if (const int t = trackOfRegion(); t >= 0) swing.setSelectedId (view.st.trackSwing (t), juce::dontSendNotification);
    addAndMakeVisible (swing);
    resolution.onChange = [this] { steps.stepsPerBeat = resolution.getSelectedId(); resized(); steps.repaint(); };
    for (auto* c : { (juce::Component*) &close, (juce::Component*) &clear, (juce::Component*) &resolution }) addAndMakeVisible (*c);
    refresh();
}

void DrumPanel::refresh()
{
    juce::String name = "Drums";
    for (int t = 0; t < view.st.numTracks(); ++t)
        for (auto& r : view.st.regions (t))
            if (r.id == region) name = juce::String::fromUTF8 ("Drums  \xc2\xb7  ") + juce::String (view.st.trackInfo (t).name)
                                       + "  -  " + juce::String (view.st.trackSound (t));
    title.setText (name, juce::dontSendNotification);
    steps.repaint();
}

void DrumPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
    g.setColour (col::dim);
    g.setFont (font (11.5f));
    g.drawText ("Click a step to add or remove a hit, drag to paint a run. Shift: accent, Alt: soft (ghost) hit.",
                getLocalBounds().removeFromBottom (18).reduced (10, 0), juce::Justification::centredLeft);
}

int DrumPanel::trackOfRegion() const
{
    for (int t = 0; t < view.st.numTracks(); ++t)
        for (auto& r : view.st.regions (t))
            if (r.id == region) return t;
    return -1;
}

void DrumPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    r.removeFromBottom (16);
    auto head = r.removeFromTop (28);
    close.setBounds (head.removeFromRight (70)); head.removeFromRight (8);
    clear.setBounds (head.removeFromRight (70)); head.removeFromRight (8);
    resolution.setBounds (head.removeFromRight (150)); head.removeFromRight (8);
    swing.setBounds (head.removeFromRight (130)); head.removeFromRight (8);
    title.setBounds (head);
    r.removeFromTop (6);
    scroller.setBounds (r);
    steps.setSize (juce::jmax (r.getWidth(), steps.widthNeeded()), (int) steps.drums().size() * DrumSteps::rowH);
}

} // namespace roomtone::ui
