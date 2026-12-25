#include "LoopBrowser.h"

namespace roomtone::ui {

static const char* kNotes[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

static std::vector<LoopEntry>& cache()
{
    static std::vector<LoopEntry> loops = Studio::loops();
    return loops;
}

const LoopEntry* LoopBrowser::loopFor (const juce::var& d)
{
    auto s = d.toString();
    if (! s.startsWith ("loop:")) return nullptr;
    const int i = s.fromFirstOccurrenceOf ("loop:", false, false).getIntValue();
    return juce::isPositiveAndBelow (i, (int) cache().size()) ? &cache()[(size_t) i] : nullptr;
}

std::string LoopBrowser::effectFor (const juce::var& d)
{
    auto s = d.toString();
    return s.startsWith ("fx:") && fxKind (s.substring (3).toStdString()) ? s.substring (3).toStdString() : std::string();
}

void LoopBrowser::setMode (bool effects)
{
    fxMode = effects;
    loopsTab.setToggleState (! effects, juce::dontSendNotification);
    fxTab.setToggleState (effects, juce::dontSendNotification);
    category.setVisible (! effects);
    looper.setVisible (! effects);
    search.setTextToShowWhenEmpty (effects ? "Search effects" : "Search loops", col::dim);
    hint.setText (effects ? "Drag an effect onto a track (or into its effects chain), or double-click to put it on the selected track. "
                            "In a chain, drag effects up and down to change their order."
                          : "Click to hear (at its own tempo). Drag onto a track, or double-click to add it at the playhead. "
                            "Loops follow the song's tempo and key. Drag a loop's end to repeat it.", juce::dontSendNotification);
    list.setRowHeight (effects ? 34 : 40);
    if (effects) { playing = -1; preview (nullptr); }
    filter();
    resized();
}

LoopBrowser::LoopBrowser (View& v) : view (v), all (cache())
{
    for (auto* b : { &loopsTab, &fxTab })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, col::accent);
        addAndMakeVisible (*b);
    }
    loopsTab.onClick = [this] { setMode (false); };
    fxTab.onClick = [this] { setMode (true); };
    loopsTab.setToggleState (true, juce::dontSendNotification);
    looper.setTooltip ("Mix drums, bass, chords and melodies live and swap them as the song loops");
    looper.onClick = [this] { if (openLooper) openLooper(); };
    addAndMakeVisible (looper);
    formats.registerBasicFormats();
    player.setSource (&transport);
    view.st.audioDevices().addAudioCallback (&player);
    category.addItem ("All loops", 1);
    std::vector<std::string> cats;
    for (auto& l : all) if (std::find (cats.begin(), cats.end(), l.category) == cats.end()) cats.push_back (l.category);
    for (size_t i = 0; i < cats.size(); ++i) category.addItem (cats[i], (int) i + 2);
    category.setSelectedId (1, juce::dontSendNotification);
    category.onChange = [this] { filter(); };
    addAndMakeVisible (category);
    search.setTextToShowWhenEmpty ("Search loops", col::dim);
    search.onTextChange = [this] { filter(); };
    addAndMakeVisible (search);
    list.setRowHeight (40);
    list.setColour (juce::ListBox::backgroundColourId, col::panel);
    addAndMakeVisible (list);
    hint.setText ("Click to hear (at its own tempo). Drag onto a track, or double-click to add it at the playhead. "
                  "Loops follow the song's tempo and key. Drag a loop's end to repeat it.", juce::dontSendNotification);
    hint.setFont (font (11));
    hint.setColour (juce::Label::textColourId, col::dim);
    hint.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (hint);
    filter();
}

LoopBrowser::~LoopBrowser()
{
    transport.stop();
    transport.setSource (nullptr);
    view.st.audioDevices().removeAudioCallback (&player);
    player.setSource (nullptr);
}

void LoopBrowser::filter()
{
    shownFx.clear();
    {
        const auto q = search.getText().trim();
        const auto& kinds = fxKinds();
        for (auto* g : { "Vocal", "Mix", "Mastering", "Dynamics", "Tone", "Character", "Space", "Modulation" })
            for (int i = 0; i < (int) kinds.size(); ++i)
                if (kinds[(size_t) i].group == g && (q.isEmpty() || juce::String (kinds[(size_t) i].name).containsIgnoreCase (q)
                                                     || juce::String (g).containsIgnoreCase (q)))
                    shownFx.push_back (i);
    }
    shown.clear();
    const auto cat = category.getSelectedId() > 1 ? category.getText().toStdString() : std::string();
    const auto q = search.getText().trim();
    for (int i = 0; i < (int) all.size(); ++i)
        if ((cat.empty() || all[(size_t) i].category == cat) && (q.isEmpty() || juce::String (all[(size_t) i].name).containsIgnoreCase (q)))
            shown.push_back (i);
    list.updateContent();
    list.repaint();
}

void LoopBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (fxMode)
    {
        if (! juce::isPositiveAndBelow (row, (int) shownFx.size())) return;
        const auto& k = fxKinds()[(size_t) shownFx[(size_t) row]];
        const bool first = row == 0 || fxKinds()[(size_t) shownFx[(size_t) row - 1]].group != k.group;
        g.setColour (selected ? col::accent.withAlpha (0.35f) : (row % 2 ? col::panel : col::panel2));
        g.fillRect (0, 0, w, h - 1);
        g.setColour (col::accent.withAlpha (0.8f));
        g.fillRoundedRectangle (8.0f, 9.0f, 4.0f, (float) h - 18, 2);
        g.setColour (col::text);
        g.setFont (font (13, true));
        g.drawText (k.name, 20, 0, w - 110, h, juce::Justification::centredLeft, true);
        g.setColour (first ? col::accent.brighter (0.3f) : col::dim);
        g.setFont (font (11));
        g.drawText (k.group, w - 96, 0, 88, h, juce::Justification::centredRight, true);
        return;
    }
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& l = all[(size_t) shown[(size_t) row]];
    g.setColour (selected ? col::accent.withAlpha (0.35f) : (row % 2 ? col::panel : col::panel2));
    g.fillRect (0, 0, w, h - 1);
    g.setColour (col::text);
    g.setFont (font (13, shown[(size_t) row] == playing));
    g.drawText ((shown[(size_t) row] == playing ? juce::String::fromUTF8 ("\xe2\x96\xb6  ") : juce::String()) + juce::String (l.name), 10, 3, w - 14, 18,
                juce::Justification::centredLeft, true);
    g.setColour (col::dim);
    g.setFont (font (11));
    juce::String info = juce::String (l.category) + "  -  " + juce::String ((int) l.bpm) + " bpm  -  " + juce::String ((int) (l.beats / 4)) + " bars";
    if (l.root >= 0) info << "  -  " << kNotes[l.root] << (l.minor ? " minor" : " major");
    g.drawText (info, 10, 21, w - 14, 15, juce::Justification::centredLeft, true);
}

void LoopBrowser::preview (const LoopEntry* l)
{
    transport.stop();
    transport.setSource (nullptr);
    source.reset();
    if (! l) { playing = -1; list.repaint(); return; }
    if (auto* r = formats.createReaderFor (juce::File (l->path)))
    {
        source = std::make_unique<juce::AudioFormatReaderSource> (r, true);
        source->setLooping (true);
        transport.setSource (source.get(), 0, nullptr, r->sampleRate);
        transport.start();
    }
    list.repaint();
}

void LoopBrowser::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (fxMode) return;
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const int i = shown[(size_t) row];
    if (playing == i) { playing = -1; preview (nullptr); return; }   // click again: stop
    playing = i;
    preview (&all[(size_t) i]);
}

void LoopBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (fxMode)
    {
        if (juce::isPositiveAndBelow (row, (int) shownFx.size()) && addEffect) addEffect (fxKinds()[(size_t) shownFx[(size_t) row]].id);
        return;
    }
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    playing = -1;
    preview (nullptr);
    if (addAtPlayhead) addAtPlayhead (all[(size_t) shown[(size_t) row]]);
}

juce::var LoopBrowser::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    if (fxMode)
        return rows.isEmpty() || ! juce::isPositiveAndBelow (rows[0], (int) shownFx.size()) ? juce::var()
             : juce::var (juce::String ("fx:") + fxKinds()[(size_t) shownFx[(size_t) rows[0]]].id);
    if (rows.isEmpty() || ! juce::isPositiveAndBelow (rows[0], (int) shown.size())) return {};
    playing = -1;
    preview (nullptr);
    return "loop:" + juce::String (shown[(size_t) rows[0]]);
}

void LoopBrowser::paint (juce::Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::line);
    g.drawVerticalLine (0, 0, (float) getHeight());
    g.setColour (col::accent.brighter (0.2f));
    g.setFont (font (15, true));

}

void LoopBrowser::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto tabs = r.removeFromTop (26);
    looper.setBounds (tabs.removeFromRight (74));
    tabs.removeFromRight (8);
    loopsTab.setBounds (tabs.removeFromLeft (juce::jmin (90, tabs.getWidth() / 2)));
    fxTab.setBounds (tabs.removeFromLeft (juce::jmin (90, tabs.getWidth())));
    r.removeFromTop (6);
    if (! fxMode) { category.setBounds (r.removeFromTop (28)); r.removeFromTop (6); }
    search.setBounds (r.removeFromTop (28));
    r.removeFromTop (6);
    hint.setBounds (r.removeFromBottom (64));
    list.setBounds (r);
}

} // namespace roomtone::ui
