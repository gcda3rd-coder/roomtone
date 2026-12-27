#include "LoopBrowser.h"
#include <map>

namespace roomtone::ui {

static const char* kNotes[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

static std::vector<LoopEntry>& cache()
{
    static std::vector<LoopEntry> loops = Studio::loops();
    return loops;
}

static void reloadCache()   // transitions may have been unpacked since
{
    auto now = Studio::loops();
    if (now.size() != cache().size()) cache() = now;
}

static const juce::String kStar = juce::String::fromUTF8 ("\xe2\x98\x85"), kNoStar = juce::String::fromUTF8 ("\xe2\x98\x86");

const LoopEntry* LoopBrowser::loopFor (const juce::var& d)
{
    auto s = d.toString();
    if (! s.startsWith ("loop:")) return nullptr;
    const int i = s.fromFirstOccurrenceOf ("loop:", false, false).getIntValue();
    return juce::isPositiveAndBelow (i, (int) cache().size()) ? &cache()[(size_t) i] : nullptr;
}

std::string LoopBrowser::soundFor (const juce::var& d)
{
    auto s = d.toString();
    return s.startsWith ("snd:") ? s.substring (4).toStdString() : std::string();
}

// stock sounds by pack (Roomtone's, yours), then your plug-in instruments by their maker
void LoopBrowser::fillInstruments()
{
    insAll.clear();
    std::map<juce::String, std::vector<InsRow>> packs, makers;
    for (auto& snd : Studio::sounds())
        packs[snd.pack.empty() ? juce::String ("Roomtone") : juce::String (snd.pack)].push_back ({ false, snd.name, snd.category, snd.path });
    for (auto& u : Studio::userPlugins())
        if (u.instrument) makers[juce::String (u.maker).isEmpty() ? juce::String ("Other") : juce::String (u.maker)].push_back ({ false, u.name, u.format, "vsti:" + u.id });
    category.clear (juce::dontSendNotification);
    category.addItem ("All instruments", 1);
    int id = 2;
    auto addGroup = [&] (const juce::String& head, std::vector<InsRow>& rows) {
        std::stable_sort (rows.begin(), rows.end(), [] (const InsRow& a, const InsRow& b) { return a.sub != b.sub ? a.sub < b.sub : a.title < b.title; });
        insAll.push_back ({ true, head, {}, {} });
        for (auto& r : rows) insAll.push_back (r);
        category.addItem (head, id++);
    };
    for (auto* first : { "Roomtone Instruments", "My Instruments" })
        if (auto it = packs.find (first); it != packs.end()) addGroup (it->first, it->second);
    for (auto& [k, v] : packs) if (k != "Roomtone Instruments" && k != "My Instruments") addGroup (k, v);
    for (auto& [k, v] : makers) addGroup (k + "  (your plug-ins)", v);
    if (makers.empty()) insAll.push_back ({ true, "Your plug-ins", "Find them: Effects tab > \"Find your plug-ins\"", {} });
    if (openSections.empty() && ! insAll.empty()) openSections.insert (insAll.front().title);
    category.setSelectedId (1, juce::dontSendNotification);
}

std::string LoopBrowser::effectFor (const juce::var& d)
{
    auto s = d.toString();
    if (s.startsWith ("fx:plugin:")) return s.substring (3).toStdString();   // one of your plug-ins
    return s.startsWith ("fx:") && fxKind (s.substring (3).toStdString()) && s != "fx:plugin" ? s.substring (3).toStdString() : std::string();
}

void LoopBrowser::fillCategories()
{
    category.clear (juce::dontSendNotification);
    category.addItem (trMode ? "All transitions" : "All loops", 1);
    std::vector<std::string> cats;
    for (auto& l : all)
        if (l.transition == trMode && std::find (cats.begin(), cats.end(), l.category) == cats.end()) cats.push_back (l.category);
    for (size_t i = 0; i < cats.size(); ++i) category.addItem (cats[i], (int) i + 2);
    category.setSelectedId (1, juce::dontSendNotification);
}

void LoopBrowser::setMode (bool effects, bool transitions)
{
    fxMode = effects;
    trMode = transitions && ! effects;
    insMode = ! effects && ! transitions;
    loopsTab.setToggleState (insMode, juce::dontSendNotification);
    trTab.setToggleState (trMode, juce::dontSendNotification);
    fxTab.setToggleState (effects, juce::dontSendNotification);
    category.setVisible (! effects);
    favOnly.setVisible (! effects);
    looper.setVisible (false);   // the loops have made way for instruments
    if (insMode) fillInstruments(); else fillCategories();
    search.setTextToShowWhenEmpty (effects ? "Search effects" : trMode ? "Search transitions" : "Search instruments", col::dim);
    search.repaint();
    hint.setText (effects ? "Drag an effect onto a track (or into its effects chain), or double-click to put it on the selected track. "
                            "In a chain, drag effects up and down to change their order."
                  : insMode ? "Drag an instrument onto a track to swap its sound (or onto empty space for a new track), or double-click "
                              "to put it on the selected track. Roomtone's sounds and yours first, then your plug-ins by maker. Star your favourites."
                  : trMode ? "Click to hear. Drag onto a track, or double-click: risers and builds are placed to end on the next bar "
                             "after the playhead (right on the drop); impacts start at the playhead. Risers follow the song's tempo. "
                             "Click the star to keep one in your favourites."
                          : "Click to hear (at its own tempo). Drag onto a track, or double-click to add it at the playhead. "
                            "Loops follow the song's tempo and key. Drag a loop's end to repeat it. Click the star to keep one in your favourites.",
                  juce::dontSendNotification);
    list.setRowHeight (effects ? 34 : 40);
    if (effects) { playing = -1; preview (nullptr); }
    filter();
    resized();
}

LoopBrowser::LoopBrowser (View& v) : view (v), all ((reloadCache(), cache()))
{
    for (auto* b : { &loopsTab, &trTab, &fxTab })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, col::accent);
        addAndMakeVisible (*b);
    }
    loopsTab.onClick = [this] { setMode (false); };
    trTab.onClick = [this] { setMode (false, true); };
    fxTab.onClick = [this] { setMode (true); };
    favOnly.setButtonText (kStar + " Favourites");
    favOnly.setClickingTogglesState (true);
    favOnly.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xfff2a65a));
    favOnly.setTooltip ("Show only the ones you starred");
    favOnly.onClick = [this] { filter(); };
    addAndMakeVisible (favOnly);
    loopsTab.setToggleState (true, juce::dontSendNotification);
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<LoopBrowser> (this)] { if (sp) sp->setMode (false, false); });
    looper.setTooltip ("Mix drums, bass, chords and melodies live and swap them as the song loops");
    looper.onClick = [this] { if (openLooper) openLooper(); };
    addAndMakeVisible (looper);
    formats.registerBasicFormats();
    player.setSource (&transport);
    view.st.audioDevices().addAudioCallback (&player);
    fillCategories();
    category.onChange = [this] { filter(); };
    loopsTab.setButtonText ("Instruments");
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
        userFx.clear();
        for (auto& u : Studio::userPlugins())
            if (! u.instrument) userFx.push_back (u);   // instruments go in Blenda's slots
        for (int i = 0; i < (int) userFx.size(); ++i)
            if (q.isEmpty() || juce::String (userFx[(size_t) i].name).containsIgnoreCase (q) || juce::String (userFx[(size_t) i].maker).containsIgnoreCase (q))
                shownFx.push_back (-1 - i);
        if (q.isEmpty() || juce::String ("scan plugins vst3 auv3").containsIgnoreCase (q)) shownFx.push_back (kScanRow);
    }
    shownIns.clear();
    if (insMode)
    {
        const auto q = search.getText().trim();
        const auto sect = category.getSelectedId() > 1 ? category.getText() : juce::String();
        juce::String cur;
        for (auto& r : insAll)
        {
            if (r.header) { cur = r.title; if (sect.isEmpty() || sect == cur) shownIns.push_back (r); continue; }
            if (sect.isNotEmpty() && sect != cur) continue;
            if (q.isEmpty() && ! favOnly.getToggleState() && sect.isEmpty() && ! openSections.count (cur)) continue;   // a closed section
            if (q.isNotEmpty() && ! r.title.containsIgnoreCase (q) && ! r.sub.containsIgnoreCase (q) && ! cur.containsIgnoreCase (q)) continue;
            if (favOnly.getToggleState() && ! isFavorite (r.what)) continue;
            shownIns.push_back (r);
        }
        list.updateContent();
        list.repaint();
        return;
    }
    shown.clear();
    const auto cat = category.getSelectedId() > 1 ? category.getText().toStdString() : std::string();
    const auto q = search.getText().trim();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& l = all[(size_t) i];
        if (l.transition == trMode && (cat.empty() || l.category == cat) && (q.isEmpty() || juce::String (l.name).containsIgnoreCase (q))
            && (! favOnly.getToggleState() || isFavorite (l.path)))
            shown.push_back (i);
    }
    list.updateContent();
    list.repaint();
}

void LoopBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (fxMode)
    {
        if (! juce::isPositiveAndBelow (row, (int) shownFx.size())) return;
        const int code = shownFx[(size_t) row];
        if (code < 0)
        {
            g.setColour (selected ? col::accent.withAlpha (0.35f) : (row % 2 ? col::panel : col::panel2));
            g.fillRect (0, 0, w, h - 1);
            g.setColour (juce::Colour (0xff5ab4f2));
            g.fillRoundedRectangle (8.0f, 9.0f, 4.0f, (float) h - 18, 2);
            g.setFont (font (13, true));
            if (code == kScanRow)
            {
                g.setColour (col::accent.brighter (0.3f));
                g.drawText (Studio::scanningUserPlugins() ? juce::String (Studio::userPluginScanStatus())
                            : juce::String (userFx.empty() ? "Find your plug-ins (VST3 / AUv3): double-click to scan" : "Scan again for new plug-ins"),
                            20, 0, w - 28, h, juce::Justification::centredLeft, true);
                return;
            }
            const auto& u = userFx[(size_t) (-1 - code)];
            g.setColour (col::text);
            g.drawText (u.name, 20, 0, w - 130, h, juce::Justification::centredLeft, true);
            g.setColour (col::dim);
            g.setFont (font (11));
            g.drawText (juce::String (u.maker) + " - " + juce::String (u.format), w - 126, 0, 118, h, juce::Justification::centredRight, true);
            return;
        }
        const auto& k = fxKinds()[(size_t) code];
        const bool first = row == 0 || shownFx[(size_t) row - 1] < 0 || fxKinds()[(size_t) shownFx[(size_t) row - 1]].group != k.group;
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
    if (insMode)
    {
        if (! juce::isPositiveAndBelow (row, (int) shownIns.size())) return;
        const auto& r = shownIns[(size_t) row];
        if (r.header)
        {
            const bool open = openSections.count (r.title) || search.getText().trim().isNotEmpty() || favOnly.getToggleState() || category.getSelectedId() > 1;
            g.setColour (selected ? col::accent.withAlpha (0.25f) : col::panel2.brighter (0.04f));
            g.fillRoundedRectangle (2.0f, 2.0f, (float) w - 4, (float) h - 4, 6.0f);
            g.setColour (col::accent.brighter (0.3f));
            g.setFont (font (13.5f, true));
            g.drawText (juce::String::fromUTF8 (open ? "\xe2\x96\xbe  " : "\xe2\x96\xb8  ") + r.title, 10, 0, w - 14, h, juce::Justification::centredLeft, true);
            if (r.sub.isNotEmpty()) { g.setColour (col::dim); g.setFont (font (11)); g.drawText (r.sub, 10, h - 16, w - 14, 14, juce::Justification::centredLeft, true); }
            return;
        }
        g.setColour (selected ? col::accent.withAlpha (0.35f) : (row % 2 ? col::panel : col::panel2));
        g.fillRect (0, 0, w, h - 1);
        g.setColour (col::text);
        g.setFont (font (13, true));
        g.drawText (r.title, 10, 3, w - 44, 18, juce::Justification::centredLeft, true);
        g.setColour (col::dim);
        g.setFont (font (11));
        g.drawText (r.sub, 10, 21, w - 44, 15, juce::Justification::centredLeft, true);
        const bool fav = isFavorite (r.what);
        g.setColour (fav ? juce::Colour (0xfff2a65a) : col::dim.withAlpha (0.6f));
        g.setFont (font (18));
        g.drawText (fav ? kStar : kNoStar, w - 34, 0, 28, h, juce::Justification::centred);
        return;
    }
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& l = all[(size_t) shown[(size_t) row]];
    g.setColour (selected ? col::accent.withAlpha (0.35f) : (row % 2 ? col::panel : col::panel2));
    g.fillRect (0, 0, w, h - 1);
    g.setColour (col::text);
    g.setFont (font (13, shown[(size_t) row] == playing));
    g.drawText ((shown[(size_t) row] == playing ? juce::String::fromUTF8 ("\xe2\x96\xb6  ") : juce::String()) + juce::String (l.name), 10, 3, w - 44, 18,
                juce::Justification::centredLeft, true);
    const bool fav = isFavorite (l.path);
    g.setColour (fav ? juce::Colour (0xfff2a65a) : col::dim.withAlpha (0.6f));
    g.setFont (font (18));
    g.drawText (fav ? kStar : kNoStar, w - 34, 0, 28, h, juce::Justification::centred);
    g.setColour (col::dim);
    g.setFont (font (11));
    juce::String info = juce::String (l.category) + "  -  ";
    if (l.oneShot) info << juce::String (l.seconds, 1) << " s  -  one-shot";
    else info << (int) l.bpm << " bpm  -  " << juce::String (l.beats / 4, l.beats < 4 ? 1 : 0) << (l.beats == 4 ? " bar" : " bars");
    if (l.endsOnDrop) info << "  -  ends on the drop";
    if (l.root >= 0) info << "  -  " << kNotes[l.root] << (l.minor ? " minor" : " major");
    g.drawText (info, 10, 21, w - 44, 15, juce::Justification::centredLeft, true);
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
        source->setLooping (! l->transition);
        transport.setSource (source.get(), 0, nullptr, r->sampleRate);
        transport.start();
    }
    list.repaint();
}

void LoopBrowser::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    listBoxItemClicked (row, e, e.x > list.getVisibleRowWidth() - 38);
}

void LoopBrowser::listBoxItemClicked (int row, const juce::MouseEvent&, bool onStar)
{
    if (fxMode) return;
    if (insMode)
    {
        if (juce::isPositiveAndBelow (row, (int) shownIns.size()) && shownIns[(size_t) row].header)   // open / close the section
        {
            const auto t = shownIns[(size_t) row].title;
            if (openSections.count (t)) openSections.erase (t); else openSections.insert (t);
            filter();
            return;
        }
        if (onStar && juce::isPositiveAndBelow (row, (int) shownIns.size()) && ! shownIns[(size_t) row].header)
        {
            toggleFavorite (shownIns[(size_t) row].what);
            if (favOnly.getToggleState()) filter();
            list.repaint();
        }
        return;
    }
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
    const int i = shown[(size_t) row];
    if (onStar) { toggleFavorite (all[(size_t) i].path); if (favOnly.getToggleState()) filter(); list.repaint(); return; }
    if (playing == i) { playing = -1; preview (nullptr); return; }   // click again: stop
    playing = i;
    preview (&all[(size_t) i]);
}

void LoopBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (fxMode)
    {
        if (! juce::isPositiveAndBelow (row, (int) shownFx.size())) return;
        const int code = shownFx[(size_t) row];
        if (code == kScanRow) { scanPlugins(); return; }
        if (addEffect) addEffect (code < 0 ? "plugin:" + userFx[(size_t) (-1 - code)].id : fxKinds()[(size_t) code].id);
        return;
    }
    if (insMode)
    {
        if (juce::isPositiveAndBelow (row, (int) shownIns.size()) && ! shownIns[(size_t) row].header && addSound)
            addSound (shownIns[(size_t) row].what);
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
    {
        if (rows.isEmpty() || ! juce::isPositiveAndBelow (rows[0], (int) shownFx.size())) return {};
        const int code = shownFx[(size_t) rows[0]];
        if (code == kScanRow) return {};
        return juce::var (juce::String ("fx:") + (code < 0 ? juce::String ("plugin:") + juce::String (userFx[(size_t) (-1 - code)].id)
                                                           : juce::String (fxKinds()[(size_t) code].id)));
    }
    if (insMode)
    {
        if (rows.isEmpty() || ! juce::isPositiveAndBelow (rows[0], (int) shownIns.size()) || shownIns[(size_t) rows[0]].header) return {};
        return juce::String ("snd:") + juce::String (shownIns[(size_t) rows[0]].what);
    }
    if (rows.isEmpty() || ! juce::isPositiveAndBelow (rows[0], (int) shown.size())) return {};
    playing = -1;
    preview (nullptr);
    return "loop:" + juce::String (shown[(size_t) rows[0]]);
}

void LoopBrowser::scanPlugins()
{
    if (Studio::scanningUserPlugins()) return;
    Studio::scanUserPlugins ([sp = juce::Component::SafePointer<LoopBrowser> (this)] {
        if (! sp) return;
        sp->fillInstruments();
        sp->filter();
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Your plug-ins", juce::String (Studio::userPluginScanStatus())
            + ".\n\nEffects are listed here: drag one onto a track or its effects chain. Instruments go into Blenda's slots "
              "(add an Instrument track, then pick them on Blenda's PLUGINS page).");
    });
    struct Tick : juce::Timer
    {
        juce::Component::SafePointer<LoopBrowser> b;
        void timerCallback() override { if (! b || ! Studio::scanningUserPlugins()) { delete this; return; } b->list.repaint(); }
    };
    auto* t = new Tick();
    t->b = this;
    t->startTimer (250);
    list.repaint();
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
    const int tw = juce::jmin (96, tabs.getWidth() / 3);
    loopsTab.setBounds (tabs.removeFromLeft (tw + 8));
    trTab.setBounds (tabs.removeFromLeft (tw + 8));
    fxTab.setBounds (tabs.removeFromLeft (juce::jmin (tw - 16, tabs.getWidth())));
    r.removeFromTop (6);
    if (! fxMode)
    {
        auto row = r.removeFromTop (28);
        favOnly.setBounds (row.removeFromRight (104));
        row.removeFromRight (6);
        category.setBounds (row);
        r.removeFromTop (6);
    }
    search.setBounds (r.removeFromTop (28));
    r.removeFromTop (6);
    hint.setBounds (r.removeFromBottom (64));
    list.setBounds (r);
}

} // namespace roomtone::ui
