// The Community screen: sign in (invite-only), the feed (everyone / people you follow), your songs, publishing,
// likes, comments, follows, songs shared for collaborating (versions), remixes, invites and your profile.
#pragma once
#include "Theme.h"
#include "Cloud.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>

namespace roomtone { class Studio; }

namespace roomtone::ui {

struct CommunityHost
{
    std::function<void (const juce::File&)> openSongFile;   // opens a .roomtone in the studio
    std::function<juce::File()> songsFolder;               // Documents/Roomtone
    std::function<bool()> saveSong;                        // saves the open song (false = not saved)
    std::function<void()> close;                           // back to the studio
    std::function<void (std::function<void()>)> confirmDiscard;   // asks about unsaved changes, then goes on
    std::function<void (const juce::String& projectId, const juce::String& title)> goLive;   // live co-editing
    std::function<void()> endLive;
    std::function<juce::String()> liveProject;             // the song we're live in ("" = none)
};

// plays community songs through the studio's audio output
class CommunityPlayer : private juce::Timer
{
public:
    explicit CommunityPlayer (Studio&);
    ~CommunityPlayer() override;
    void play (const juce::String& songId, const juce::File&);
    void stop();
    bool isPlaying (const juce::String& songId) const;
    double position() const;
    double length() const;
    void seek (double seconds);
    juce::String current() const { return songId; }
    std::function<void()> onChange;
private:
    void timerCallback() override { if (onChange) onChange(); }
    Studio& st;
    juce::AudioFormatManager formats;
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> reader;
    juce::AudioSourcePlayer out;
    bool attached = false;
    juce::String songId;
};

class CommunityView : public juce::Component
{
public:
    CommunityView (Studio&, CommunityHost);
    ~CommunityView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showPage (int page);
    void publish();     // the open song, as a finished song
    void shareOpenSong();   // the open song, for collaborating
    void sendChanges();     // your changes to a shared song, as a new version
    void refresh();
    void showUser (const juce::String& id, const juce::String& name);   // someone's songs

    enum Page { feedAll, feedFollowing, videos, mySongs, shared, invites, profile, numPages };

    Studio& st;
    CommunityHost host;
    CommunityPlayer player;
private:
    void rebuild();
    void showServerSetup();
    void showSignIn();
    void loadFeed (bool following, bool mine);
    void loadFeedRows (bool following, bool mine);
    void loadHome (int step, bool following, bool mine);   // the home screen's sections, in order
    void addHeader (const juce::String& head, const juce::String& sub);
    void showTag (const juce::String& tag);   // the songs (after Heat of the Day on the home screen)
    void loadShared();
    void loadVideos();
    void postVideo();
    void reviewVideos();   // the admin: reported and waiting videos
    std::unique_ptr<juce::FileChooser> chooser;
    void loadInvites();
    void loadProfile();
    void fillAvatars();       // profile pictures on the song rows
    void changePicture();
    void chooseCover (const juce::String& songId);   // an album cover for one of your songs
    void setStatus (const juce::String&, bool error = false);
    juce::Component* addRow (std::unique_ptr<juce::Component>, int height);
    void clearRows();

    int page = feedAll, generation = 0;
    juce::OwnedArray<juce::TextButton> nav;
    juce::TextButton back { "Back to the studio" };
    juce::Label title, status;
    juce::Viewport scroller;
    juce::Component list;
    juce::OwnedArray<juce::Component> rows;
    std::unique_ptr<juce::Component> form;   // sign in / server setup (instead of the list)
    juce::String lastFeedBefore, userFilter, userFilterName;
    friend struct SongRow;
    friend struct ProjectRow;
};

} // namespace roomtone::ui
