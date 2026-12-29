#include "PianoRoll.h"
#include <cmath>

namespace roomtone::ui {

static bool isBlack (int p) { const int k = p % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

// ============================================================================ NoteGrid

NoteGrid::NoteGrid (View& v, uint64_t r) : view (v), region (r) { notes = view.st.regionNotes (region); }

double NoteGrid::regionBeats() const
{
    for (int t = 0; t < view.st.numTracks(); ++t)
        for (auto& r : view.st.regions (t))
            if (r.id == region)
                return view.st.secondsToBeats (r.start + r.length) - view.st.secondsToBeats (r.start);
    return 4;
}

int NoteGrid::noteAt (juce::Point<float> p, bool& edge) const
{
    for (int i = (int) notes.size() - 1; i >= 0; --i)
    {
        auto& n = notes[(size_t) i];
        juce::Rectangle<float> r (beatToX (n.startBeat), pitchToY (n.pitch), (float) (n.lengthBeats * pxPerBeat), (float) rowH);
        if (r.contains (p))
        {
            edge = r.getRight() - p.x < 6 && r.getWidth() > 10;
            return i;
        }
    }
    return -1;
}

void NoteGrid::paint (juce::Graphics& g)
{
    notes = view.st.regionNotes (region);
    const float w = (float) getWidth();
    for (int p = lowNote; p <= highNote; ++p)
    {
        g.setColour (isBlack (p) ? col::bg : col::bg.brighter (0.035f));
        g.fillRect (0.0f, pitchToY (p), w, (float) rowH);
        if (p % 12 == 0) { g.setColour (col::line); g.drawHorizontalLine ((int) pitchToY (p) + rowH, 0, w); }
    }
    const double len = regionBeats();
    const int per = juce::jmax (1, view.st.timeSigNumerator());
    for (double b = 0; b <= len + 1e-9; b += grid)
    {
        const bool beat = std::abs (b - std::round (b)) < 1e-6;
        const bool bar = beat && ((int) std::round (b)) % per == 0;
        g.setColour (bar ? col::dim.withAlpha (0.5f) : beat ? col::line.brighter (0.15f) : col::line.withAlpha (0.5f));
        g.drawVerticalLine ((int) beatToX (b), 0, (float) getHeight());
    }
    g.setColour (juce::Colours::black.withAlpha (0.45f));   // past the region's end
    g.fillRect (beatToX (len), 0.0f, w - beatToX (len), (float) getHeight());

    for (int i = 0; i < (int) notes.size(); ++i)
    {
        auto n = (drag != Drag::none && i == selected) ? preview : notes[(size_t) i];
        juce::Rectangle<float> r (beatToX (n.startBeat), pitchToY (n.pitch) + 1, juce::jmax (3.0f, (float) (n.lengthBeats * pxPerBeat) - 1), (float) rowH - 2);
        const float v = n.velocity / 127.0f;
        g.setColour (col::accent.interpolatedWith (juce::Colour (0xfff2a65a), 1 - v).withAlpha (0.55f + 0.45f * v));
        g.fillRoundedRectangle (r, 3);
        g.setColour (i == selected ? juce::Colours::white : col::accent.brighter (0.4f));
        g.drawRoundedRectangle (r, 3, i == selected ? 1.6f : 0.8f);
    }
    // the playhead, when it is inside this region
    for (int t = 0; t < view.st.numTracks(); ++t)
        for (auto& r : view.st.regions (t))
            if (r.id == region)
            {
                const double pb = view.st.secondsToBeats (view.st.position()) - view.st.secondsToBeats (r.start);
                if (pb >= 0 && pb <= len)
                {
                    g.setColour (col::playhead.withAlpha (0.8f));
                    g.drawVerticalLine ((int) beatToX (pb), 0, (float) getHeight());
                }
            }
}

void NoteGrid::mouseMove (const juce::MouseEvent& e)
{
    bool edge = false;
    const int n = noteAt (e.position, edge);
    setMouseCursor (n < 0 ? juce::MouseCursor::CrosshairCursor
                          : edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor);
}

void NoteGrid::mouseDown (const juce::MouseEvent& e)
{
    bool edge = false;
    int n = noteAt (e.position, edge);
    if (e.mods.isPopupMenu())   // right-click a note: delete it
    {
        if (n >= 0) { view.st.removeNote (region, n); selected = -1; if (changed) changed(); }
        return;
    }
    view.st.beginEdit();
    if (n < 0)   // draw a new note
    {
        const double b = juce::jmax (0.0, std::floor (xToBeat (e.position.x) / grid) * grid);
        if (b >= regionBeats()) return;
        n = view.st.addNote (region, { yToPitch (e.position.y), b, juce::jmin (noteLength, regionBeats() - b), 100 });
        notes = view.st.regionNotes (region);
        edge = false;
    }
    selected = n;
    if (n < 0) return;
    original = preview = notes[(size_t) n];
    drag = edge ? Drag::resize : Drag::move;
    grabBeat = xToBeat (e.position.x) - original.startBeat;
    grabPitch = yToPitch (e.position.y) - original.pitch;
    repaint();
}

void NoteGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none) return;
    const bool free = e.mods.isAltDown();   // Alt: off the grid
    if (drag == Drag::move)
    {
        double s = xToBeat (e.position.x) - grabBeat;
        s = free ? s : snap (s);
        preview.startBeat = juce::jlimit (0.0, juce::jmax (0.0, regionBeats() - preview.lengthBeats), s);
        preview.pitch = juce::jlimit (lowNote, highNote, yToPitch (e.position.y) - grabPitch);
    }
    else
    {
        double end = xToBeat (e.position.x);
        end = free ? end : std::round (end / grid) * grid;
        preview.lengthBeats = juce::jmax (free ? 0.05 : grid, end - preview.startBeat);
    }
    repaint();
}

void NoteGrid::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::none) return;
    drag = Drag::none;
    if (preview.startBeat != original.startBeat || preview.pitch != original.pitch || preview.lengthBeats != original.lengthBeats)
    {
        view.st.setNote (region, selected, preview);
        noteLength = preview.lengthBeats;
        // the note may have moved in the sorted order: find it again
        notes = view.st.regionNotes (region);
        for (int i = 0; i < (int) notes.size(); ++i)
            if (notes[(size_t) i].pitch == preview.pitch && std::abs (notes[(size_t) i].startBeat - preview.startBeat) < 1e-9)
                selected = i;
    }
    if (changed) changed();
    repaint();
}

void NoteGrid::mouseDoubleClick (const juce::MouseEvent& e)
{
    bool edge = false;
    const int n = noteAt (e.position, edge);
    if (n >= 0) { view.st.removeNote (region, n); selected = -1; if (changed) changed(); }   // double-click: delete
}

// ============================================================================ Keyboard

void Keyboard::paint (juce::Graphics& g)
{
    for (int p = NoteGrid::lowNote; p <= NoteGrid::highNote; ++p)
    {
        const float y = (float) ((NoteGrid::highNote - p) * NoteGrid::rowH);
        g.setColour (isBlack (p) ? juce::Colour (0xff2a2c34) : juce::Colour (0xffd9dbe3));
        g.fillRect (0.0f, y, (float) getWidth(), (float) NoteGrid::rowH - 1);
        if (p % 12 == 0)
        {
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.setFont (font (10, true));
            g.drawText ("C" + juce::String (p / 12 - 1), 0, (int) y, getWidth() - 4, NoteGrid::rowH, juce::Justification::centredRight);
        }
    }
}

// ============================================================================ VelocityLane

void VelocityLane::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
    auto notes = view.st.regionNotes (region);
    for (int i = 0; i < (int) notes.size(); ++i)
    {
        auto& n = notes[(size_t) i];
        const float x = grid.beatToX (n.startBeat) - scrollX;
        const float hgt = (getHeight() - 6) * n.velocity / 127.0f;
        g.setColour (i == grid.selected ? juce::Colours::white : col::accent);
        g.fillRect (x, getHeight() - hgt, 3.0f, hgt);
        g.fillEllipse (x - 2, getHeight() - hgt - 3, 7, 7);
    }
    g.setColour (col::dim);
    g.setFont (font (10));
    g.drawText ("Velocity", 4, 2, 80, 12, juce::Justification::centredLeft);
}

void VelocityLane::mouseDrag (const juce::MouseEvent& e)
{
    auto notes = view.st.regionNotes (region);
    const int vel = juce::jlimit (1, 127, (int) std::round ((getHeight() - e.position.y) / (getHeight() - 6) * 127));
    for (int i = 0; i < (int) notes.size(); ++i)   // the notes under the mouse (or the selected one) take that velocity
    {
        const float x = grid.beatToX (notes[(size_t) i].startBeat) - scrollX;
        if (std::abs (x - e.position.x) < 5 || (i == grid.selected && e.mods.isShiftDown()))
        {
            if (e.mouseWasDraggedSinceMouseDown() == false) view.st.beginEdit();
            auto n = notes[(size_t) i];
            n.velocity = vel;
            view.st.setNote (region, i, n);
        }
    }
    repaint();
    grid.repaint();
}

// ============================================================================ PianoRoll

PianoRoll::PianoRoll (View& v, uint64_t r) : region (r), view (v), grid (v, r), velocity (v, r, grid)
{
    content.addAndMakeVisible (keys);
    content.addAndMakeVisible (grid);
    scroller.setViewedComponent (&content, false);
    scroller.setScrollBarsShown (true, true);
    scroller.moved = [this] { velocity.scrollX = scroller.getViewPositionX(); velocity.repaint(); };
    addAndMakeVisible (scroller);
    addAndMakeVisible (velocity);
    grid.changed = [this] { velocity.repaint(); if (view.changed) view.changed(); };
    title.setFont (font (15, true));
    title.setColour (juce::Label::textColourId, col::accent.brighter (0.2f));
    addAndMakeVisible (title);
    close.onClick = [this] { if (onClose) onClose(); };
    quantize.setTooltip ("Move every note's start to the nearest grid line");
    quantize.onClick = [this] { view.st.quantizeNotes (region, grid.grid); refresh(); if (view.changed) view.changed(); };
    zoomIn.onClick = [this] { grid.pxPerBeat = juce::jmin (400.0, grid.pxPerBeat * 1.3); resized(); };
    zoomOut.onClick = [this] { grid.pxPerBeat = juce::jmax (12.0, grid.pxPerBeat / 1.3); resized(); };
    for (auto* b : { &close, &quantize, &zoomIn, &zoomOut }) addAndMakeVisible (*b);
    // every division: 1/4 .. 1/64, straight, dotted and triplet
    for (size_t i = 0; i < divisions().size(); ++i) gridBox.addItem (juce::String ("Grid ") + divisions()[i].name, (int) i + 1);
    gridBox.setSelectedId (7, juce::dontSendNotification);   // 1/16, unless the global grid says otherwise
    for (size_t i = 0; i < divisions().size(); ++i)
        if (view.gridBeats > 0 && std::abs (divisions()[i].beats - view.gridBeats) < 1e-6) gridBox.setSelectedId ((int) i + 1, juce::dontSendNotification);
    gridBox.onChange = [this] {
        grid.grid = divisions()[(size_t) gridBox.getSelectedId() - 1].beats;
        grid.repaint();
    };
    addAndMakeVisible (gridBox);
    grid.grid = divisions()[(size_t) gridBox.getSelectedId() - 1].beats;
    refresh();
    // start scrolled to the notes (or middle C)
    auto notes = view.st.regionNotes (region);
    int top = 72;
    for (auto& n : notes) top = juce::jmax (top, n.pitch + 4);
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PianoRoll> (this), top] {
        if (sp) sp->scroller.setViewPosition (0, juce::jmax (0, (int) sp->grid.pitchToY (top))); });
}

void PianoRoll::refresh()
{
    juce::String name = "Piano roll";
    for (int t = 0; t < view.st.numTracks(); ++t)
        for (auto& r : view.st.regions (t))
            if (r.id == region)
                name = juce::String::fromUTF8 ("Piano roll  \xc2\xb7  ") + juce::String (view.st.trackInfo (t).name) + "  -  " + juce::String (r.name);
    title.setText (name, juce::dontSendNotification);
    grid.repaint();
    velocity.repaint();
}

void PianoRoll::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawHorizontalLine (0, 0, (float) getWidth());
    g.setColour (col::dim);
    g.setFont (font (11.5f));
    g.drawText ("Click to draw a note, drag to move, drag its right edge to change its length, right-click or double-click to delete. "
                "Alt: off the grid.", getLocalBounds().removeFromBottom (18).reduced (10, 0), juce::Justification::centredLeft);
}

void PianoRoll::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    r.removeFromBottom (14);
    auto head = r.removeFromTop (28);
    close.setBounds (head.removeFromRight (70)); head.removeFromRight (8);
    quantize.setBounds (head.removeFromRight (86)); head.removeFromRight (8);
    gridBox.setBounds (head.removeFromRight (150)); head.removeFromRight (8);
    zoomIn.setBounds (head.removeFromRight (30)); head.removeFromRight (4);
    zoomOut.setBounds (head.removeFromRight (30)); head.removeFromRight (8);
    title.setBounds (head);
    r.removeFromTop (6);
    auto vel = r.removeFromBottom (64);
    scroller.setBounds (r);
    const int keysW = 56;
    const int gw = juce::jmax (r.getWidth() - keysW - scroller.getScrollBarThickness(), (int) (grid.regionBeats() * grid.pxPerBeat) + 80);
    keys.setBounds (0, 0, keysW, grid.heightNeeded());
    grid.setBounds (keysW, 0, gw, grid.heightNeeded());
    content.setSize (keysW + gw, grid.heightNeeded());
    velocity.setBounds (vel.withTrimmedLeft (keysW));
    velocity.scrollX = scroller.getViewPositionX();
}

} // namespace roomtone::ui
