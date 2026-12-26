// Live co-editing: everyone who has the same shared song open and pressed "Go live" sees each other's changes
// about a second later. Changes go through the community server (table project_ops, Community/supabase/schema.sql);
// new recordings and imported audio are uploaded once to the song's folder. If copies ever drift apart (two people
// changed the same thing at once), the one who noticed asks for a whole copy and another member sends theirs.
#pragma once
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include <memory>
#include <set>

namespace roomtone { class Studio; class LiveSync; }

namespace roomtone::ui {

class LiveSession : private juce::Timer
{
public:
    LiveSession (Studio&, juce::String projectId, juce::String title);
    ~LiveSession() override;   // leaves the session

    const juce::String projectId, title;
    juce::StringArray people;            // who's in the session now (usernames, you included)
    juce::String status;                 // a short line for the menu ("Live with @jay - 12 changes in, 8 out")
    std::function<void()> songChanged;   // someone else's changes arrived: redraw
    std::function<void()> peopleChanged;

private:
    void timerCallback() override;
    void sendMine();
    void poll();
    void ping (bool leaving = false);
    void handle (const juce::var& row);
    void sendSnapshot();
    void askForSnapshot();
    void fetchMedia (const juce::StringArray& tokens, std::function<void()> then);
    void setStatus();

    Studio& st;
    std::unique_ptr<LiveSync> sync;
    std::shared_ptr<int> alive = std::make_shared<int> (1);
    juce::int64 lastId = -1;           // newest row seen
    juce::int64 askedAt = 0, myAskId = -1;
    juce::String myId, clientId;       // me, and this open copy
    juce::String lastSender;           // the copy that sent changes most recently (it answers requests for a whole copy)
    juce::StringArray memberIds;       // ids of who's present, same order as people
    std::set<juce::String> uploaded;   // media tokens already on the server
    bool sending = false, polling = false, fetching = false;
    int ticks = 0, drift = 0;
    juce::var held;                    // rows waiting for media to download
};

} // namespace roomtone::ui
