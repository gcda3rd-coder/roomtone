#include "CommunityView.h"
#include "VideoTools.h"
#include "Studio.h"
#include <set>

namespace roomtone::ui {

using namespace roomtone::cloud;

namespace {

juce::String ago (const juce::String& iso)
{
    const auto t = juce::Time::fromISO8601 (iso);
    const auto s = (juce::Time::getCurrentTime() - t).inSeconds();
    if (s < 60) return "just now";
    if (s < 3600) return juce::String ((int) (s / 60)) + "m ago";
    if (s < 86400) return juce::String ((int) (s / 3600)) + "h ago";
    if (s < 86400 * 30) return juce::String ((int) (s / 86400)) + "d ago";
    return t.formatted ("%d %b %Y");
}

juce::String mmss (double sec)
{
    const int s = (int) std::round (sec);
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

void info (const juce::String& title, const juce::String& text)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, title, text);
}
void problem (const juce::String& title, const juce::String& text)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title, text);
}

// a little form in a window: text boxes (and toggles), then OK / Cancel
struct Ask
{
    struct Field { juce::String id, label, value; bool password = false, multiline = false, toggle = false; };
    static void show (const juce::String& title, const juce::String& text, std::vector<Field> fields, const juce::String& okText,
                      std::function<void (std::map<juce::String, juce::String>)> done)
    {
        auto* w = new juce::AlertWindow (title, text, juce::MessageBoxIconType::NoIcon);
        auto toggles = std::make_shared<std::vector<std::unique_ptr<juce::ToggleButton>>>();
        for (auto& f : fields)
        {
            if (f.toggle)
            {
                auto t = std::make_unique<juce::ToggleButton> (f.label);
                t->setToggleState (f.value == "1", juce::dontSendNotification);
                t->setComponentID (f.id);
                t->setSize (420, 28);
                w->addCustomComponent (t.get());
                toggles->push_back (std::move (t));
            }
            else
            {
                w->addTextEditor (f.id, f.value, f.label, f.password ? (juce::juce_wchar) 0x2022 : 0);
                if (f.multiline)
                    if (auto* ed = w->getTextEditor (f.id)) { ed->setMultiLine (true); ed->setReturnKeyStartsNewLine (true); ed->setSize (420, 80); }
            }
        }
        w->addButton (okText, 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, fields, toggles, done] (int r) {
            if (r != 1) return;
            std::map<juce::String, juce::String> out;
            for (auto& f : fields)
                if (! f.toggle) out[f.id] = w->getTextEditorContents (f.id);
            for (auto& t : *toggles) out[t->getComponentID()] = t->getToggleState() ? "1" : "0";
            done (out);
        }), true);
    }
};

juce::TextButton* button (juce::Component& parent, juce::OwnedArray<juce::TextButton>& keep, const juce::String& text, std::function<void()> click)
{
    auto* b = keep.add (new juce::TextButton (text));
    b->onClick = std::move (click);
    parent.addAndMakeVisible (b);
    return b;
}

} // namespace

// ============================================================================ player

CommunityPlayer::CommunityPlayer (Studio& s) : st (s) { formats.registerBasicFormats(); }

CommunityPlayer::~CommunityPlayer()
{
    stop();
    if (attached) st.audioDevices().removeAudioCallback (&out);
    out.setSource (nullptr);
}

void CommunityPlayer::play (const juce::String& id, const juce::File& f)
{
    stop();
    auto* r = formats.createReaderFor (f);
    if (! r) { problem ("Couldn't play", "That song's audio couldn't be read."); return; }
    if (st.isPlaying()) st.stop();
    reader = std::make_unique<juce::AudioFormatReaderSource> (r, true);
    transport.setSource (reader.get(), 0, nullptr, r->sampleRate, 2);
    out.setSource (&transport);
    if (! attached) { st.audioDevices().addAudioCallback (&out); attached = true; }
    songId = id;
    transport.setPosition (0);
    transport.start();
    startTimerHz (8);
    if (onChange) onChange();
}

void CommunityPlayer::stop()
{
    transport.stop();
    transport.setSource (nullptr);
    reader.reset();
    songId.clear();
    stopTimer();
    if (onChange) onChange();
}

bool CommunityPlayer::isPlaying (const juce::String& id) const { return songId == id && transport.isPlaying(); }
double CommunityPlayer::position() const { return transport.getCurrentPosition(); }
double CommunityPlayer::length() const { return transport.getLengthInSeconds(); }
void CommunityPlayer::seek (double s) { transport.setPosition (s); }

// ============================================================================ rows

// profile pictures: downloaded once, kept in memory and in the cache folder
namespace {
std::map<juce::String, juce::Image>& avatarCache() { static std::map<juce::String, juce::Image> m; return m; }

void imageFor (const juce::String& bucket, const juce::String& path, std::function<void (juce::Image)> done)
{
    if (path.isEmpty()) return;
    auto& c = avatarCache();
    if (auto it = c.find (path); it != c.end()) { done (it->second); return; }
    auto f = cacheFolder().getChildFile ("pictures").getChildFile (bucket + "_" + path.replaceCharacters ("/\\:", "___"));
    auto load = [path, f, done] {
        auto img = juce::ImageFileFormat::loadFrom (f);
        if (img.isValid()) { avatarCache()[path] = img; done (img); }
    };
    if (f.existsAsFile()) { load(); return; }
    f.getParentDirectory().createDirectory();
    download (bucket, path, f, [load] (const Result& r) { if (r.ok()) load(); });
}
void avatarFor (const juce::String& path, std::function<void (juce::Image)> done) { imageFor ("avatars", path, std::move (done)); }

// a round picture, or the first letter of the name on a coloured circle when there's none
void drawAvatar (juce::Graphics& g, juce::Rectangle<float> r, const juce::Image& img, const juce::String& name)
{
    juce::Path circle;
    circle.addEllipse (r);
    if (img.isValid())
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (circle);
        const float sc = juce::jmax (r.getWidth() / (float) img.getWidth(), r.getHeight() / (float) img.getHeight());
        g.drawImageTransformed (img, juce::AffineTransform::scale (sc).translated (r.getCentreX() - img.getWidth() * sc / 2,
                                                                                  r.getCentreY() - img.getHeight() * sc / 2));
    }
    else
    {
        g.setColour (col::accent.withAlpha (0.55f));
        g.fillPath (circle);
        g.setColour (col::text);
        g.setFont (font (r.getHeight() * 0.45f, true));
        g.drawText (name.trimCharactersAtStart ("@").substring (0, 1).toUpperCase(), r, juce::Justification::centred, false);
    }
}

// a square 256 x 256 JPEG of the middle of a picture, for uploading
juce::File squarePicture (const juce::File& src, int size = 256)
{
    auto img = juce::ImageFileFormat::loadFrom (src);
    if (! img.isValid()) return {};
    const int side = juce::jmin (img.getWidth(), img.getHeight());
    auto crop = img.getClippedImage ({ (img.getWidth() - side) / 2, (img.getHeight() - side) / 2, side, side });
    juce::Image out (juce::Image::RGB, size, size, true);
    {
        juce::Graphics g (out);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (crop, out.getBounds().toFloat());
    }
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("avatar", ".jpg");
    juce::FileOutputStream os (f);
    juce::JPEGImageFormat jpg;
    jpg.setQuality (0.88f);
    if (! os.openedOk() || ! jpg.writeImageToStream (out, os)) return {};
    return f;
}
} // namespace

struct SongRow : juce::Component
{
    SongRow (CommunityView& v, juce::var s) : view (v), song (s)
    {
        id = song["id"].toString();
        play = button (*this, buttons, "Play", [this] { togglePlay(); });
        like = button (*this, buttons, "", [this] { toggleLike(); });
        comments = button (*this, buttons, "", [this] { showComments(); });
        if ((bool) song["allow_remix"]) remix = button (*this, buttons, "Remix", [this] { doRemix(); });
        more = button (*this, buttons, "...", [this] { showMore(); });
        user = button (*this, buttons, "@" + song["username"].toString(), [this] {
            view.showUser (song["owner"].toString(), song["username"].toString()); });
        user->setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        user->setColour (juce::TextButton::textColourOffId, col::accent2);
        play->setTooltip ("Play / stop (plays through your audio output)");
        update();
    }
    juce::Image avatar, cover;
    static constexpr int pic = 92, face = 22;   // the album cover (or the owner's picture when there's none), the small picture by the name
    void update()
    {
        const bool on = view.player.isPlaying (id);
        play->setButtonText (on ? "Stop" : "Play");
        like->setButtonText (juce::String::fromUTF8 ((bool) song["liked"] ? "\xe2\x99\xa5 " : "\xe2\x99\xa1 ") + song["likes"].toString());
        like->setColour (juce::TextButton::textColourOffId, (bool) song["liked"] ? col::record : col::text);
        comments->setButtonText ("Comments " + song["comments"].toString());
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2);
        g.setColour (col::panel2);
        g.fillRoundedRectangle (r.toFloat(), 10);
        if (view.player.current() == id)
        {
            g.setColour (col::accent);
            g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10, 1.5f);
        }
        auto t = r.reduced (16, 10);
        {
            auto c = t.removeFromLeft (pic).withSizeKeepingCentre (pic, pic).toFloat();
            if (cover.isValid())
            {
                juce::Graphics::ScopedSaveState ss (g);
                juce::Path rr; rr.addRoundedRectangle (c, 8);
                g.reduceClipRegion (rr);
                g.drawImage (cover, c, juce::RectanglePlacement::fillDestination);
            }
            else
                drawAvatar (g, c.reduced (12), avatar, song["username"].toString());
            t.removeFromLeft (14);
            if (cover.isValid())   // the owner's picture beside the @name
                drawAvatar (g, juce::Rectangle<float> ((float) t.getX(), (float) t.getY() + 25, (float) face, (float) face), avatar, song["username"].toString());
        }
        g.setColour (col::text);
        g.setFont (font (17, true));
        g.drawText (song["title"].toString(), t.removeFromTop (24), juce::Justification::centredLeft, true);
        t.removeFromTop (24);   // the @name button lives here
        if (! song["listens"].isVoid())   // in Heat of the Day: its place and how many listened
        {
            const int rank = (int) song["heatRank"];
            const juce::String badge = juce::String::fromUTF8 ("\xf0\x9f\x94\xa5 #") + juce::String (rank) + "  -  "
                                     + song["listens"].toString() + ((int) song["listens"] == 1 ? " listener today" : " listeners today");
            g.setColour (rank == 1 ? juce::Colour (0xfff2a65a) : col::accent2);
            g.setFont (font (12.5f, true));
            g.drawText (badge, r.reduced (16, 10).removeFromTop (24), juce::Justification::centredRight, true);
        }
        g.setColour (col::dim);
        g.setFont (font (12.5f));
        juce::String line = ago (song["created_at"]) + "  -  " + mmss ((double) song["duration_s"]) + "  -  " + song["plays"].toString() + " plays";
        if (! song["bpm"].isVoid() && (double) song["bpm"] > 0) line << "  -  " << juce::String ((double) song["bpm"], 0) << " BPM";
        if (song["song_key"].toString().isNotEmpty()) line << "  -  " << song["song_key"].toString();
        if (song["remix_of_title"].toString().isNotEmpty())
            line << "  -  remix of \"" << song["remix_of_title"].toString() << "\" by @" << song["remix_of_username"].toString();
        g.drawText (line, t.removeFromTop (18), juce::Justification::centredLeft, true);
        juce::String tags;
        if (auto* a = song["tags"].getArray()) for (auto& x : *a) tags << "#" << x.toString() << "  ";
        if (tags.isNotEmpty() || song["description"].toString().isNotEmpty())
        {
            g.setColour (col::dim.brighter (0.2f));
            g.drawText (tags + song["description"].toString().replaceCharacters ("\r\n", "  "), t.removeFromTop (18), juce::Justification::centredLeft, true);
        }
        // the progress line, click to jump
        if (view.player.current() == id && view.player.length() > 0)
        {
            auto bar = progressArea().toFloat();
            g.setColour (col::line);
            g.fillRoundedRectangle (bar, 2);
            g.setColour (col::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) (view.player.position() / view.player.length())), 2);
            g.setColour (col::dim);
            g.setFont (font (11));
            g.drawText (mmss (view.player.position()) + " / " + mmss (view.player.length()), bar.translated (0, 6).withHeight (14).toNearestInt(),
                        juce::Justification::centredRight);
        }
    }
    juce::Rectangle<int> progressArea() const { return { 16, getHeight() - 22, getWidth() - 32 - 470, 4 }; }
    void mouseUp (const juce::MouseEvent& e) override
    {
        auto a = progressArea().expanded (0, 8);
        if (view.player.current() == id && a.contains (e.getPosition()) && view.player.length() > 0)
            view.player.seek (view.player.length() * (e.x - a.getX()) / (double) a.getWidth());
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12);
        r.removeFromLeft (pic + 14);
        if (cover.isValid()) r.removeFromLeft (face + 6);
        user->setBounds (r.getX() - 6, r.getY() + 24, juce::jmin (220, 20 + (int) user->getButtonText().length() * 8), 22);
        auto b = r.removeFromRight (460).withSizeKeepingCentre (460, 32).withY (getHeight() / 2 - 16);
        more->setBounds (b.removeFromRight (40)); b.removeFromRight (6);
        if (remix) { remix->setBounds (b.removeFromRight (80)); b.removeFromRight (6); }
        comments->setBounds (b.removeFromRight (120)); b.removeFromRight (6);
        like->setBounds (b.removeFromRight (70)); b.removeFromRight (6);
        play->setBounds (b.removeFromRight (80));
    }

    juce::File cached() const { return cacheFolder().getChildFile ("songs").getChildFile (id + ".ogg"); }
    void togglePlay()
    {
        if (view.player.isPlaying (id)) { view.player.stop(); return; }
        auto f = cached();
        if (f.existsAsFile()) { view.player.play (id, f); rpc ("count_play", obj ({ { "song", id } }), [] (const Result&) {}); return; }
        play->setButtonText ("Loading...");
        juce::Component::SafePointer<SongRow> sp (this);
        download ("songs", song["audio_path"].toString(), f, [sp, f] (const Result& r) {
            if (! sp) return;
            if (! r.ok()) { problem ("Couldn't play", r.error); sp->update(); return; }
            sp->view.player.play (sp->id, f);
            rpc ("count_play", obj ({ { "song", sp->id } }), [] (const Result&) {});
        });
    }
    void toggleLike()
    {
        const bool was = (bool) song["liked"];
        song.getDynamicObject()->setProperty ("liked", ! was);
        song.getDynamicObject()->setProperty ("likes", (int) song["likes"] + (was ? -1 : 1));
        update();
        juce::Component::SafePointer<SongRow> sp (this);
        auto undoOnFail = [sp, was] (const Result& r) {
            if (r.ok() || ! sp) return;
            sp->song.getDynamicObject()->setProperty ("liked", was);
            sp->song.getDynamicObject()->setProperty ("likes", (int) sp->song["likes"] + (was ? 1 : -1));
            sp->update();
            problem ("Couldn't save the like", r.error);
        };
        if (was) del ("likes?song_id=eq." + id + "&user_id=eq." + me().id, undoOnFail);
        else post ("likes", obj ({ { "song_id", id }, { "user_id", me().id } }), undoOnFail, false);
    }
    void showComments();
    void doRemix();
    void showMore();

    CommunityView& view;
    juce::var song;
    juce::String id;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::TextButton *play = nullptr, *like = nullptr, *comments = nullptr, *remix = nullptr, *more = nullptr, *user = nullptr;
};

// the comments on a song, in a window
struct CommentsPanel : juce::Component
{
    CommentsPanel (CommunityView& v, juce::String songId, juce::String owner) : view (v), song (songId), songOwner (owner)
    {
        addAndMakeVisible (scroller);
        scroller.setViewedComponent (&inner, false);
        addAndMakeVisible (box);
        box.setTextToShowWhenEmpty ("Say something nice (or useful)...", col::dim);
        box.onReturnKey = [this] { send(); };
        addAndMakeVisible (atTime);
        atTime.setButtonText ("at the moment playing now");
        atTime.setVisible (view.player.current() == song);
        addAndMakeVisible (sendButton);
        sendButton.setButtonText ("Post");
        sendButton.onClick = [this] { send(); };
        setSize (560, 520);
        load();
    }
    void load()
    {
        juce::Component::SafePointer<CommentsPanel> sp (this);
        get ("comments?select=id,body,at_seconds,created_at,user_id,profiles(username)&song_id=eq." + song + "&order=created_at.asc",
             [sp] (const Result& r) {
                 if (! sp) return;
                 sp->items = r.ok() ? r.json : juce::var();
                 sp->error = r.ok() ? juce::String() : r.error;
                 sp->layoutItems();
             });
    }
    void layoutItems()
    {
        removes.clear();
        int y = 4;
        const int w = scroller.getWidth() - 16;
        heights.clear();
        if (auto* a = items.getArray())
            for (auto& c : *a)
            {
                const int h = 22 + 18 * juce::jmax (1, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font (13), c["body"].toString()) / (float) juce::jmax (100, w - 20)));
                heights.push_back (h);
                if (c["user_id"].toString() == me().id || songOwner == me().id || me().admin)
                {
                    auto* b = removes.add (new juce::TextButton ("x"));
                    b->setTooltip ("Remove this comment");
                    const auto cid = c["id"].toString();
                    b->onClick = [this, cid] {
                        juce::Component::SafePointer<CommentsPanel> sp (this);
                        del ("comments?id=eq." + cid, [sp] (const Result& r) { if (sp) { if (! r.ok()) problem ("Couldn't remove it", r.error); sp->load(); } });
                    };
                    inner.addAndMakeVisible (b);
                    b->setBounds (w - 26, y + 2, 22, 20);
                }
                y += h + 8;
            }
        inner.setSize (w, juce::jmax (y, scroller.getHeight()));
        inner.repaint();
    }
    struct Inner : juce::Component
    {
        CommentsPanel* p = nullptr;
        void paint (juce::Graphics& g) override
        {
            if (p->error.isNotEmpty()) { g.setColour (col::record); g.setFont (font (13)); g.drawText (p->error, getLocalBounds().reduced (8), juce::Justification::topLeft); return; }
            auto* a = p->items.getArray();
            if (! a || a->isEmpty())
            {
                g.setColour (col::dim); g.setFont (font (13));
                g.drawText ("No comments yet.", getLocalBounds().reduced (8), juce::Justification::topLeft);
                return;
            }
            int y = 4;
            for (int i = 0; i < a->size(); ++i)
            {
                auto& c = a->getReference (i);
                const int h = p->heights[(size_t) i];
                g.setColour (col::panel2);
                g.fillRoundedRectangle (0, (float) y, (float) getWidth(), (float) h + 4, 6);
                g.setColour (col::accent2);
                g.setFont (font (12.5f, true));
                juce::String head = "@" + c["profiles"]["username"].toString() + "   ";
                g.drawText (head, 10, y + 4, getWidth() - 40, 16, juce::Justification::centredLeft);
                g.setColour (col::dim);
                g.setFont (font (11.5f));
                juce::String when = ago (c["created_at"]);
                if (! c["at_seconds"].isVoid()) when = "at " + mmss ((double) c["at_seconds"]) + "  -  " + when;
                g.drawText (when, 10 + (int) juce::GlyphArrangement::getStringWidth (font (12.5f, true), head), y + 4, 300, 16, juce::Justification::centredLeft);
                g.setColour (col::text);
                g.setFont (font (13));
                g.drawFittedText (c["body"].toString(), 10, y + 22, getWidth() - 44, h - 20, juce::Justification::topLeft, 20, 1.0f);
                y += h + 8;
            }
        }
    } inner;
    void send()
    {
        const auto text = box.getText().trim();
        if (text.isEmpty()) return;
        auto body = obj ({ { "song_id", song }, { "user_id", me().id }, { "body", text } });
        if (atTime.isVisible() && atTime.getToggleState()) body.getDynamicObject()->setProperty ("at_seconds", view.player.position());
        sendButton.setEnabled (false);
        juce::Component::SafePointer<CommentsPanel> sp (this);
        post ("comments", body, [sp] (const Result& r) {
            if (! sp) return;
            sp->sendButton.setEnabled (true);
            if (! r.ok()) { problem ("Couldn't post it", r.error); return; }
            sp->box.clear();
            sp->load();
            sp->view.refresh();
        }, false);
    }
    void resized() override
    {
        inner.p = this;
        auto r = getLocalBounds().reduced (12);
        auto bottom = r.removeFromBottom (32);
        sendButton.setBounds (bottom.removeFromRight (80));
        bottom.removeFromRight (8);
        box.setBounds (bottom);
        r.removeFromBottom (4);
        atTime.setBounds (r.removeFromBottom (24));
        r.removeFromBottom (6);
        scroller.setBounds (r);
        layoutItems();
    }
    CommunityView& view;
    juce::String song, songOwner, error;
    juce::var items;
    std::vector<int> heights;
    juce::Viewport scroller;
    juce::TextEditor box;
    juce::ToggleButton atTime;
    juce::TextButton sendButton;
    juce::OwnedArray<juce::TextButton> removes;
};

void SongRow::showComments()
{
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (new CommentsPanel (view, id, song["owner"].toString()));
    o.dialogTitle = "Comments - " + song["title"].toString();
    o.dialogBackgroundColour = col::panel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}

void SongRow::doRemix()
{
    auto go = [this] {
        const auto path = song["project_path"].toString();
        auto f = cacheFolder().getChildFile ("remix").getChildFile (id + ".roomtonepack");
        info ("Remix", "Downloading \"" + song["title"].toString() + "\" with all its tracks...");
        juce::Component::SafePointer<SongRow> sp (this);
        const auto songId = id, title = song["title"].toString();
        auto* v = &view;
        download ("songs", path, f, [sp, v, f, songId, title] (const Result& r) {
            if (! r.ok()) { problem ("Couldn't get it", r.error); return; }
            auto folder = v->host.songsFolder().getChildFile ("Remixes");
            folder.createDirectory();
            const auto song = v->st.importPack (f.getFullPathName().toStdString(), folder.getFullPathName().toStdString());
            if (song.empty()) { problem ("Couldn't open it", "The song's file didn't unpack."); return; }
            v->st.setSongTag ("remixOf", songId.toStdString());
            v->st.setSongTag ("cloudProject", {});
            v->st.saveAs (song);
            if (v->host.openSongFile) v->host.openSongFile (juce::File (song));
            info ("Your remix", "\"" + title + "\" is open as your own copy (in Documents/Roomtone/Remixes). Change anything you like; "
                                "when you publish it, it shows as a remix of the original.");
        });
    };
    if (view.host.confirmDiscard) view.host.confirmDiscard (go); else go();
}

void SongRow::showMore()
{
    const auto owner = song["owner"].toString(), uname = song["username"].toString();
    const bool mine = owner == me().id;
    juce::Component::SafePointer<SongRow> sp (this);
    get ("follows?select=followee&follower=eq." + me().id + "&followee=eq." + owner, [sp, owner, uname, mine] (const Result& fr) {
        if (! sp) return;
        const bool following = fr.ok() && fr.json.size() > 0;
        juce::PopupMenu m;
        if (! mine)
        {
            m.addItem (1, following ? "Unfollow @" + uname : "Follow @" + uname);
            m.addItem (2, "Report this song...");
            m.addItem (3, "Block @" + uname + "...");
        }
        if (mine) m.addItem (6, "Album cover...");
        if (mine) m.addItem (4, "Delete this song...");
        if (me().admin && ! mine) m.addItem (5, "Hide this song (admin)");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (sp->more), [sp, owner, uname, following] (int r) {
            if (! sp) return;
            auto& v = sp->view;
            const auto songId = sp->id;
            auto after = [&v] (const juce::String& what) { return [&v, what] (const Result& res) {
                if (! res.ok()) problem ("Couldn't " + what, res.error); else v.refresh(); }; };
            if (r == 6) { v.chooseCover (songId); return; }
            if (r == 1)
            {
                if (following) del ("follows?follower=eq." + me().id + "&followee=eq." + owner, after ("unfollow"));
                else post ("follows", obj ({ { "follower", me().id }, { "followee", owner } }), after ("follow"), false);
            }
            if (r == 2)
                Ask::show ("Report", "Tell the community's admin what's wrong with this song.", { { "reason", "Reason", "" } }, "Report",
                           [songId] (auto f) {
                               if (f["reason"].trim().isEmpty()) return;
                               post ("reports", obj ({ { "reporter", me().id }, { "song_id", songId }, { "reason", f["reason"].trim() } }),
                                     [] (const Result& res) { if (res.ok()) info ("Thanks", "The admin will look at it."); else problem ("Couldn't report", res.error); }, false);
                           });
            if (r == 3)
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Block @" + uname + "?",
                    "You won't see each other's songs, and they can't comment on yours or add you to songs. You can unblock in Profile.",
                    "Block", "Cancel", nullptr, juce::ModalCallbackFunction::create ([owner, &v] (int ok) {
                        if (ok) post ("blocks", obj ({ { "blocker", me().id }, { "blocked", owner } }), [&v] (const Result& res) {
                            if (! res.ok()) problem ("Couldn't block", res.error); else v.refresh(); }, false);
                    }));
            if (r == 4)
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Delete \"" + sp->song["title"].toString() + "\"?",
                    "It's removed from the community for everyone, with its likes and comments. This can't be undone. (The song on your computer stays.)",
                    "Delete", "Cancel", nullptr, juce::ModalCallbackFunction::create ([songId, &v] (int ok) {
                        if (ok) del ("songs?id=eq." + songId, [&v] (const Result& res) {
                            if (! res.ok()) problem ("Couldn't delete", res.error); else v.refresh(); });
                    }));
            if (r == 5) patch ("songs?id=eq." + songId, obj ({ { "hidden", true } }), after ("hide it"));
        });
    });
}

// a song shared for collaborating
struct ProjectRow : juce::Component
{
    ProjectRow (CommunityView& v, juce::var p) : view (v), proj (p)
    {
        id = proj["id"].toString();
        mineToOwn = proj["owner"].toString() == me().id;
        if (auto* vs = proj["project_versions"].getArray())
            for (auto& x : *vs) if ((int) x["n"] > (int) latest["n"]) latest = x;
        open = button (*this, buttons, "Open latest", [this] { openVersion (latest); });
        history = button (*this, buttons, "Versions", [this] { showVersions(); });
        if (mineToOwn) people = button (*this, buttons, "Add people", [this] { addPeople(); });
        leave = button (*this, buttons, mineToOwn ? "Delete" : "Leave", [this] { leaveOrDelete(); });
        open->setEnabled (latest.isObject());
        const bool isLive = view.host.liveProject && view.host.liveProject() == id;
        live = button (*this, buttons, isLive ? "Leave live" : "Go live", [this] {
            if (view.host.liveProject && view.host.liveProject() == id) { if (view.host.endLive) view.host.endLive(); view.refresh(); }
            else if (view.host.goLive) view.host.goLive (id, proj["title"].toString());
        });
        live->setTooltip ("Edit this song together right now: everyone who has it open and pressed Go live sees each other's changes about a second later");
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2);
        g.setColour (col::panel2);
        g.fillRoundedRectangle (r.toFloat(), 10);
        const bool isOpen = view.st.songTag ("cloudProject") == id.toStdString();
        if (isOpen) { g.setColour (col::play); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10, 1.5f); }
        auto t = r.reduced (16, 10);
        g.setColour (col::text);
        g.setFont (font (17, true));
        g.drawText (proj["title"].toString() + (isOpen ? "   (open now)" : ""), t.removeFromTop (24), juce::Justification::centredLeft, true);
        g.setColour (col::dim);
        g.setFont (font (12.5f));
        juce::String who;
        if (auto* ms = proj["project_members"].getArray())
            for (auto& m : *ms) who << (who.isEmpty() ? "" : ", ") << "@" << m["profiles"]["username"].toString()
                                    << (m["role"].toString() == "owner" ? " (owner)" : m["role"].toString() == "viewer" ? " (listens)" : "");
        g.drawText (who, t.removeFromTop (18), juce::Justification::centredLeft, true);
        if (latest.isObject())
        {
            juce::String l = "Version " + latest["n"].toString() + " by @" + latest["profiles"]["username"].toString() + "  -  " + ago (latest["created_at"]);
            if (latest["note"].toString().isNotEmpty()) l << "  -  \"" << latest["note"].toString() << "\"";
            g.drawText (l, t.removeFromTop (18), juce::Justification::centredLeft, true);
        }
    }
    void resized() override
    {
        auto b = getLocalBounds().reduced (16, 12).removeFromRight (512);
        b = b.withSizeKeepingCentre (b.getWidth(), 32);
        live->setBounds (b.removeFromLeft (86)); b.removeFromLeft (6);
        leave->setBounds (b.removeFromRight (80)); b.removeFromRight (6);
        if (people) { people->setBounds (b.removeFromRight (100)); b.removeFromRight (6); }
        history->setBounds (b.removeFromRight (90)); b.removeFromRight (6);
        open->setBounds (b.removeFromRight (110));
    }
    void openVersion (juce::var ver)
    {
        if (! ver.isObject()) return;
        auto* v = &view;
        const auto pid = id, title = proj["title"].toString();
        auto go = [v, ver, pid, title] {
            auto f = cacheFolder().getChildFile ("projects").getChildFile (pid + "-" + ver["n"].toString() + ".roomtonepack");
            auto then = [v, ver, pid, title, f] {
                auto folder = v->host.songsFolder().getChildFile ("Shared");
                folder.createDirectory();
                const auto song = v->st.importPack (f.getFullPathName().toStdString(), folder.getFullPathName().toStdString());
                if (song.empty()) { problem ("Couldn't open it", "The song's file didn't unpack."); return; }
                v->st.setSongTag ("cloudProject", pid.toStdString());
                v->st.setSongTag ("cloudVersion", ver["n"].toString().toStdString());
                v->st.setSongTag ("cloudTitle", title.toStdString());
                v->st.saveAs (song);
                if (v->host.openSongFile) v->host.openSongFile (juce::File (song));
                v->refresh();
            };
            if (f.existsAsFile()) { then(); return; }
            download ("projects", ver["pack_path"].toString(), f, [then] (const Result& r) {
                if (! r.ok()) { problem ("Couldn't get it", r.error); return; }
                then();
            });
        };
        if (view.host.confirmDiscard) view.host.confirmDiscard (go); else go();
    }
    void showVersions()
    {
        juce::PopupMenu m;
        std::vector<juce::var> vs;
        if (auto* a = proj["project_versions"].getArray()) for (auto& x : *a) vs.push_back (x);
        std::sort (vs.begin(), vs.end(), [] (auto& a, auto& b) { return (int) a["n"] > (int) b["n"]; });
        m.addSectionHeader ("Open a version (opens as a copy; the others stay)");
        for (size_t i = 0; i < vs.size(); ++i)
            m.addItem ((int) i + 1, "Version " + vs[i]["n"].toString() + "  -  @" + vs[i]["profiles"]["username"].toString() + ", " + ago (vs[i]["created_at"])
                                       + (vs[i]["note"].toString().isNotEmpty() ? "  -  " + vs[i]["note"].toString() : juce::String()));
        juce::Component::SafePointer<ProjectRow> sp (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (history), [sp, vs] (int r) {
            if (sp && r > 0) sp->openVersion (vs[(size_t) r - 1]);
        });
    }
    void addPeople()
    {
        const auto pid = id;
        auto* v = &view;
        Ask::show ("Add someone to \"" + proj["title"].toString() + "\"",
                   "Their Roomtone username. Editors can send new versions; listeners can only open them.",
                   { { "who", "Username", "" }, { "listen", "Can only listen (not send changes)", "0", false, false, true } }, "Add",
                   [pid, v] (auto f) {
                       rpc ("add_member", obj ({ { "p", pid }, { "who", f["who"].trim().trimCharactersAtStart ("@") },
                                                 { "as_role", f["listen"] == "1" ? "viewer" : "editor" } }),
                            [v, who = f["who"]] (const Result& r) {
                                if (! r.ok()) problem ("Couldn't add them", r.error);
                                else { info ("Added", "@" + who.trim().trimCharactersAtStart ("@") + " can now open this song from their Shared songs."); v->refresh(); }
                            });
                   });
    }
    void leaveOrDelete()
    {
        const auto pid = id;
        auto* v = &view;
        if (mineToOwn)
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Delete \"" + proj["title"].toString() + "\" for everyone?",
                "Everyone loses access to it and all its versions on the server. Copies already on people's computers stay. This can't be undone.",
                "Delete", "Cancel", nullptr, juce::ModalCallbackFunction::create ([pid, v] (int ok) {
                    if (ok) del ("projects?id=eq." + pid, [v] (const Result& r) { if (! r.ok()) problem ("Couldn't delete", r.error); v->refresh(); });
                }));
        else
            del ("project_members?project_id=eq." + pid + "&user_id=eq." + me().id, [v] (const Result& r) {
                if (! r.ok()) problem ("Couldn't leave", r.error); v->refresh(); });
    }
    CommunityView& view;
    juce::var proj, latest;
    juce::String id;
    bool mineToOwn = false;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::TextButton *open = nullptr, *history = nullptr, *people = nullptr, *leave = nullptr, *live = nullptr;
};

// a plain row: some text and up to three buttons
struct TextRow : juce::Component
{
    TextRow (juce::String headline, juce::String detail) : head (headline), sub (detail) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (2);
        if (card) { g.setColour (col::panel2); g.fillRoundedRectangle (r.toFloat(), 10); }
        auto t = r.reduced (16, 8);
        t.removeFromRight (rightSpace);
        if (showAvatar)
        {
            drawAvatar (g, t.removeFromLeft (64).withSizeKeepingCentre (64, 64).toFloat(), avatar, head);
            t.removeFromLeft (14);
        }
        g.setColour (headColour);
        g.setFont (font (headSize, true));
        g.drawText (head, t.removeFromTop ((int) headSize + 8), juce::Justification::centredLeft, true);
        g.setColour (col::dim);
        g.setFont (font (13));
        g.drawFittedText (sub, t, juce::Justification::topLeft, 6, 1.0f);
    }
    juce::TextButton* add (const juce::String& text, std::function<void()> click, int width = 120)
    {
        auto* b = button (*this, buttons, text, std::move (click));
        b->setSize (width, 32);
        rightSpace += width + 6;
        return b;
    }
    void resized() override
    {
        int x = getWidth() - 16;
        for (auto* b : buttons) { x -= b->getWidth(); b->setTopLeftPosition (x, getHeight() / 2 - 16); x -= 6; }
    }
    juce::String head, sub;
    juce::Image avatar;
    bool showAvatar = false;
    juce::Colour headColour { col::text };
    float headSize = 16;
    bool card = true;
    int rightSpace = 0;
    juce::OwnedArray<juce::TextButton> buttons;
};

// ============================================================================ the view

CommunityView::CommunityView (Studio& s, CommunityHost h) : st (s), host (std::move (h)), player (s)
{
    const char* names[] = { "Everyone", "Following", "Videos", "My songs", "Shared songs", "Invites", "Profile" };
    for (int i = 0; i < numPages; ++i)
        button (*this, nav, names[i], [this, i] { showPage (i); })->setClickingTogglesState (false);
    addAndMakeVisible (back);
    back.onClick = [this] { player.stop(); if (host.close) host.close(); };
    addAndMakeVisible (title);
    title.setFont (font (24, true));
    addAndMakeVisible (status);
    status.setFont (font (13));
    status.setColour (juce::Label::textColourId, col::dim);
    addAndMakeVisible (scroller);
    scroller.setViewedComponent (&list, false);
    scroller.setScrollBarsShown (true, false);
    player.onChange = [this] { for (auto* r : rows) if (auto* sr = dynamic_cast<SongRow*> (r)) sr->update(); };
    onSignInChanged() = [sp = juce::Component::SafePointer<CommunityView> (this)] { if (sp) sp->rebuild(); };
    rebuild();
    if (configured() && ! signedIn())
        restoreSession ([sp = juce::Component::SafePointer<CommunityView> (this)] (bool) { if (sp) sp->rebuild(); });
}

CommunityView::~CommunityView() { onSignInChanged() = nullptr; }

void CommunityView::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
    g.setColour (col::panel);
    g.fillRect (0, 0, 200, getHeight());
    g.setColour (col::line);
    g.drawVerticalLine (200, 0, (float) getHeight());
    g.setColour (col::text);
    g.setFont (font (15, true));
    g.drawText ("Community", 20, 16, 170, 22, juce::Justification::centredLeft);
    if (signedIn())
    {
        g.setColour (col::dim);
        g.setFont (font (12));
        g.drawText ("@" + me().username + (me().admin ? "  (admin)" : ""), 20, 38, 170, 16, juce::Justification::centredLeft);
    }
}

void CommunityView::resized()
{
    auto r = getLocalBounds();
    auto side = r.removeFromLeft (200).reduced (12, 0);
    side.removeFromTop (66);
    for (auto* b : nav) { b->setBounds (side.removeFromTop (36)); side.removeFromTop (6); }
    back.setBounds (side.removeFromBottom (36).translated (0, -12));
    r.removeFromLeft (1);
    auto main = r.reduced (20, 14);
    auto top = main.removeFromTop (36);
    title.setBounds (top.removeFromLeft (main.getWidth() / 2));
    status.setBounds (top);
    main.removeFromTop (10);
    scroller.setBounds (main);
    if (form) form->setBounds (main.withTrimmedTop (20).withWidth (juce::jmin (560, main.getWidth())).withHeight (juce::jmin (520, main.getHeight())));
    int y = 0;
    for (auto* row : rows) { row->setBounds (0, y, scroller.getWidth() - 10, row->getHeight()); y += row->getHeight() + 10; }
    list.setSize (scroller.getWidth() - 10, juce::jmax (y, 10));
}

void CommunityView::setStatus (const juce::String& s, bool error)
{
    status.setText (s, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, error ? col::record : col::dim);
    status.setJustificationType (juce::Justification::centredRight);
}

juce::Component* CommunityView::addRow (std::unique_ptr<juce::Component> c, int height)
{
    c->setSize (scroller.getWidth() - 10, height);
    list.addAndMakeVisible (c.get());
    rows.add (c.release());
    resized();
    return rows.getLast();
}

void CommunityView::clearRows()
{
    rows.clear();
    resized();
}

void CommunityView::rebuild()
{
    form.reset();
    clearRows();
    const bool in = signedIn();
    for (auto* b : nav) b->setVisible (in);
    scroller.setVisible (in);
    if (! configured()) { showServerSetup(); return; }
    if (! in) { showSignIn(); return; }
    showPage (page);
    repaint();
}

void CommunityView::showServerSetup()
{
    title.setText ("Set up the community", juce::dontSendNotification);
    setStatus ({});
    struct Setup : juce::Component
    {
        Setup()
        {
            for (auto* c : std::initializer_list<juce::Component*> { &url, &key, &save })
                addAndMakeVisible (c);
            url.setTextToShowWhenEmpty ("Server address (https://....supabase.co)", col::dim);
            key.setTextToShowWhenEmpty ("Public (anon) key", col::dim);
            url.setText (serverUrl()); key.setText (serverKey());
            save.setButtonText ("Save");
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (col::dim);
            g.setFont (font (13.5f));
            g.drawFittedText ("Roomtone's community runs on a small free server that the community's admin sets up once "
                              "(see Community/README.md). If someone invited you, they'll give you these two lines, or your "
                              "copy of Roomtone already has them built in.", getLocalBounds().removeFromTop (90), juce::Justification::topLeft, 5);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            r.removeFromTop (100);
            url.setBounds (r.removeFromTop (34)); r.removeFromTop (10);
            key.setBounds (r.removeFromTop (34)); r.removeFromTop (16);
            save.setBounds (r.removeFromTop (36).removeFromLeft (120));
        }
        juce::TextEditor url, key;
        juce::TextButton save;
    };
    auto s = std::make_unique<Setup>();
    s->save.onClick = [this, p = s.get()] {
        if (! p->url.getText().trim().startsWith ("https://")) { problem ("Server", "The address starts with https://"); return; }
        setServer (p->url.getText(), p->key.getText());
        rebuild();
    };
    addAndMakeVisible (*s);
    form = std::move (s);
    resized();
}

void CommunityView::showSignIn()
{
    title.setText ("Join the community", juce::dontSendNotification);
    setStatus ({});
    struct Auth : juce::Component
    {
        Auth()
        {
            for (auto* c : std::initializer_list<juce::Component*> { &email, &password, &username, &invite, &go, &switchMode, &server })
                addAndMakeVisible (c);
            email.setTextToShowWhenEmpty ("Email", col::dim);
            password.setTextToShowWhenEmpty ("Password (8 or more characters)", col::dim);
            password.setPasswordCharacter ((juce::juce_wchar) 0x2022);
            username.setTextToShowWhenEmpty ("Username (3-24 letters, numbers, _)", col::dim);
            invite.setTextToShowWhenEmpty ("Invite code (from whoever invited you)", col::dim);
            server.setButtonText ("Server settings");
            switchMode.onClick = [this] { creating = ! creating; update(); };
            update();
        }
        void update()
        {
            username.setVisible (creating);
            invite.setVisible (creating);
            go.setButtonText (creating ? "Create my account" : "Sign in");
            switchMode.setButtonText (creating ? "I have an account: sign in" : "New here? Create an account");
            resized(); repaint();
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (col::dim);
            g.setFont (font (13.5f));
            g.drawFittedText (creating ? "The community is invite-only: you need a code from a member. Publish songs, follow people, "
                                         "comment, remix, and make songs together."
                                       : "Sign in to see the feed, publish, and work on shared songs.",
                              getLocalBounds().removeFromTop (60), juce::Justification::topLeft, 3);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            r.removeFromTop (70);
            email.setBounds (r.removeFromTop (34)); r.removeFromTop (10);
            password.setBounds (r.removeFromTop (34)); r.removeFromTop (10);
            if (creating)
            {
                username.setBounds (r.removeFromTop (34)); r.removeFromTop (10);
                invite.setBounds (r.removeFromTop (34)); r.removeFromTop (10);
            }
            r.removeFromTop (6);
            auto b = r.removeFromTop (36);
            go.setBounds (b.removeFromLeft (180));
            b.removeFromLeft (10);
            switchMode.setBounds (b.removeFromLeft (230));
            r.removeFromTop (20);
            server.setBounds (r.removeFromTop (30).removeFromLeft (140));
        }
        juce::TextEditor email, password, username, invite;
        juce::TextButton go, switchMode, server;
        bool creating = false;
    };
    auto a = std::make_unique<Auth>();
    a->server.onClick = [this] { showServerSetup(); };
    a->go.onClick = [this, p = a.get()] {
        p->go.setEnabled (false);
        setStatus ("Connecting...");
        juce::Component::SafePointer<CommunityView> sp (this);
        auto done = [sp] (const Result& r) {
            if (! sp) return;
            if (auto* f = dynamic_cast<juce::Component*> (sp->form.get()))
                for (auto* c : f->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c)) b->setEnabled (true);
            if (r.error == "CONFIRM")
            {
                sp->setStatus ({});
                info ("Check your email", "We sent you a link to confirm your email address. Click it, then sign in here.");
                return;
            }
            if (! r.ok()) { sp->setStatus (r.error, true); return; }
            sp->setStatus ({});
            sp->page = feedAll;
            sp->rebuild();
        };
        if (p->creating)
        {
            if (p->password.getText().length() < 8) { setStatus ("The password needs 8 or more characters", true); p->go.setEnabled (true); return; }
            signUp (p->email.getText(), p->password.getText(), p->username.getText(), p->invite.getText(), done);
        }
        else
            signIn (p->email.getText(), p->password.getText(), done);
    };
    addAndMakeVisible (*a);
    form = std::move (a);
    resized();
}

void CommunityView::showPage (int p)
{
    page = p;
    if (p != mySongs) { userFilter.clear(); userFilterName.clear(); }
    for (int i = 0; i < nav.size(); ++i)
        nav[i]->setColour (juce::TextButton::buttonColourId, i == page ? col::accent.withAlpha (0.35f) : col::panel2);
    refresh();
}

void CommunityView::showUser (const juce::String& id, const juce::String& name)
{
    page = mySongs;
    for (int i = 0; i < nav.size(); ++i)
        nav[i]->setColour (juce::TextButton::buttonColourId, i == page && id == me().id ? col::accent.withAlpha (0.35f) : col::panel2);
    userFilter = id;
    userFilterName = name;
    refresh();
}

void CommunityView::refresh()
{
    if (! signedIn()) return;
    ++generation;   // replies to an older refresh are dropped
    clearRows();
    switch (page)
    {
        case feedAll: loadFeed (false, false); break;
        case feedFollowing: loadFeed (true, false); break;
        case mySongs: loadFeed (false, true); break;
        case shared: loadShared(); break;
        case videos: loadVideos(); break;
        case invites: loadInvites(); break;
        case profile: loadProfile(); break;
        default: break;
    }
}

void CommunityView::loadFeed (bool following, bool mine)
{
    const auto who = mine ? (userFilter.isNotEmpty() ? userFilter : me().id) : juce::String();
    const bool own = mine && who == me().id;
    title.setText (mine ? (own ? juce::String ("My songs") : "@" + userFilterName) : following ? juce::String ("Following") : juce::String ("Everyone"),
                   juce::dontSendNotification);
    if (own || page == feedAll)
    {
        auto top = std::make_unique<TextRow> (own ? "Publish the song that's open" : "Share what you're making",
                                              "Publishes a mixdown of the open song (\"" + juce::File (st.projectPath()).getFileNameWithoutExtension()
                                                  + "\") to the community. You can let people remix it.");
        top->add ("Publish...", [this] { publish(); });
        addRow (std::move (top), 74);
    }
    if (mine && ! own)
    {
        auto follow = std::make_unique<TextRow> ("@" + userFilterName, "Their published songs.");
        follow->showAvatar = true;
        {
            juce::Component::SafePointer<TextRow> fp (follow.get());
            get ("profiles?select=avatar_path,bio&id=eq." + who, [fp] (const Result& r) {
                if (! fp || ! r.ok() || r.json.size() == 0) return;
                if (r.json[0]["bio"].toString().isNotEmpty()) { fp->sub = r.json[0]["bio"].toString(); fp->repaint(); }
                avatarFor (r.json[0]["avatar_path"].toString(), [fp] (juce::Image img) { if (fp) { fp->avatar = img; fp->repaint(); } });
            });
        }
        auto* fb = follow->add ("Follow", {});
        juce::Component::SafePointer<juce::TextButton> sb (fb);
        const auto uid = who;
        get ("follows?select=followee&follower=eq." + me().id + "&followee=eq." + uid, [sb, uid] (const Result& r) {
            if (! sb) return;
            const bool f = r.ok() && r.json.size() > 0;
            sb->setButtonText (f ? "Unfollow" : "Follow");
            sb->onClick = [sb, uid, f] {
                auto done = [sb, f] (const Result& res) { if (sb && res.ok()) sb->setButtonText (f ? "Follow" : "Unfollow"); else if (! res.ok()) problem ("Couldn't", res.error); };
                if (f) del ("follows?follower=eq." + me().id + "&followee=eq." + uid, done);
                else post ("follows", obj ({ { "follower", me().id }, { "followee", uid } }), done, false);
            };
        });
        addRow (std::move (follow), 64);
    }
    setStatus ("Loading...");
    juce::Component::SafePointer<CommunityView> hsp (this);
    if (page == feedAll && ! mine)   // the home screen opens with Heat of the Day
    {
        const int hgen = generation;
        rpc ("heat_of_the_day", obj ({ { "n", 3 } }), [hsp, hgen, following, mine] (const Result& r) {
            if (! hsp || hsp->generation != hgen) return;
            if (r.ok() && r.json.size() > 0)
            {
                hsp->addHeader (juce::String::fromUTF8 ("\xf0\x9f\x94\xa5 Heat of the Day"), "The most listened-to songs over the last 24 hours. Updated every hour.");
                int rank = 0;
                if (auto* a = r.json.getArray())
                    for (auto s : *a)
                    {
                        if (auto* o = s.getDynamicObject()) o->setProperty ("heatRank", ++rank);
                        hsp->addRow (std::make_unique<SongRow> (*hsp, s), 116);
                    hsp->fillAvatars();
                    }
            }
            hsp->loadHome (0, following, mine);
        });
        return;
    }
    loadFeedRows (following, mine);
}

void CommunityView::loadFeedRows (bool following, bool mine)
{
    const auto who = mine ? (userFilter.isNotEmpty() ? userFilter : me().id) : juce::String();
    const bool own = mine && who == me().id;
    auto args = obj ({ { "following_only", following }, { "n", 30 } });
    if (who.isNotEmpty()) args.getDynamicObject()->setProperty ("only_user", who);
    juce::Component::SafePointer<CommunityView> sp (this);
    const int gen = generation;
    rpc ("feed", args, [sp, gen, following, own] (const Result& r) {
        if (! sp || sp->generation != gen) return;
        if (! r.ok()) { sp->setStatus (r.error, true); return; }
        sp->setStatus (juce::String (r.json.size()) + (r.json.size() == 1 ? " song" : " songs"));
        if (r.json.size() == 0)
        {
            auto e = std::make_unique<TextRow> ("Nothing here yet",
                following ? "Follow people (the ... button on a song, or their @name) to see their songs here."
                          : own ? "Publish your first song with the button above." : "Be the first: publish a song.");
            e->card = false;
            sp->addRow (std::move (e), 70);
        }
        if (auto* a = r.json.getArray())
            for (auto& s : *a) sp->addRow (std::make_unique<SongRow> (*sp, s), 116);
            sp->fillAvatars();
    });
}

void CommunityView::loadShared()
{
    title.setText ("Shared songs", juce::dontSendNotification);
    const auto pid = juce::String (st.songTag ("cloudProject"));
    if (pid.isNotEmpty())
    {
        auto top = std::make_unique<TextRow> ("Open now: \"" + juce::String (st.songTag ("cloudTitle")) + "\", from version " + juce::String (st.songTag ("cloudVersion")),
                                              "Made changes? Send them as the next version; everyone on the song can open it. Earlier versions stay.");
        top->headColour = col::play;
        top->add ("Send my changes...", [this] { sendChanges(); }, 150);
        addRow (std::move (top), 78);
    }
    else
    {
        auto top = std::make_unique<TextRow> ("Make a song together",
                                              "Shares the open song (\"" + juce::File (st.projectPath()).getFileNameWithoutExtension()
                                                  + "\") with people you choose. Each of you opens it, adds parts, and sends your changes as a new version.");
        top->add ("Share the open song...", [this] { shareOpenSong(); }, 170);
        addRow (std::move (top), 78);
    }
    setStatus ("Loading...");
    juce::Component::SafePointer<CommunityView> sp (this);
    get ("projects?select=id,title,owner,updated_at,project_members(role,user_id,profiles(username)),"
         "project_versions(n,note,created_at,size_bytes,pack_path,profiles(username))&order=updated_at.desc",
         [sp, gen = generation] (const Result& r) {
             if (! sp || sp->generation != gen) return;
             if (! r.ok()) { sp->setStatus (r.error, true); return; }
             sp->setStatus (juce::String (r.json.size()) + " shared songs");
             if (auto* a = r.json.getArray())
                 for (auto& p : *a) sp->addRow (std::make_unique<ProjectRow> (*sp, p), 100);
         });
}

void CommunityView::shareOpenSong()
{
    if (host.saveSong && ! host.saveSong()) { problem ("Save first", "Save the song first (Menu > Save), then share it."); return; }
    const auto name = juce::File (st.projectPath()).getFileNameWithoutExtension();
    Ask::show ("Share \"" + name + "\" to make it together",
               "Uploads the song with all its tracks (recordings are compressed without losing quality). Then add people by username.",
               { { "title", "Title", name }, { "who", "Add people now (usernames, separated by commas; optional)", "" } }, "Share",
               [this] (auto f) {
        const auto t = f["title"].trim().isEmpty() ? juce::String ("Untitled") : f["title"].trim();
        auto pack = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("share", ".roomtonepack", false);
        juce::MouseCursor::showWaitCursor();
        const bool packed = st.exportPack (pack.getFullPathName().toStdString(), nullptr, true);
        juce::MouseCursor::hideWaitCursor();
        if (! packed) { problem ("Couldn't share", "The song couldn't be packed."); return; }
        if (pack.getSize() > 50 * 1024 * 1024)
        {
            problem ("Too big to share", "This song is " + juce::File::descriptionOfSizeInBytes (pack.getSize()) + " packed; the free server takes "
                     "50 MB a file. Trim long recordings, or bounce some tracks, then try again.");
            pack.deleteFile();
            return;
        }
        setStatus ("Sharing...");
        juce::Component::SafePointer<CommunityView> sp (this);
        auto body = obj ({ { "owner", me().id }, { "title", t }, { "bpm", st.tempo() } });
        const auto people = juce::StringArray::fromTokens (f["who"], ",", "");
        post ("projects", body, [sp, pack, t, people] (const Result& r) {
            if (! sp) return;
            if (! r.ok() || r.json.size() == 0) { sp->setStatus (r.error, true); pack.deleteFile(); return; }
            const auto pid = r.json[0]["id"].toString();
            const auto path = pid + "/" + uuid() + ".roomtonepack";
            upload ("projects", path, pack, "application/zip", [sp, pack, pid, path, t, people] (const Result& u) {
                const auto size = pack.getSize();
                pack.deleteFile();
                if (! sp) return;
                if (! u.ok()) { sp->setStatus (u.error, true); return; }
                rpc ("add_version", obj ({ { "p", pid }, { "pack", path }, { "size_bytes", (juce::int64) size }, { "note", "First version" } }),
                     [sp, pid, t, people] (const Result& v) {
                         if (! sp) return;
                         if (! v.ok()) { sp->setStatus (v.error, true); return; }
                         sp->st.setSongTag ("cloudProject", pid.toStdString());
                         sp->st.setSongTag ("cloudVersion", v.json.toString().toStdString());
                         sp->st.setSongTag ("cloudTitle", t.toStdString());
                         if (sp->host.saveSong) sp->host.saveSong();
                         for (auto who : people)
                             if (who.trim().isNotEmpty())
                                 rpc ("add_member", obj ({ { "p", pid }, { "who", who.trim().trimCharactersAtStart ("@") }, { "as_role", "editor" } }),
                                      [who] (const Result& a) { if (! a.ok()) problem ("Couldn't add " + who.trim(), a.error); });
                         sp->setStatus ("Shared");
                         sp->showPage (shared);
                     });
            }, [sp] (float p) { if (sp) sp->setStatus ("Uploading " + juce::String (juce::roundToInt (p * 100)) + "%"); });
        });
    });
}

void CommunityView::sendChanges()
{
    const auto pid = juce::String (st.songTag ("cloudProject"));
    const int base = juce::String (st.songTag ("cloudVersion")).getIntValue();
    if (pid.isEmpty()) return;
    if (host.saveSong && ! host.saveSong()) { problem ("Save first", "Save the song first, then send your changes."); return; }
    juce::Component::SafePointer<CommunityView> sp (this);
    get ("project_versions?select=n,profiles(username)&project_id=eq." + pid + "&order=n.desc&limit=1", [sp, pid, base] (const Result& r) {
        if (! sp) return;
        if (! r.ok()) { problem ("Couldn't check the song", r.error); return; }
        const int latest = r.json.size() ? (int) r.json[0]["n"] : 0;
        juce::String text = "A short note for the others (what you changed):";
        if (latest > base)
            text = "Heads up: @" + r.json[0]["profiles"]["username"].toString() + " sent version " + juce::String (latest)
                 + " after the one you opened (" + juce::String (base) + "). Yours becomes version " + juce::String (latest + 1)
                 + " and theirs stays in Versions; open it to combine parts if you need to.\n\n" + text;
        Ask::show ("Send my changes", text, { { "note", "Note", "" } }, "Send", [sp, pid, base] (auto f) {
            if (! sp) return;
            auto pack = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("send", ".roomtonepack", false);
            juce::MouseCursor::showWaitCursor();
            const bool ok = sp->st.exportPack (pack.getFullPathName().toStdString(), nullptr, true);
            juce::MouseCursor::hideWaitCursor();
            if (! ok) { problem ("Couldn't send", "The song couldn't be packed."); return; }
            const auto path = pid + "/" + uuid() + ".roomtonepack";
            const auto note = f["note"].trim();
            upload ("projects", path, pack, "application/zip", [sp, pack, pid, path, note, base] (const Result& u) {
                const auto size = pack.getSize();
                pack.deleteFile();
                if (! sp) return;
                if (! u.ok()) { sp->setStatus (u.error, true); problem ("Couldn't send", u.error); return; }
                rpc ("add_version", obj ({ { "p", pid }, { "pack", path }, { "size_bytes", (juce::int64) size }, { "note", note }, { "base", base } }),
                     [sp] (const Result& v) {
                         if (! sp) return;
                         if (! v.ok()) { problem ("Couldn't send", v.error); return; }
                         sp->st.setSongTag ("cloudVersion", v.json.toString().toStdString());
                         if (sp->host.saveSong) sp->host.saveSong();
                         sp->setStatus ("Sent as version " + v.json.toString());
                         sp->refresh();
                     });
            }, [sp] (float p) { if (sp) sp->setStatus ("Uploading " + juce::String (juce::roundToInt (p * 100)) + "%"); });
        });
    });
}

void CommunityView::publish()
{
    if (host.saveSong && ! host.saveSong()) { problem ("Save first", "Save the song first (Menu > Save), then publish it."); return; }
    const auto name = juce::File (st.projectPath()).getFileNameWithoutExtension();
    const auto remixOf = juce::String (st.songTag ("remixOf"));
    Ask::show ("Publish \"" + name + "\"",
               "Everyone in the community can listen to it. It's a mixdown of the whole song (compressed, about 1 MB a minute)."
               + juce::String (remixOf.isNotEmpty() ? "\n\nThis is a remix: it shows which song it came from." : ""),
               { { "title", "Title", name }, { "description", "About it (optional)", "", false, true },
                 { "tags", "Tags, separated by commas (optional)", "" },
                 { "remix", "Let people remix it (shares its tracks too)", "0", false, false, true },
                 { "cover", "Add an album cover (pick a picture after it's published)", "1", false, false, true } },
               "Publish", [this, remixOf] (auto f) {
        const auto t = f["title"].trim().isEmpty() ? juce::String ("Untitled") : f["title"].trim().substring (0, 100);
        const bool remixable = f["remix"] == "1";
        const bool wantCover = f["cover"] == "1";
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
        auto ogg = tmp.getNonexistentChildFile ("publish", ".ogg", false);
        auto pack = tmp.getNonexistentChildFile ("publish", ".roomtonepack", false);
        double secs = 0;
        setStatus ("Mixing down...");
        juce::MouseCursor::showWaitCursor();
        bool ok = st.renderToOgg (ogg.getFullPathName().toStdString(), &secs);
        if (ok && remixable) ok = st.exportPack (pack.getFullPathName().toStdString(), nullptr, true);
        juce::MouseCursor::hideWaitCursor();
        if (! ok || secs < 0.5) { setStatus ({}); problem ("Couldn't publish", secs < 0.5 ? "The song is silent or empty." : "The mixdown failed."); return; }
        if (remixable && pack.getSize() > 50 * 1024 * 1024)
        {
            problem ("Too big to share its tracks", "Packed with its tracks it's " + juce::File::descriptionOfSizeInBytes (pack.getSize())
                     + " (the free server takes 50 MB). Publish without remixing, or trim the recordings.");
            ogg.deleteFile(); pack.deleteFile(); setStatus ({});
            return;
        }
        juce::StringArray tags;
        for (auto tg : juce::StringArray::fromTokens (f["tags"], ",#", ""))
            if (tg.trim().isNotEmpty() && tags.size() < 10) tags.add (tg.trim().toLowerCase().substring (0, 30));
        juce::Array<juce::var> tagVars;
        for (auto& tg : tags) tagVars.add (tg);
        const auto base = me().id + "/" + uuid();
        auto body = obj ({ { "owner", me().id }, { "title", t }, { "description", f["description"].trim().substring (0, 2000) },
                           { "tags", tagVars }, { "audio_path", base + ".ogg" }, { "duration_s", secs }, { "bpm", st.tempo() },
                           { "allow_remix", remixable } });
        if (remixable) body.getDynamicObject()->setProperty ("project_path", base + ".roomtonepack");
        if (remixOf.isNotEmpty()) body.getDynamicObject()->setProperty ("remix_of", remixOf);
        juce::Component::SafePointer<CommunityView> sp (this);
        auto insertRow = [sp, body, wantCover] {
            post ("songs", body, [sp, wantCover] (const Result& r) {
                if (! sp) return;
                if (! r.ok()) { sp->setStatus (r.error, true); problem ("Couldn't publish", r.error); return; }
                sp->setStatus ("Published");
                sp->showPage (mySongs);
                if (wantCover && r.json.size() > 0) sp->chooseCover (r.json[0]["id"].toString());
            });
        };
        upload ("songs", base + ".ogg", ogg, "audio/ogg", [sp, ogg, pack, base, remixable, insertRow] (const Result& u) {
            ogg.deleteFile();
            if (! sp) { pack.deleteFile(); return; }
            if (! u.ok()) { pack.deleteFile(); sp->setStatus (u.error, true); problem ("Couldn't publish", u.error); return; }
            if (! remixable) { insertRow(); return; }
            upload ("songs", base + ".roomtonepack", pack, "application/zip", [sp, pack, insertRow] (const Result& u2) {
                pack.deleteFile();
                if (! sp) return;
                if (! u2.ok()) { sp->setStatus (u2.error, true); problem ("Couldn't publish", u2.error); return; }
                insertRow();
            }, [sp] (float p) { if (sp) sp->setStatus ("Uploading the tracks " + juce::String (juce::roundToInt (p * 100)) + "%"); });
        }, [sp] (float p) { if (sp) sp->setStatus ("Uploading " + juce::String (juce::roundToInt (p * 100)) + "%"); });
    });
}

void CommunityView::loadInvites()
{
    title.setText ("Invites", juce::dontSendNotification);
    auto top = std::make_unique<TextRow> ("Invite a friend", "Makes a one-use code (good for 30 days). Send it with the text it gives you.");
    top->add ("Make an invite code...", [this] {
        Ask::show ("Invite a friend", "Who is it for? (only you see this)", { { "note", "Name", "" } }, "Make code", [this] (auto f) {
            juce::Component::SafePointer<CommunityView> sp (this);
            rpc ("create_invite", obj ({ { "for_whom", f["note"].trim() } }), [sp] (const Result& r) {
                if (! r.ok()) { problem ("Couldn't make one", r.error); return; }
                const auto code = r.json.toString();
                juce::String text = "Join me on Roomtone!\n1. Get Roomtone: https://github.com/gcda3rd-coder/roomtone (Downloads)\n"
                                    "2. Open it: Menu > Community > \"New here? Create an account\"\n3. Invite code: " + code;
                if (! builtInServer())
                    text << "\n4. If it asks for the server: " << serverUrl() << "\n   key: " << serverKey();
                juce::SystemClipboard::copyTextToClipboard (text);
                info ("Invite code: " + code, "Copied to the clipboard, ready to paste into a message:\n\n" + text);
                if (sp) sp->refresh();
            });
        });
    }, 180);
    addRow (std::move (top), 70);
    setStatus ("Loading...");
    juce::Component::SafePointer<CommunityView> sp (this);
    get ("invites?select=code,note,uses,max_uses,expires_at,created_at&order=created_at.desc", [sp, gen = generation] (const Result& r) {
        if (! sp || sp->generation != gen) return;
        if (! r.ok()) { sp->setStatus (r.error, true); return; }
        sp->setStatus ({});
        if (auto* a = r.json.getArray())
            for (auto& i : *a)
            {
                const bool used = (int) i["uses"] >= (int) i["max_uses"];
                const bool expired = juce::Time::fromISO8601 (i["expires_at"].toString()) < juce::Time::getCurrentTime();
                auto row = std::make_unique<TextRow> (i["code"].toString() + (i["note"].toString().isNotEmpty() ? "   for " + i["note"].toString() : juce::String()),
                    used ? juce::String ("Used") : expired ? juce::String ("Expired")
                         : "Not used yet - good until " + juce::Time::fromISO8601 (i["expires_at"].toString()).formatted ("%d %b"));
                row->headColour = used || expired ? col::dim : col::text;
                if (! used && ! expired)
                {
                    const auto code = i["code"].toString();
                    row->add ("Copy", [code] { juce::SystemClipboard::copyTextToClipboard (code); });
                }
                sp->addRow (std::move (row), 62);
            }
    });
}

void CommunityView::fillAvatars()
{
    juce::StringArray owners, songs;
    for (auto* c : rows)
        if (auto* sr = dynamic_cast<SongRow*> (c)) { owners.addIfNotAlreadyThere (sr->song["owner"].toString()); songs.addIfNotAlreadyThere (sr->id); }
    owners.removeEmptyStrings();
    songs.removeEmptyStrings();
    if (owners.isEmpty()) return;
    juce::Component::SafePointer<CommunityView> sp (this);
    get ("songs?select=id,cover_path&cover_path=not.is.null&id=in.(" + songs.joinIntoString (",") + ")", [sp] (const Result& r) {
        if (! sp || ! r.ok()) return;
        if (auto* a = r.json.getArray())
            for (auto& c : *a)
            {
                const auto sid = c["id"].toString();
                imageFor ("songs", c["cover_path"].toString(), [sp, sid] (juce::Image img) {
                    if (! sp) return;
                    for (auto* row : sp->rows)
                        if (auto* sr = dynamic_cast<SongRow*> (row); sr && sr->id == sid) { sr->cover = img; sr->resized(); sr->repaint(); }
                });
            }
    });
    get ("profiles?select=id,avatar_path&avatar_path=not.is.null&id=in.(" + owners.joinIntoString (",") + ")", [sp] (const Result& r) {
        if (! sp || ! r.ok()) return;
        if (auto* a = r.json.getArray())
            for (auto& p : *a)
            {
                const auto who = p["id"].toString();
                avatarFor (p["avatar_path"].toString(), [sp, who] (juce::Image img) {
                    if (! sp) return;
                    for (auto* c : sp->rows)
                        if (auto* sr = dynamic_cast<SongRow*> (c); sr && sr->song["owner"].toString() == who) { sr->avatar = img; sr->repaint(); }
                });
            }
    });
}

// an album cover for one of your songs: the middle of the picture, 600 x 600, in the songs bucket under your id
void CommunityView::chooseCover (const juce::String& songId)
{
    chooser = std::make_unique<juce::FileChooser> ("Choose an album cover", juce::File::getSpecialLocation (juce::File::userPicturesDirectory),
                                                   "*.jpg;*.jpeg;*.png;*.gif;*.bmp");
    juce::Component::SafePointer<CommunityView> sp (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [sp, songId] (const juce::FileChooser& fc) {
        const auto src = fc.getResult();
        if (! sp || ! src.existsAsFile()) return;
        const auto pic = squarePicture (src, 600);
        if (! pic.existsAsFile()) { problem ("Can't use this picture", "Roomtone reads JPEG, PNG, GIF and BMP pictures."); return; }
        sp->setStatus ("Uploading the cover...", false);
        const auto path = me().id + "/" + uuid() + "-cover.jpg";
        get ("songs?select=cover_path&id=eq." + songId, [sp, pic, path, songId] (const Result& old) {
            const auto before = old.ok() && old.json.size() > 0 ? old.json[0]["cover_path"].toString() : juce::String();
            upload ("songs", path, pic, "image/jpeg", [sp, pic, path, before, songId] (const Result& up) {
                pic.deleteFile();
                if (! up.ok()) { problem ("Couldn't upload it", up.error); if (sp) sp->setStatus ({}, false); return; }
                patch ("songs?id=eq." + songId, obj ({ { "cover_path", path } }), [sp, before, path] (const Result& res) {
                    if (! res.ok()) { problem ("Couldn't save the cover", res.error); return; }
                    if (before.isNotEmpty() && before != path) removeFile ("songs", before, [] (const Result&) {});
                    if (sp) { sp->setStatus ({}, false); sp->refresh(); }
                });
            });
        });
    });
}

// a new profile picture: the middle of the picture you choose, 256 x 256, in the avatars bucket under your id
void CommunityView::changePicture()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a profile picture", juce::File::getSpecialLocation (juce::File::userPicturesDirectory),
                                                   "*.jpg;*.jpeg;*.png;*.gif;*.bmp");
    juce::Component::SafePointer<CommunityView> sp (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [sp] (const juce::FileChooser& fc) {
        const auto src = fc.getResult();
        if (! sp || ! src.existsAsFile()) return;
        const auto pic = squarePicture (src);
        if (! pic.existsAsFile()) { problem ("Can't use this picture", "Roomtone reads JPEG, PNG, GIF and BMP pictures."); return; }
        sp->setStatus ("Uploading your picture...", false);
        const auto path = me().id + "/" + uuid() + ".jpg";
        get ("profiles?select=avatar_path&id=eq." + me().id, [sp, pic, path] (const Result& old) {
            const auto before = old.ok() && old.json.size() > 0 ? old.json[0]["avatar_path"].toString() : juce::String();
            upload ("avatars", path, pic, "image/jpeg", [sp, pic, path, before] (const Result& up) {
                pic.deleteFile();
                if (! up.ok()) { problem ("Couldn't upload it", up.error); if (sp) sp->setStatus ({}, false); return; }
                patch ("profiles?id=eq." + me().id, obj ({ { "avatar_path", path } }), [sp, path, before] (const Result& res) {
                    if (! res.ok()) { problem ("Couldn't save", res.error); return; }
                    if (before.isNotEmpty() && before != path) removeFile ("avatars", before, [] (const Result&) {});
                    if (sp) { sp->setStatus ({}, false); sp->refresh(); }
                });
            });
        });
    });
}

void CommunityView::loadProfile()
{
    title.setText ("Profile", juce::dontSendNotification);
    juce::Component::SafePointer<CommunityView> sp (this);
    get ("profiles?select=username,display_name,bio,created_at,avatar_path&id=eq." + me().id, [sp, gen = generation] (const Result& r) {
        if (! sp || sp->generation != gen) return;
        if (! r.ok() || r.json.size() == 0) { sp->setStatus (r.error, true); return; }
        auto p = r.json[0];
        auto row = std::make_unique<TextRow> ("@" + p["username"].toString() + "   " + p["display_name"].toString(),
                                              (p["bio"].toString().isEmpty() ? juce::String ("No bio yet.") : p["bio"].toString())
                                                  + "\nMember since " + juce::Time::fromISO8601 (p["created_at"].toString()).formatted ("%B %Y"));
        row->headSize = 19;
        row->showAvatar = true;
        juce::Component::SafePointer<TextRow> rp (row.get());
        avatarFor (p["avatar_path"].toString(), [rp] (juce::Image img) { if (rp) { rp->avatar = img; rp->repaint(); } });
        row->add ("Picture...", [sp] { if (sp) sp->changePicture(); });
        row->add ("Edit...", [sp, p] {
            Ask::show ("Your profile", {}, { { "name", "Name shown", p["display_name"].toString() }, { "bio", "About you", p["bio"].toString(), false, true } },
                       "Save", [sp] (auto f) {
                patch ("profiles?id=eq." + me().id, obj ({ { "display_name", f["name"].trim().substring (0, 60) }, { "bio", f["bio"].trim().substring (0, 500) } }),
                       [sp] (const Result& res) { if (! res.ok()) problem ("Couldn't save", res.error); if (sp) sp->refresh(); });
            });
        });
        row->add ("Sign out", [] { signOut(); });
        sp->addRow (std::move (row), 96);
        // followers / following
        get ("follows?select=follower,followee&or=(follower.eq." + me().id + ",followee.eq." + me().id + ")", [sp] (const Result& fr) {
            if (! sp || ! fr.ok()) return;
            int followers = 0, following = 0;
            if (auto* a = fr.json.getArray())
                for (auto& f : *a) (f["follower"].toString() == me().id ? following : followers)++;
            auto c = std::make_unique<TextRow> (juce::String (followers) + " followers  -  following " + juce::String (following), juce::String());
            c->card = false;
            sp->addRow (std::move (c), 40);
        });
        get ("blocks?select=blocked,profiles!blocks_blocked_fkey(username)", [sp] (const Result& br) {
            if (! sp || ! br.ok()) return;
            if (auto* a = br.json.getArray())
                for (auto& b : *a)
                {
                    auto row = std::make_unique<TextRow> ("Blocked: @" + b["profiles"]["username"].toString(), juce::String());
                    const auto who = b["blocked"].toString();
                    row->add ("Unblock", [sp, who] { del ("blocks?blocker=eq." + me().id + "&blocked=eq." + who, [sp] (const Result&) { if (sp) sp->refresh(); }); });
                    sp->addRow (std::move (row), 52);
                }
        });
        if (me().admin)
            get ("reports?select=id,reason,created_at,song_id,songs(title),reporter:profiles!reports_reporter_fkey(username)&resolved=eq.false&order=created_at.desc",
                 [sp] (const Result& rr) {
                     if (! sp || ! rr.ok()) return;
                     auto h = std::make_unique<TextRow> ("Reports to look at (admin): " + juce::String (rr.json.size()), juce::String());
                     h->card = false;
                     sp->addRow (std::move (h), 40);
                     if (auto* a = rr.json.getArray())
                         for (auto& rep : *a)
                         {
                             auto row = std::make_unique<TextRow> ("\"" + rep["songs"]["title"].toString() + "\" - reported by @" + rep["reporter"]["username"].toString(),
                                                                   rep["reason"].toString() + "  (" + ago (rep["created_at"]) + ")");
                             const auto rid = rep["id"].toString(), song = rep["song_id"].toString();
                             auto resolve = [sp, rid] { patch ("reports?id=eq." + rid, obj ({ { "resolved", true } }), [sp] (const Result&) { if (sp) sp->refresh(); }); };
                             row->add ("Dismiss", resolve, 90);
                             if (song.isNotEmpty())
                                 row->add ("Hide song", [song, resolve] { patch ("songs?id=eq." + song, obj ({ { "hidden", true } }), [resolve] (const Result& res) {
                                     if (res.ok()) resolve(); else problem ("Couldn't hide it", res.error); }); }, 100);
                             sp->addRow (std::move (row), 70);
                         }
                 });
    });
    setStatus ({});
}


// ============================================================================ short videos

namespace {
    juce::String mmssShort (double s) { return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2); }
    juce::File videoCache (const juce::String& id) { return cacheFolder().getChildFile ("videos").getChildFile (id + ".mp4"); }

    // watched once, kept on this computer: replays don't use the server's monthly allowance
    void watchVideo (const juce::String& id, const juce::String& path)
    {
        auto f = videoCache (id);
        if (f.existsAsFile() && f.getSize() > 0) { video::play (f); return; }
        download ("videos", path, f, [id, f] (const Result& r) {
            if (! r.ok()) { f.deleteFile(); problem ("Couldn't get the video", r.error); return; }
            rpc ("count_video_view", obj ({ { "video", id } }), [] (const Result&) {});
            video::play (f);
        });
    }

    void removeVideo (const juce::String& id, const juce::String& path, std::function<void()> then)
    {
        removeFile ("videos", path, [id, then] (const Result&) {
            del ("videos?id=eq." + id, [id, then] (const Result& r) {
                if (! r.ok()) problem ("Couldn't remove it", r.error);
                videoCache (id).deleteFile();
                if (then) then();
            });
        });
    }
}

void CommunityView::loadVideos()
{
    title.setText ("Videos", juce::dontSendNotification);
    juce::Component::SafePointer<CommunityView> sp (this);
    const int gen = generation;
    // expired ones (yours, or everyone's for the admin): their files go from the server
    rpc ("expired_videos", {}, [] (const Result& r) {
        if (auto* a = r.ok() ? r.json.getArray() : nullptr)
            for (auto& v : *a) removeVideo (v["id"].toString(), v["video_path"].toString(), {});
    });
    rpc ("video_usage", {}, [sp, gen] (const Result& u) {
        if (! sp || sp->generation != gen) return;
        const auto row0 = u.ok() && u.json.size() > 0 ? u.json[0] : juce::var();
        const bool open = row0.isObject() && (bool) row0["uploads_open"];
        auto top = std::make_unique<TextRow> ("Short videos",
            "Up to 30 seconds. They're kept for 30 days. Anything reported is hidden right away until the admin looks at it."
            + juce::String (open ? "" : "\nPosting is paused for now (the community's free allowance is nearly used up this month)."));
        auto* b = top->add ("Post a video...", [sp] { if (sp) sp->postVideo(); }, 140);
        b->setEnabled (open);
        sp->addRow (std::move (top), 84);
        if (me().admin && row0.isObject())
        {
            const float st = (float) (double) row0["storage_mb"], sl = (float) (double) row0["storage_limit_mb"];
            const float mo = (float) (double) row0["month_mb"], ml = (float) (double) row0["month_limit_mb"];
            const bool paused = (bool) row0["paused"];
            auto adm = std::make_unique<TextRow> ("Admin: videos",
                "Stored: " + juce::String (st, 0) + " of " + juce::String (sl, 0) + " MB.   Streamed this month: about " + juce::String (mo, 0)
                + " of " + juce::String (ml, 0) + " MB.   Uploads pause by themselves near either limit, so the free plan never runs out.");
            adm->add (paused ? "Resume uploads" : "Pause uploads", [sp, paused] {
                patch ("community_settings?key=eq.videos_paused", obj ({ { "value", ! paused } }), [sp] (const Result& r) {
                    if (! r.ok()) problem ("Couldn't change it", r.error); if (sp) sp->refresh(); });
            }, 130);
            adm->add ("Approval...", [sp] {
                get ("community_settings?key=eq.videos_need_approval&select=value", [sp] (const Result& r) {
                    const bool on = r.ok() && r.json.size() > 0 && (bool) r.json[0]["value"];
                    Ask::show ("New videos", "Should new videos wait for you to approve them before others see them?",
                               { { "on", "New videos wait for my approval", on ? "1" : "", false, false, true } }, "Save", [sp] (auto f) {
                        patch ("community_settings?key=eq.videos_need_approval", obj ({ { "value", f["on"] == "1" } }), [sp] (const Result& r2) {
                            if (! r2.ok()) problem ("Couldn't change it", r2.error); if (sp) sp->refresh(); });
                    });
                });
            }, 110);
            adm->add ("Review...", [sp] { if (sp) sp->reviewVideos(); }, 100);
            sp->addRow (std::move (adm), 84);
        }
        get ("videos?select=id,owner,title,description,video_path,duration_s,views,created_at,expires_at,approved,hidden,profiles(username)"
             "&order=created_at.desc&limit=60", [sp, gen] (const Result& r) {
            if (! sp || sp->generation != gen) return;
            if (! r.ok()) { sp->setStatus (r.error, true); return; }
            sp->setStatus (juce::String (r.json.size()) + (r.json.size() == 1 ? " video" : " videos"));
            if (r.json.size() == 0)
            {
                auto e = std::make_unique<TextRow> ("No videos yet", "Post the first one: a clip of you playing, singing, or a sneak peek of a song.");
                e->card = false;
                sp->addRow (std::move (e), 70);
            }
            if (auto* a = r.json.getArray())
                for (auto& v : *a)
                {
                    const auto id = v["id"].toString(), path = v["video_path"].toString();
                    const bool mine = v["owner"].toString() == me().id;
                    const double daysLeft = (juce::Time::fromISO8601 (v["expires_at"].toString()) - juce::Time::getCurrentTime()).inDays();
                    juce::String line = "@" + v["profiles"]["username"].toString() + "  -  " + mmssShort ((double) v["duration_s"]) + "  -  "
                                      + v["views"].toString() + " views  -  " + ago (v["created_at"]) + "  -  "
                                      + juce::String (juce::jmax (0, (int) std::ceil (daysLeft))) + " days left";
                    if (! (bool) v["approved"]) line << "  -  waiting for approval";
                    if ((bool) v["hidden"]) line << "  -  hidden (reported)";
                    if (v["description"].toString().isNotEmpty()) line << "\n" << v["description"].toString();
                    auto row = std::make_unique<TextRow> (v["title"].toString(), line);
                    row->add ("Watch", [id, path] { watchVideo (id, path); }, 90);
                    if (mine || me().admin)
                        row->add ("Delete", [sp, id, path] {
                            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Delete this video?", "It's removed for everyone.",
                                "Delete", "Cancel", nullptr, juce::ModalCallbackFunction::create ([sp, id, path] (int ok) {
                                    if (ok) removeVideo (id, path, [sp] { if (sp) sp->refresh(); }); }));
                        }, 80);
                    if (! mine)
                        row->add ("Report", [sp, id] {
                            Ask::show ("Report this video", "What's wrong with it? It's hidden right away until the admin looks.",
                                       { { "why", "Reason", "" } }, "Report", [sp, id] (auto f) {
                                const auto why = f["why"].trim().isEmpty() ? juce::String ("Reported") : f["why"].trim();
                                post ("reports", obj ({ { "reporter", me().id }, { "video_id", id }, { "reason", why } }), [sp] (const Result& r2) {
                                    if (! r2.ok()) problem ("Couldn't report it", r2.error);
                                    else info ("Thanks", "It's hidden now, and the admin will look at it.");
                                    if (sp) sp->refresh();
                                }, false);
                            });
                        }, 80);
                    sp->addRow (std::move (row), v["description"].toString().isNotEmpty() ? 92 : 74);
                }
        });
    });
}

void CommunityView::postVideo()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a video (up to 30 seconds)",
                                                   juce::File::getSpecialLocation (juce::File::userMoviesDirectory), "*.mp4;*.mov;*.m4v");
    juce::Component::SafePointer<CommunityView> sp (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [sp] (const juce::FileChooser& fc) {
        const auto f = fc.getResult();
        if (! sp || ! f.existsAsFile()) return;
        const double secs = video::durationSeconds (f);
        if (secs <= 0) { problem ("Can't use this video", "Roomtone reads MP4 and MOV videos (from phones and most cameras)."); return; }
        if (secs > video::kMaxSeconds)
        {
            problem ("That's " + mmssShort (secs) + " long", "Videos can be up to 30 seconds. Trim it first (the Photos app or your phone can), then post it.");
            return;
        }
        Ask::show ("Post a video", mmssShort (secs) + " long. It's kept for 30 days.",
                   { { "title", "Title", f.getFileNameWithoutExtension() }, { "about", "About it (optional)", "", false, true } }, "Post",
                   [sp, f, secs] (auto fields) {
            if (! sp) return;
            const auto titleText = fields["title"].trim().isEmpty() ? f.getFileNameWithoutExtension() : fields["title"].trim();
            const auto about = fields["about"].trim();
            auto send = [sp, titleText, about, secs] (const juce::File& clip, bool temporary) {
                if (! sp) return;
                if (clip.getSize() > video::kMaxBytes)
                {
                    if (temporary) clip.deleteFile();
                    problem ("Still too big", "It needs to be under 8 MB. Export it at 720p (or smaller) and try again.");
                    return;
                }
                const auto path = me().id + "/" + uuid() + ".mp4";
                sp->setStatus ("Uploading the video...");
                upload ("videos", path, clip, "video/mp4", [sp, clip, temporary, path, titleText, about, secs] (const Result& u) {
                    if (temporary) clip.deleteFile();
                    if (! u.ok()) { if (sp) sp->setStatus ({}); problem ("Couldn't upload it", u.error); return; }
                    post ("videos", obj ({ { "owner", me().id }, { "title", titleText.substring (0, 100) }, { "description", about.substring (0, 500) },
                                           { "video_path", path }, { "duration_s", secs }, { "size_bytes", (int) clip.getSize() } }),
                          [sp, path] (const Result& r) {
                        if (! r.ok()) { removeFile ("videos", path, [] (const Result&) {}); problem ("Couldn't post it", r.error); }
                        if (sp) { sp->setStatus ({}); sp->refresh(); }
                    }, false);
                }, [sp] (float p) { if (sp) sp->setStatus ("Uploading the video... " + juce::String (juce::roundToInt (p * 100)) + "%"); });
            };
            const bool small = f.getSize() <= video::kMaxBytes && f.hasFileExtension ("mp4");
            if (small && f.getSize() <= 5 * 1024 * 1024) { send (f, false); return; }
            if (! video::canCompress())
            {
                if (small) send (f, false);
                else problem ("Too big to post", "Videos need to be MP4 and under 8 MB. Export it at 720p (or smaller) as MP4 and try again.");
                return;
            }
            sp->setStatus ("Making the video smaller to share...");
            auto out = juce::File::createTempFile (".mp4");
            video::compress (f, out, [sp, send, out, f, small] (juce::String err) {
                if (sp) sp->setStatus ({});
                if (err.isNotEmpty())
                {
                    out.deleteFile();
                    if (small) send (f, false);
                    else problem ("Couldn't make it smaller", err + ". Export it at 720p as MP4 and try again.");
                    return;
                }
                send (out, true);
            });
        });
    });
}

void CommunityView::reviewVideos()
{
    clearRows();
    ++generation;
    title.setText ("Review videos", juce::dontSendNotification);
    juce::Component::SafePointer<CommunityView> sp (this);
    auto back = std::make_unique<TextRow> ("Reported and waiting videos", "Watch each one, then show it again or remove it for good.");
    back->add ("Back to videos", [sp] { if (sp) sp->refresh(); }, 140);
    addRow (std::move (back), 70);
    rpc ("videos_to_review", {}, [sp, gen = generation] (const Result& r) {
        if (! sp || sp->generation != gen) return;
        if (! r.ok()) { sp->setStatus (r.error, true); return; }
        sp->setStatus (r.json.size() == 0 ? juce::String ("Nothing to review") : juce::String (r.json.size()) + " to review");
        if (auto* a = r.json.getArray())
            for (auto& v : *a)
            {
                const auto id = v["id"].toString(), path = v["video_path"].toString();
                auto row = std::make_unique<TextRow> (v["title"].toString(), "@" + v["username"].toString() + "  -  "
                    + ((bool) v["hidden"] ? "Reported: " + v["reasons"].toString() : juce::String ("Waiting for approval")));
                row->add ("Watch", [id, path] { watchVideo (id, path); }, 80);
                row->add ("Show it", [sp, id] {
                    patch ("videos?id=eq." + id, obj ({ { "hidden", false }, { "approved", true } }), [sp, id] (const Result& r2) {
                        if (! r2.ok()) problem ("Couldn't", r2.error);
                        patch ("reports?video_id=eq." + id, obj ({ { "resolved", true } }), [sp] (const Result&) { if (sp) sp->reviewVideos(); });
                    });
                }, 90);
                row->add ("Remove", [sp, id, path] {
                    patch ("reports?video_id=eq." + id, obj ({ { "resolved", true } }), [sp, id, path] (const Result&) {
                        removeVideo (id, path, [sp] { if (sp) sp->reviewVideos(); }); });
                }, 90);
                sp->addRow (std::move (row), 74);
            }
    });
}


void CommunityView::addHeader (const juce::String& head, const juce::String& sub)
{
    auto h = std::make_unique<TextRow> (head, sub);
    h->card = false;
    addRow (std::move (h), 56);
}

// the home screen's sections, one after another (each waits for the one before, so they stay in order)
void CommunityView::loadHome (int step, bool following, bool mine)
{
    juce::Component::SafePointer<CommunityView> sp (this);
    const int gen = generation;
    auto next = [sp, gen, step, following, mine] { if (sp && sp->generation == gen) sp->loadHome (step + 1, following, mine); };
    auto alive = [sp, gen] { return sp != nullptr && sp->generation == gen; };
    auto songs = [sp] (const juce::var& list, int maxRows) {
        int n = 0;
        if (auto* a = list.getArray())
            for (auto& s : *a) if (n++ < maxRows) sp->addRow (std::make_unique<SongRow> (*sp, s), 116);
    };
    switch (step)
    {
        case 0:   // the weekly challenge
            get ("community_settings?key=eq.challenge&select=value", [=] (const Result& r) {
                if (! alive()) return;
                const auto c = r.ok() && r.json.size() > 0 ? r.json[0]["value"] : juce::var();
                const auto setIt = [sp] {
                    Ask::show ("Weekly challenge", "Give everyone something to make this week. Entries are songs with the challenge's tag.",
                               { { "title", "Title", "" }, { "about", "What to make", "", false, true }, { "tag", "Tag (one word)", "" } }, "Start it", [sp] (auto f) {
                        const auto tag = f["tag"].trim().removeCharacters (" #").toLowerCase();
                        const bool clear = f["title"].trim().isEmpty() || tag.isEmpty();
                        juce::var v = clear ? juce::var() : obj ({ { "title", f["title"].trim() }, { "about", f["about"].trim() }, { "tag", tag } });
                        patch ("community_settings?key=eq.challenge", obj ({ { "value", v } }), [sp] (const Result& r2) {
                            if (! r2.ok()) problem ("Couldn't set it", r2.error); if (sp) sp->refresh(); });
                    });
                };
                if (c.isObject() && c["title"].toString().isNotEmpty())
                {
                    const auto tag = c["tag"].toString();
                    auto row = std::make_unique<TextRow> (juce::String::fromUTF8 ("\xf0\x9f\x8f\x86 Weekly Challenge: ") + c["title"].toString(),
                        c["about"].toString() + "\nTo enter: publish a song with the tag #" + tag + ".");
                    row->headColour = juce::Colour (0xfff2a65a);
                    row->add ("Enter...", [sp] { if (sp) sp->publish(); }, 90);
                    row->add ("All entries", [sp, tag] { if (sp) sp->showTag (tag); }, 100);
                    if (me().admin) row->add ("Change...", setIt, 90);
                    sp->addRow (std::move (row), 92);
                    rpc ("browse", obj ({ { "tag", tag }, { "n", 3 } }), [=] (const Result& e) { if (! alive()) return; if (e.ok()) songs (e.json, 3); next(); });
                    return;
                }
                if (me().admin)
                {
                    auto row = std::make_unique<TextRow> (juce::String::fromUTF8 ("\xf0\x9f\x8f\x86 Weekly Challenge"),
                                                          "No challenge running. Start one: a theme for everyone to make a song about this week.");
                    row->add ("Start one...", setIt, 110);
                    sp->addRow (std::move (row), 80);
                }
                next();
            });
            return;
        case 1:   // from people you follow
            rpc ("feed", obj ({ { "following_only", true }, { "n", 3 } }), [=] (const Result& r) {
                if (! alive()) return;
                bool any = false;
                if (auto* a = r.ok() ? r.json.getArray() : nullptr)
                    for (auto& s : *a) if (s["owner"].toString() != me().id) any = true;
                if (any)
                {
                    sp->addHeader (juce::String::fromUTF8 ("\xf0\x9f\x91\xa5 From people you follow"), "Their latest songs.");
                    if (auto* a = r.json.getArray())
                        for (auto& s : *a) if (s["owner"].toString() != me().id) sp->addRow (std::make_unique<SongRow> (*sp, s), 116);
                }
                next();
            });
            return;
        case 2:   // open for remix
            rpc ("browse", obj ({ { "remixable", true }, { "n", 3 } }), [=] (const Result& r) {
                if (! alive()) return;
                if (r.ok() && r.json.size() > 0)
                {
                    sp->addHeader (juce::String::fromUTF8 ("\xf0\x9f\x8e\x9b Open for remix"), "Their makers share the tracks: press Remix to make your own version.");
                    songs (r.json, 3);
                }
                next();
            });
            return;
        case 3:   // latest videos
            get ("videos?select=id,title,video_path,duration_s,views,created_at,profiles(username)&order=created_at.desc&limit=2", [=] (const Result& r) {
                if (! alive()) return;
                if (r.ok() && r.json.size() > 0)
                {
                    sp->addHeader (juce::String::fromUTF8 ("\xf0\x9f\x8e\xac Latest videos"), "Short clips from the community.");
                    if (auto* a = r.json.getArray())
                        for (auto& v : *a)
                        {
                            const auto id = v["id"].toString(), path = v["video_path"].toString();
                            auto row = std::make_unique<TextRow> (v["title"].toString(), "@" + v["profiles"]["username"].toString() + "  -  "
                                + juce::String ((int) (double) v["duration_s"]) + " s  -  " + v["views"].toString() + " views  -  " + ago (v["created_at"]));
                            row->add ("Watch", [id, path] { watchVideo (id, path); }, 90);
                            row->add ("All videos", [sp] { if (sp) sp->showPage (videos); }, 100);
                            sp->addRow (std::move (row), 70);
                        }
                }
                next();
            });
            return;
        case 4:   // genres
            rpc ("top_tags", obj ({ { "n", 6 } }), [=] (const Result& r) {
                if (! alive()) return;
                if (r.ok() && r.json.size() > 0)
                {
                    auto row = std::make_unique<TextRow> (juce::String::fromUTF8 ("\xf0\x9f\x8f\xb7 Browse by genre"), "The tags people use most.");
                    if (auto* a = r.json.getArray())
                        for (int i = a->size(); --i >= 0;)   // buttons are laid out right to left
                        {
                            const auto tag = (*a)[i]["tag"].toString();
                            row->add ("#" + tag, [sp, tag] { if (sp) sp->showTag (tag); }, juce::jlimit (70, 130, 18 + tag.length() * 9));
                        }
                    sp->addRow (std::move (row), 70);
                }
                next();
            });
            return;
        case 5:   // creators to follow
            rpc ("suggested_creators", obj ({ { "n", 4 } }), [=] (const Result& r) {
                if (! alive()) return;
                if (r.ok() && r.json.size() > 0)
                {
                    sp->addHeader (juce::String::fromUTF8 ("\xe2\x9c\xa8 Creators to follow"), "Members who've been making music lately.");
                    if (auto* a = r.json.getArray())
                        for (auto& c : *a)
                        {
                            const auto uid = c["id"].toString(), name = c["username"].toString();
                            auto row = std::make_unique<TextRow> ("@" + name + (c["display_name"].toString().isNotEmpty() && c["display_name"].toString() != name
                                                                                ? "   " + c["display_name"].toString() : juce::String()),
                                c["songs"].toString() + " songs  -  " + c["followers"].toString() + " followers");
                            auto* fb = row->add ("Follow", {}, 90);
                            juce::Component::SafePointer<juce::TextButton> b (fb);
                            fb->onClick = [b, uid] {
                                post ("follows", obj ({ { "follower", me().id }, { "followee", uid } }), [b] (const Result& res) {
                                    if (! res.ok()) problem ("Couldn't follow", res.error); else if (b) { b->setButtonText ("Following"); b->setEnabled (false); } }, false);
                            };
                            row->add ("Songs", [sp, uid, name] { if (sp) sp->showUser (uid, name); }, 80);
                            sp->addRow (std::move (row), 64);
                        }
                }
                next();
            });
            return;
        default:
            addHeader (juce::String::fromUTF8 ("\xf0\x9f\x86\x95 Newest songs"), "Everyone's latest.");
            loadFeedRows (following, mine);
            return;
    }
}

void CommunityView::showTag (const juce::String& tag)
{
    ++generation;
    clearRows();
    title.setText ("#" + tag, juce::dontSendNotification);
    juce::Component::SafePointer<CommunityView> sp (this);
    auto back = std::make_unique<TextRow> ("Songs tagged #" + tag, "Newest first. Tag your own songs when you publish them.");
    back->add ("Back home", [sp] { if (sp) sp->showPage (feedAll); }, 110);
    addRow (std::move (back), 70);
    rpc ("browse", obj ({ { "tag", tag }, { "n", 50 } }), [sp, gen = generation] (const Result& r) {
        if (! sp || sp->generation != gen) return;
        if (! r.ok()) { sp->setStatus (r.error, true); return; }
        sp->setStatus (juce::String (r.json.size()) + (r.json.size() == 1 ? " song" : " songs"));
        if (auto* a = r.json.getArray())
            for (auto& s : *a) sp->addRow (std::make_unique<SongRow> (*sp, s), 116);
    });
}

} // namespace roomtone::ui
