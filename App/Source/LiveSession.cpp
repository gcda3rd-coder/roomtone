#include "LiveSession.h"
#include "Cloud.h"
#include "Studio.h"
#include "LiveSync.h"

namespace roomtone::ui {
using namespace roomtone::cloud;

namespace {
constexpr int tickMs = 1000;           // send and fetch about once a second
constexpr int pingEvery = 5;           // say "I'm here" every 5 seconds
constexpr juce::int64 askGapMs = 15000; // ask for a whole copy at most this often

juce::String mimeFor (const juce::File& f)
{
    const auto e = f.getFileExtension().toLowerCase();
    if (e == ".wav") return "audio/wav";
    if (e == ".flac") return "audio/flac";
    if (e == ".ogg") return "audio/ogg";
    if (e == ".mp3") return "audio/mpeg";
    if (e == ".aif" || e == ".aiff") return "audio/aiff";
    return "application/octet-stream";
}
bool alreadyThere (const Result& r)
{
    return r.ok() || r.status == 409 || r.error.containsIgnoreCase ("exists") || r.error.containsIgnoreCase ("duplicate");
}
} // namespace

LiveSession::LiveSession (Studio& s, juce::String pid, juce::String t) : projectId (std::move (pid)), title (std::move (t)), st (s)
{
    myId = me().id;
    clientId = uuid();
    auto media = cacheFolder().getChildFile ("live").getChildFile (projectId);
    media.createDirectory();
    sync = std::make_unique<LiveSync> (st.liveState(), juce::File (juce::String (st.songFolder())), media);
    sync->onApplied = [this] (const juce::ValueTree& v) { st.liveApplied (v); };
    status = "Joining...";

    // start from the newest row; if others are already here, ask for their copy (they may have changed things)
    std::weak_ptr<int> w = alive;
    get ("project_ops?select=id&project_id=eq." + projectId + "&order=id.desc&limit=1", [this, w] (const Result& r) {
        if (w.expired()) return;
        lastId = (r.ok() && r.json.size() > 0) ? (juce::int64) r.json[0]["id"] : 0;
        ping();
        startTimer (tickMs);
    });
}

LiveSession::~LiveSession()
{
    stopTimer();
    ping (true);
    alive.reset();
}

void LiveSession::setStatus()
{
    juce::StringArray others;
    for (int i = 0; i < people.size(); ++i) if (memberIds[i] != myId) others.add ("@" + people[i]);
    status = (others.isEmpty() ? juce::String ("Live - waiting for others to join") : "Live with " + others.joinIntoString (", "))
           + "  (" + juce::String (sync->applied) + " changes in, " + juce::String (sync->sent) + " out)";
}

void LiveSession::timerCallback()
{
    if (lastId < 0) return;
    sendMine();
    poll();
    if (++ticks % pingEvery == 0) ping();
}

void LiveSession::ping (bool leaving)
{
    std::weak_ptr<int> w = alive;
    const bool first = people.isEmpty() && ! leaving;
    rpc ("live_ping", obj ({ { "p", projectId }, { "leaving", leaving } }), [this, w, first, leaving] (const Result& r) {
        if (leaving || w.expired() || ! r.ok() || ! r.json.isArray()) return;
        juce::StringArray names, ids;
        for (auto& x : *r.json.getArray()) { names.add (x["name"].toString()); ids.add (x["member"].toString()); }
        const bool changed = names != people;
        people = names; memberIds = ids;
        if (first && people.size() > 1) askForSnapshot();
        setStatus();
        if (changed && peopleChanged) peopleChanged();
    });
}

void LiveSession::sendMine()
{
    if (sending || fetching || ! sync->hasOutgoing()) return;
    sending = true;
    auto media = sync->takeMediaToUpload();
    const auto ops = sync->takeOutgoing();
    const auto state = sync->fingerprint();
    std::weak_ptr<int> w = alive;

    // the audio first, so it's there when the others get the changes that use it
    auto remaining = std::make_shared<int> (0);
    auto failed = std::make_shared<bool> (false);
    auto post_ = [this, w, ops, state, failed] {
        if (w.expired()) return;
        if (*failed) status = "Some audio didn't upload; the others may hear silence there";
        post ("project_ops", obj ({ { "project_id", projectId }, { "kind", "ops" }, { "body", ops }, { "state", state }, { "client", clientId } }),
              [this, w] (const Result& r) {
                  if (w.expired()) return;
                  sending = false;
                  if (! r.ok()) status = "Couldn't send changes: " + r.error;
              }, false);
    };
    for (auto& [token, file] : media)
    {
        if (uploaded.count (token) || ! file.existsAsFile()) continue;
        ++*remaining;
        upload ("projects", projectId + "/media/" + token, file, mimeFor (file), [this, w, token, remaining, failed, post_] (const Result& r) {
            if (w.expired()) return;
            if (alreadyThere (r)) uploaded.insert (token); else *failed = true;
            if (--*remaining == 0) post_();
        });
    }
    if (*remaining == 0) post_();
}

void LiveSession::poll()
{
    if (polling || fetching) return;
    polling = true;
    std::weak_ptr<int> w = alive;
    get ("project_ops?select=id,author,kind,body,state,client&project_id=eq." + projectId + "&id=gt." + juce::String (lastId) + "&order=id&limit=200",
         [this, w] (const Result& r) {
             if (w.expired()) return;
             polling = false;
             if (! r.ok() || ! r.json.isArray()) return;
             juce::var lastOther;
             for (auto& row : *r.json.getArray())
             {
                 if (fetching) break;   // waiting for audio: the rest comes next time
                 handle (row);
                 if (fetching) break;
                 lastId = juce::jmax (lastId, (juce::int64) row["id"]);
                 if (row["client"].toString() != clientId && row["kind"].toString() == "ops") lastOther = row;
             }
             // are we still in step? (only meaningful when nothing of ours is on its way)
             if (lastOther.isObject() && ! sending && ! sync->hasOutgoing() && lastOther["state"].toString().isNotEmpty())
             {
                 drift = lastOther["state"].toString() == sync->fingerprint() ? 0 : drift + 1;
                 if (drift >= 2) { drift = 0; askForSnapshot(); }
             }
             setStatus();
         });
}

void LiveSession::handle (const juce::var& row)
{
    const auto kind = row["kind"].toString(), author = row["author"].toString(), client = row["client"].toString();
    const auto id = (juce::int64) row["id"];
    if (client == clientId) { if (kind == "need_snapshot") myAskId = id; if (kind == "ops") lastSender = clientId; return; }

    if (kind == "ops")
    {
        juce::StringArray missing;
        if (! sync->applyIncoming (row["body"].toString(), &missing))
        {
            fetchMedia (missing, {});   // this row is read again once the audio is here
            return;
        }
        lastSender = client;
        if (songChanged) songChanged();
    }
    else if (kind == "need_snapshot")
    {
        // whoever sent changes last answers (their copy has everything); if no one has yet, the first other member
        if (lastSender.isNotEmpty() && lastSender != client) { if (lastSender == clientId) sendSnapshot(); return; }
        for (auto& m : memberIds)
            if (m != author) { if (m == myId) sendSnapshot(); break; }
    }
    else if (kind == "snapshot")
    {
        if (id < myAskId && myAskId >= 0) return;   // an older copy than the one asked for
        auto f = cacheFolder().getChildFile ("live").getChildFile (projectId).getChildFile ("snapshot.xml");
        fetching = true;
        std::weak_ptr<int> w = alive;
        download ("projects", row["body"].toString(), f, [this, w, f, id] (const Result& r) {
            if (w.expired()) return;
            fetching = false;
            if (! r.ok()) { status = "Couldn't get the whole song: " + r.error; lastId = juce::jmax (lastId, id); return; }
            juce::StringArray missing;
            if (! sync->applySnapshot (f.loadFileAsString(), &missing))
            {
                lastId = id - 1;   // read it again once the audio is here
                fetchMedia (missing, {});
                return;
            }
            lastId = juce::jmax (lastId, id);
            myAskId = -1;
            if (songChanged) songChanged();
        });
    }
}

void LiveSession::fetchMedia (const juce::StringArray& tokens, std::function<void()> then)
{
    fetching = true;
    auto remaining = std::make_shared<int> (tokens.size());
    std::weak_ptr<int> w = alive;
    auto done = [this, w, remaining, then] {
        if (w.expired() || --*remaining > 0) return;
        fetching = false;
        if (then) then();
    };
    if (tokens.isEmpty()) { fetching = false; return; }
    status = "Getting " + juce::String (tokens.size()) + " audio file" + (tokens.size() == 1 ? "" : "s") + "...";
    for (auto& t : tokens)
        download ("projects", projectId + "/media/" + t, sync->mediaFile (t), [this, w, t, done] (const Result& r) {
            if (w.expired()) return;
            if (! r.ok()) { status = "Couldn't get some audio (" + r.error + ")"; sync->mediaFile (t).create(); }   // an empty file: silent, and we move on
            done();
        });
}

void LiveSession::sendSnapshot()
{
    sendMine();   // anything of ours not yet sent goes first
    auto f = cacheFolder().getChildFile ("live").getChildFile (projectId).getChildFile ("mine.xml");
    f.replaceWithText (sync->snapshot());
    const auto path = projectId + "/live/" + uuid() + ".xml";
    const auto state = sync->fingerprint();
    // the audio it uses must be there too
    auto media = sync->takeMediaToUpload();
    for (auto& [token, file] : media)
        if (! uploaded.count (token) && file.existsAsFile())
            upload ("projects", projectId + "/media/" + token, file, mimeFor (file), [this, w = std::weak_ptr<int> (alive), token] (const Result& r) {
                if (! w.expired() && alreadyThere (r)) uploaded.insert (token); });
    std::weak_ptr<int> w = alive;
    upload ("projects", path, f, "application/xml", [this, w, path, state] (const Result& r) {
        if (w.expired() || ! r.ok()) return;
        post ("project_ops", obj ({ { "project_id", projectId }, { "kind", "snapshot" }, { "body", path }, { "state", state }, { "client", clientId } }), [] (const Result&) {}, false);
    });
}

void LiveSession::askForSnapshot()
{
    const auto now = juce::Time::currentTimeMillis();
    if (now - askedAt < askGapMs) return;
    askedAt = now;
    status = "Getting everyone back in step...";
    post ("project_ops", obj ({ { "project_id", projectId }, { "kind", "need_snapshot" }, { "client", clientId } }), [] (const Result&) {}, false);
}

} // namespace roomtone::ui
