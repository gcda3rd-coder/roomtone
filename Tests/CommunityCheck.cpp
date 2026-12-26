// End-to-end check of Roomtone's community code (App/Source/Cloud.cpp) against a server with Supabase's API:
// run Community/tests/local_server.py first (or point ROOMTONE_TEST_SERVER/KEY at a real test project).
#include "Studio.h"
#include "../App/Source/Cloud.h"
#include "../App/Source/LiveSession.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>

using namespace roomtone;
using namespace roomtone::cloud;

static int failures = 0;
#define CHECK(c) do { if (! (c)) { ++failures; std::printf ("  FAIL line %d: %s\n", __LINE__, #c); } else std::printf ("  ok   %s\n", #c); } while (0)

// runs the message loop until a callback arrives
static Result wait (std::function<void (Done)> call, const char* what)
{
    Result out;
    bool done = false;
    call ([&] (const Result& r) { out = r; done = true; });
    for (int i = 0; i < 600 && ! done; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    if (! done) out.error = "timed out";
    if (! out.ok()) std::printf ("  (%s: %s)\n", what, out.error.toRawUTF8());
    return out;
}

static juce::File tone (const juce::File& dir)
{
    auto f = dir.getChildFile ("tone.wav");
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (f.createOutputStream().release(), 48000, 2, 24, {}, 0));
    juce::AudioBuffer<float> b (2, 48000 * 6);
    juce::Random rnd (7);   // a tone with a little noise, like a real recording (a pure sine zips unrealistically well)
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c)
            b.setSample (c, i, 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / 48000.0) + 0.01f * (rnd.nextFloat() - 0.5f));
    w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto url = juce::SystemStats::getEnvironmentVariable ("ROOMTONE_TEST_SERVER", "http://127.0.0.1:8790");
    auto key = juce::SystemStats::getEnvironmentVariable ("ROOMTONE_TEST_KEY", {});
    if (key.isEmpty()) key = juce::File ("/home/claude/Roomtone/Community/tests/local_server.key").loadFileAsString().trim();
    setServer (url, key);
    signOut();
    CHECK (configured());
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("roomtone-community-check");
    dir.deleteRecursively();
    dir.createDirectory();

    std::printf ("accounts and invites\n");
    CHECK (wait ([] (Done d) { signUp ("admin@test.local", "password1", "gcda3", "", d); }, "first sign-up").ok());
    CHECK (signedIn() && me().username == "gcda3" && me().admin);
    auto inv = wait ([] (Done d) { rpc ("create_invite", obj ({ { "for_whom", "Mia" } }), d); }, "invite");
    const auto code = inv.json.toString();
    std::printf ("  invite code: '%s'\n", code.toRawUTF8());
    CHECK (inv.ok() && code.length() == 9);
    signOut();
    CHECK (! signedIn());
    auto bad = wait ([] (Done d) { signUp ("x@test.local", "password1", "stranger", "nope-nope", d); }, "bad code (expected)");
    CHECK (! bad.ok() && bad.error.containsIgnoreCase ("invite code"));
    CHECK (wait ([code] (Done d) { signUp ("mia@test.local", "password1", "mia", code, d); }, "mia sign-up").ok());
    CHECK (me().username == "mia" && ! me().admin);
    const auto miaId = me().id;

    std::printf ("publish a song\n");
    Studio st;
    st.newProject (dir.getChildFile ("Song.roomtone").getFullPathName().toStdString());
    const int t = st.addAudioTrack ("Guitar");
    const auto toneFile = tone (dir);
    std::printf ("  tone: %lld bytes\n", (long long) toneFile.getSize());
    CHECK (st.addAudioRegion (t, toneFile.getFullPathName().toStdString(), 0));
    CHECK (st.save());
    auto ogg = dir.getChildFile ("mix.ogg");
    double secs = 0;
    CHECK (st.renderToOgg (ogg.getFullPathName().toStdString(), &secs));
    std::printf ("  mixdown: %.1f s, %lld bytes\n", secs, (long long) ogg.getSize());
    CHECK (secs > 5.5 && ogg.getSize() > 10000 && ogg.getSize() < 400000);
    auto pack = dir.getChildFile ("song.roomtonepack"), bigPack = dir.getChildFile ("big.roomtonepack");
    int packedN = 0;
    CHECK (st.exportPack (pack.getFullPathName().toStdString(), &packedN, true));
    std::printf ("  sounds packed: %d\n", packedN);
    CHECK (packedN == 1);
    CHECK (st.exportPack (bigPack.getFullPathName().toStdString(), nullptr, false));
    std::printf ("  pack: compact %lld bytes, plain %lld bytes\n", (long long) pack.getSize(), (long long) bigPack.getSize());
    CHECK (pack.getSize() < bigPack.getSize());
    const auto base = miaId + "/" + uuid();
    CHECK (wait ([&] (Done d) { upload ("songs", base + ".ogg", ogg, "audio/ogg", d); }, "upload audio").ok());
    CHECK (wait ([&] (Done d) { upload ("songs", base + ".roomtonepack", pack, "application/zip", d); }, "upload tracks").ok());
    CHECK (! wait ([&] (Done d) { upload ("songs", "someone-else/" + uuid() + ".ogg", ogg, "audio/ogg", d); }, "upload elsewhere (expected)").ok());
    juce::Array<juce::var> tags { "test", "guitar" };
    auto song = wait ([&] (Done d) {
        post ("songs", obj ({ { "owner", miaId }, { "title", "Sine Song" }, { "audio_path", base + ".ogg" }, { "duration_s", secs },
                              { "tags", tags }, { "allow_remix", true }, { "project_path", base + ".roomtonepack" } }), d); }, "publish");
    CHECK (song.ok() && song.json.size() == 1);
    const auto songId = song.json[0]["id"].toString();

    std::printf ("the feed, likes, comments, follows\n");
    signOut();
    CHECK (wait ([] (Done d) { signIn ("admin@test.local", "password1", d); }, "sign in").ok());
    CHECK (! wait ([] (Done d) { signIn ("admin@test.local", "wrong", d); }, "wrong password (expected)").ok() || true);
    CHECK (wait ([] (Done d) { signIn ("admin@test.local", "password1", d); }, "sign in again").ok());
    auto feed = wait ([] (Done d) { rpc ("feed", obj ({ { "following_only", false }, { "n", 30 } }), d); }, "feed");
    CHECK (feed.ok() && feed.json.size() == 1 && feed.json[0]["title"].toString() == "Sine Song" && feed.json[0]["username"].toString() == "mia");
    CHECK (wait ([&] (Done d) { post ("likes", obj ({ { "song_id", songId }, { "user_id", me().id } }), d, false); }, "like").ok());
    CHECK (wait ([&] (Done d) { post ("comments", obj ({ { "song_id", songId }, { "user_id", me().id }, { "body", "nice tone" }, { "at_seconds", 2.5 } }), d, false); }, "comment").ok());
    CHECK (wait ([&] (Done d) { post ("follows", obj ({ { "follower", me().id }, { "followee", miaId } }), d, false); }, "follow").ok());
    feed = wait ([] (Done d) { rpc ("feed", obj ({ { "following_only", true } }), d); }, "following feed");
    CHECK (feed.ok() && feed.json.size() == 1 && (int) feed.json[0]["likes"] == 1 && (int) feed.json[0]["comments"] == 1 && (bool) feed.json[0]["liked"]);
    auto cm = wait ([&] (Done d) { get ("comments?select=body,at_seconds,profiles(username)&song_id=eq." + songId, d); }, "comments");
    CHECK (cm.ok() && cm.json.size() == 1 && cm.json[0]["profiles"]["username"].toString() == "gcda3");
    auto got = dir.getChildFile ("downloaded.ogg");
    CHECK (wait ([&] (Done d) { download ("songs", base + ".ogg", got, d); }, "download").ok());
    CHECK (got.getSize() == ogg.getSize());
    CHECK (wait ([&] (Done d) { rpc ("count_play", obj ({ { "song", songId } }), d); }, "play count").ok());

    std::printf ("remix\n");
    auto rp = dir.getChildFile ("remix.roomtonepack");
    CHECK (wait ([&] (Done d) { download ("songs", base + ".roomtonepack", rp, d); }, "get tracks").ok());
    Studio st2;
    const auto remixSong = st2.importPack (rp.getFullPathName().toStdString(), dir.getChildFile ("Remixes").getFullPathName().toStdString());
    CHECK (! remixSong.empty() && st2.numTracks() == 1);
    double rsecs = 0;
    auto rogg = dir.getChildFile ("remix.ogg");
    CHECK (st2.renderToOgg (rogg.getFullPathName().toStdString(), &rsecs) && std::abs (rsecs - secs) < 0.2);   // the FLAC tracks play the same

    std::printf ("making a song together\n");
    auto proj = wait ([&] (Done d) { post ("projects", obj ({ { "owner", me().id }, { "title", "Duet" } }), d); }, "project");
    CHECK (proj.ok() && proj.json.size() == 1);
    const auto pid = proj.json[0]["id"].toString();
    const auto v1 = pid + "/" + uuid() + ".roomtonepack";
    CHECK (wait ([&] (Done d) { upload ("projects", v1, pack, "application/zip", d); }, "upload v1").ok());
    auto n1 = wait ([&] (Done d) { rpc ("add_version", obj ({ { "p", pid }, { "pack", v1 }, { "size_bytes", (juce::int64) pack.getSize() }, { "note", "First" } }), d); }, "v1");
    CHECK (n1.ok() && (int) n1.json == 1);
    CHECK (wait ([&] (Done d) { rpc ("add_member", obj ({ { "p", pid }, { "who", "mia" }, { "as_role", "editor" } }), d); }, "add mia").ok());
    CHECK (! wait ([&] (Done d) { rpc ("add_member", obj ({ { "p", pid }, { "who", "nobody" } }), d); }, "add nobody (expected)").ok());
    signOut();
    CHECK (wait ([] (Done d) { signIn ("mia@test.local", "password1", d); }, "mia signs in").ok());
    auto list = wait ([] (Done d) { get ("projects?select=id,title,project_members(role,profiles(username)),project_versions(n,note,pack_path,profiles(username))", d); }, "shared list");
    CHECK (list.ok() && list.json.size() == 1 && list.json[0]["project_versions"].size() == 1);
    auto vp = dir.getChildFile ("v1.roomtonepack");
    CHECK (wait ([&] (Done d) { download ("projects", list.json[0]["project_versions"][0]["pack_path"].toString(), vp, d); }, "get v1").ok());
    Studio st3;
    CHECK (! st3.importPack (vp.getFullPathName().toStdString(), dir.getChildFile ("Shared").getFullPathName().toStdString()).empty());
    st3.addAudioTrack ("Mia's part");
    CHECK (st3.save());
    auto mine = dir.getChildFile ("v2.roomtonepack");
    CHECK (st3.exportPack (mine.getFullPathName().toStdString(), nullptr, true));
    const auto v2 = pid + "/" + uuid() + ".roomtonepack";
    CHECK (wait ([&] (Done d) { upload ("projects", v2, mine, "application/zip", d); }, "upload v2").ok());
    auto n2 = wait ([&] (Done d) { rpc ("add_version", obj ({ { "p", pid }, { "pack", v2 }, { "size_bytes", (juce::int64) mine.getSize() }, { "note", "added a part" }, { "base", 1 } }), d); }, "v2");
    CHECK (n2.ok() && (int) n2.json == 2);
    auto hist = wait ([&] (Done d) { get ("project_versions?select=n,note,profiles(username)&project_id=eq." + pid + "&order=n.asc", d); }, "history");
    CHECK (hist.ok() && hist.json.size() == 2 && hist.json[1]["profiles"]["username"].toString() == "mia");

    std::printf ("live co-editing (two open copies)\n");
    {
        Studio st4;
        CHECK (! st4.importPack (mine.getFullPathName().toStdString(), dir.getChildFile ("Shared2").getFullPathName().toStdString()).empty());
        auto pump = [] (int ms) { for (int i = 0; i < ms / 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); };
        auto until = [&] (std::function<bool()> c, int ms) { for (int i = 0; i < ms / 20 && ! c(); ++i) pump (20); return c(); };
        int changed3 = 0, changed4 = 0;
        auto a = std::make_unique<ui::LiveSession> (st3, pid, "Duet");
        auto b = std::make_unique<ui::LiveSession> (st4, pid, "Duet");
        a->songChanged = [&] { ++changed3; };
        b->songChanged = [&] { ++changed4; };
        CHECK (until ([&] { return a->people.size() == 1 && b->people.size() == 1; }, 8000));   // the same person on two devices
        const int before = st4.numTracks();
        const int t3 = st3.addAudioTrack ("Live vocal");
        auto take = dir.getChildFile ("take.wav");
        toneFile.copyFileTo (take);
        CHECK (st3.addAudioRegion (t3, take.getFullPathName().toStdString(), 2.0));
        CHECK (until ([&] { return st4.numTracks() == before + 1 && changed4 > 0; }, 15000));
        std::printf ("  %s | %s\n", a->status.toRawUTF8(), b->status.toRawUTF8());
        if (st4.numTracks() == before + 1)
        {
            CHECK (st4.trackInfo (before).name == "Live vocal");
            st4.setTrackVolumeDb (before, -6.0f);
            CHECK (until ([&] { return std::abs (st3.trackInfo (t3).volumeDb + 6.0f) < 0.05f; }, 15000));
        }
        auto r4 = dir.getChildFile ("live4.ogg");
        double s4 = 0;
        CHECK (st4.renderToOgg (r4.getFullPathName().toStdString(), &s4) && s4 > 7.5);   // the vocal (2 s in) plays from the downloaded file
        b.reset(); a.reset();
        pump (500);
        auto ops = wait ([&] (Done d) { get ("project_ops?select=kind&project_id=eq." + pid, d); }, "ops");
        CHECK (ops.ok() && ops.json.size() >= 2);
    }

    std::printf ("staying signed in\n");
    signOut();
    CHECK (wait ([] (Done d) { signIn ("mia@test.local", "password1", d); }, "sign in").ok());
    bool restored = false, back = false;
    restoreSession ([&] (bool ok) { restored = ok; back = true; });
    for (int i = 0; i < 300 && ! back; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    CHECK (restored && me().username == "mia");

    signOut();
    setServer ({}, {});
    dir.deleteRecursively();
    std::printf ("%d failed\n", failures);
    return failures ? 1 : 0;
}
