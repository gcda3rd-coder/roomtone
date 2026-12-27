#include "LooperPanel.h"

namespace roomtone::ui {

const char* const LooperPanel::columns[4] = { "Drums", "Bass", "Chords", "Arps & Melodies" };

static juce::Colour columnColour (int c)
{
    static const uint32_t cs[] = { 0xffe0705a, 0xff5aa0e0, 0xff8f7bea, 0xff4fc3a1 };
    return juce::Colour (cs[c & 3]);
}

LooperPanel::LooperPanel (View& v) : view (v)
{
    all = Studio::loops();
    for (int c = 0; c < 4; ++c)
    {
        auto& col = cols[c];
        for (int i = 0; i < (int) all.size(); ++i)
            if (all[(size_t) i].category == columns[c])
                col.content.addAndMakeVisible (col.cells.add (new Cell (*this, c, i)));
        col.view.setViewedComponent (&col.content, false);
        col.view.setScrollBarsShown (true, false);
        col.view.setScrollBarThickness (6);
        addAndMakeVisible (col.view);
        col.stop.onClick = [this, c] { choose (c, -1); };
        addAndMakeVisible (col.stop);
    }
    play.onClick = [this] {
        if (view.st.isPlaying()) view.st.stop();
        else { auto r = range(); view.st.setPosition (r.getStart()); view.st.play(); }
        if (view.changed) view.changed();
    };
    addAndMakeVisible (play);
    close.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (close);
    for (int b : { 1, 2, 4, 8 }) bars.addItem (juce::String (b) + (b == 1 ? " bar" : " bars"), b);
    bars.setSelectedId (4, juce::dontSendNotification);
    bars.onChange = [this] {
        // new length: the loop range and every looper loop follow
        const double per = view.st.timeSigNumerator(), s = view.st.looping() ? view.st.loopStart() : 0;
        view.st.setLoop (true, s, s + view.st.beatsToSeconds (view.st.secondsToBeats (s) + per * bars.getSelectedId()) - view.st.beatsToSeconds (view.st.secondsToBeats (s)) );
        for (int c = 0; c < 4; ++c) if (active[c] >= 0) choose (c, active[c]);
        if (view.changed) view.changed();
    };
    addAndMakeVisible (bars);
    refresh();
    startTimerHz (8);
}

juce::Range<double> LooperPanel::range()
{
    if (! view.st.looping() || view.st.loopEnd() <= view.st.loopStart() + 0.01)
    {
        const double per = view.st.timeSigNumerator();
        view.st.setLoop (true, 0, view.st.beatsToSeconds (per * bars.getSelectedId()));
    }
    return { view.st.loopStart(), view.st.loopEnd() };
}

int LooperPanel::columnTrack (int c, bool create)
{
    const std::string name = std::string ("Looper: ") + columns[c];
    for (int t = 0; t < view.st.numTracks(); ++t)
        if (view.st.trackInfo (t).name == name) return t;
    if (! create) return -1;
    const int t = view.st.addAudioTrack (name);
    if (t >= 0) view.st.setTrackColour (t, columnColour (c).getARGB());
    return t;
}

void LooperPanel::choose (int c, int loop)
{
    const auto r = range();
    const int t = columnTrack (c, loop >= 0);
    if (t < 0) { active[c] = -1; refresh(); return; }
    view.st.beginEdit();
    for (auto& g : view.st.regions (t))   // clear what's in the loop range on this track
        if (g.start < r.getEnd() - 1e-6 && g.start + g.length > r.getStart() + 1e-6) view.st.deleteRegion (g.id);
    if (loop >= 0 && view.st.addLoop (t, all[(size_t) loop], r.getStart()))
        for (auto& g : view.st.regions (t))
            if (std::abs (g.start - r.getStart()) < 1e-6) view.st.trimRegion (g.id, r.getStart(), r.getLength());   // repeats to fill
    active[c] = loop;
    if (loop >= 0 && ! view.st.isPlaying()) { view.st.setPosition (r.getStart()); view.st.play(); }
    if (view.changed) view.changed();
    refresh();
}

void LooperPanel::refresh()
{
    // what's playing in each column comes from the song itself (undo, or edits on the timeline, show here)
    const auto r = juce::Range<double> (view.st.loopStart(), view.st.loopEnd());
    for (int c = 0; c < 4; ++c)
    {
        active[c] = -1;
        const int t = columnTrack (c, false);
        if (t >= 0)
            for (auto& g : view.st.regions (t))
                if (g.start < r.getEnd() - 1e-6 && g.start + g.length > r.getStart() + 1e-6)
                    for (int i = 0; i < (int) all.size(); ++i)
                        if (all[(size_t) i].path == g.file) active[c] = i;
        for (auto* cell : cols[c].cells) cell->repaint();
    }
    play.setButtonText (view.st.isPlaying() ? "Stop" : "Play");
}

void LooperPanel::timerCallback()
{
    play.setButtonText (view.st.isPlaying() ? "Stop" : "Play");
    repaint (0, 0, getWidth(), 44);
    if (view.st.isPlaying())
        for (int c = 0; c < 4; ++c)
            for (auto* cell : cols[c].cells) if (cell->loop == active[c]) cell->repaint();
}

void LooperPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
    g.setColour (col::accent.brighter (0.2f));
    g.setFont (font (15, true));
    g.drawText ("Looper", 10, 8, 80, 24, juce::Justification::centredLeft);
    g.setColour (col::dim);
    g.setFont (font (11.5f));
    g.drawText ("Click a loop to swap it in. It plays in time and stays in your song.", 96, 8, 420, 24, juce::Justification::centredLeft);
    // where we are in the loop range
    const double s = view.st.loopStart(), e = view.st.loopEnd(), p = view.st.position();
    if (view.st.isPlaying() && e > s)
    {
        auto bar = juce::Rectangle<float> (10, 38, (float) getWidth() - 20, 3);
        g.setColour (col::panel2);
        g.fillRect (bar);
        g.setColour (col::accent);
        g.fillRect (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, (p - s) / (e - s))));
    }
    for (int c = 0; c < 4; ++c)
    {
        auto b = cols[c].view.getBounds().withHeight (20).translated (0, -24);
        g.setColour (columnColour (c));
        g.setFont (font (13, true));
        g.drawText (columns[c], b, juce::Justification::centredLeft);
    }
}

void LooperPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto head = r.removeFromTop (26);
    close.setBounds (head.removeFromRight (70)); head.removeFromRight (8);
    bars.setBounds (head.removeFromRight (90)); head.removeFromRight (8);
    play.setBounds (head.removeFromRight (70));
    r.removeFromTop (34);
    const int w = (r.getWidth() - 30) / 4;
    for (int c = 0; c < 4; ++c)
    {
        auto cr = r.removeFromLeft (w);
        r.removeFromLeft (10);
        auto top = cr.withHeight (20).translated (0, -24);
        cols[c].stop.setBounds (top.removeFromRight (40));
        cols[c].view.setBounds (cr);
        const int cw = cr.getWidth() - 8, ch = 30;
        for (int i = 0; i < cols[c].cells.size(); ++i) cols[c].cells[i]->setBounds (0, i * (ch + 4), cw, ch);
        cols[c].content.setSize (cw, juce::jmax (1, cols[c].cells.size() * (ch + 4)));
    }
}

void LooperPanel::Cell::paint (juce::Graphics& g)
{
    const bool on = owner.active[column] == loop;
    auto b = getLocalBounds().toFloat();
    const auto c = columnColour (column);
    g.setColour (on ? c : col::panel2);
    g.fillRoundedRectangle (b, 5);
    if (on && owner.view.st.isPlaying())
    {
        const double s = owner.view.st.loopStart(), e = owner.view.st.loopEnd(), p = owner.view.st.position();
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.fillRoundedRectangle (b.withWidth (b.getWidth() * (float) juce::jlimit (0.0, 1.0, e > s ? (p - s) / (e - s) : 0.0)), 5);
    }
    const auto& l = owner.all[(size_t) loop];
    g.setColour (on ? juce::Colours::white : col::text);
    g.setFont (font (12, on));
    g.drawText (l.name, b.reduced (8, 0), juce::Justification::centredLeft, true);
    g.setColour (on ? juce::Colours::white.withAlpha (0.8f) : col::dim);
    g.setFont (font (10.5f));
    g.drawText (juce::String ((int) std::round (l.bpm)), b.reduced (8, 0), juce::Justification::centredRight);
}

void LooperPanel::Cell::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || isLongPress (e))
    {
        // make sounds out of a loop: its hits as one-shots on pads, one hit played across the keys, or slices on the keys
        const auto l = owner.all[(size_t) loop];
        juce::PopupMenu m;
        m.addSectionHeader (l.name);
        m.addItem (1, "Chop into one-shots on pads (each hit on its own pad)");
        m.addItem (2, l.root < 0 ? "Make an instrument from its first hit (plays across the keys)"
                                 : "Make an instrument from its first note (plays across the keys)");
        m.addItem (3, "Slice it across the keys (each hit on its own key)");
        auto& v = owner.view;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [&v, l] (int r) {
            if (r == 1 && v.chopToNewPads) v.chopToNewPads (l.path, l.name);
            if ((r == 2 || r == 3) && v.makeInstrument) v.makeInstrument (l.path, l.name, r == 2 ? 0 : 1);
        });
        return;
    }
    if (! e.mouseWasClicked()) return;
    owner.choose (column, owner.active[column] == loop ? -1 : loop);
}

} // namespace roomtone::ui
