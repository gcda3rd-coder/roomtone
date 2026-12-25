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

LoopBrowser::LoopBrowser (View& v) : view (v), all (cache())
{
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
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const int i = shown[(size_t) row];
    if (playing == i) { playing = -1; preview (nullptr); return; }   // click again: stop
    playing = i;
    preview (&all[(size_t) i]);
}

void LoopBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    playing = -1;
    preview (nullptr);
    if (addAtPlayhead) addAtPlayhead (all[(size_t) shown[(size_t) row]]);
}

juce::var LoopBrowser::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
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
    g.drawText ("Loops", 12, 8, 200, 22, juce::Justification::centredLeft);
}

void LoopBrowser::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    looper.setBounds (r.removeFromTop (24).removeFromRight (80));
    r.removeFromTop (4);
    category.setBounds (r.removeFromTop (28));
    r.removeFromTop (6);
    search.setBounds (r.removeFromTop (28));
    r.removeFromTop (6);
    hint.setBounds (r.removeFromBottom (64));
    list.setBounds (r);
}

} // namespace roomtone::ui
