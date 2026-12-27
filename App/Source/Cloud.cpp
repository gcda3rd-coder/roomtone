#include "Cloud.h"
#include <juce_data_structures/juce_data_structures.h>
#include <atomic>
#include <mutex>

#ifndef ROOMTONE_COMMUNITY_URL
 #define ROOMTONE_COMMUNITY_URL ""
#endif
#ifndef ROOMTONE_COMMUNITY_KEY
 #define ROOMTONE_COMMUNITY_KEY ""
#endif

namespace roomtone::cloud {
namespace {

struct Session
{
    juce::String access, refresh;
    juce::int64 expires = 0;   // ms
    Me me;
};

std::mutex lock;
Session session;
juce::ThreadPool& pool()
{
    static juce::ThreadPool p (juce::ThreadPoolOptions{}.withThreadName ("Roomtone community").withNumberOfThreads (3));
    return p;
}

juce::PropertiesFile& settings()
{
    static std::unique_ptr<juce::PropertiesFile> f = [] {
        juce::PropertiesFile::Options o;
        o.applicationName = "community";
        o.filenameSuffix = ".settings";
        o.folderName = "Roomtone";
        o.osxLibrarySubFolder = "Application Support";
        return std::make_unique<juce::PropertiesFile> (o);
    }();
    return *f;
}

juce::String reason (int status, const juce::var& j, const juce::String& raw)
{
    for (auto* k : { "msg", "message", "error_description", "error", "hint" })
        if (j.isObject() && j[k].toString().isNotEmpty()) return j[k].toString();
    if (status == 0) return "Couldn't reach the community server. Check the internet connection.";
    if (status == 401 || status == 403) return "Not allowed (try signing in again)";
    if (status == 413) return "That file is too big for the server (50 MB at most)";
    return "The server said " + juce::String (status) + (raw.isNotEmpty() ? ": " + raw.substring (0, 200) : juce::String());
}

// one request, on a background thread
Result send (const juce::String& method, const juce::String& path, const juce::MemoryBlock* body, const juce::String& mime,
             juce::StringPairArray extra, bool auth, std::function<void (float)> progress = {}, const juce::File* saveTo = nullptr)
{
    Result r;
    if (! configured()) { r.error = "No community server is set up yet (Menu > Community > Server)."; return r; }
    juce::String token;
    {
        std::lock_guard<std::mutex> g (lock);
        token = session.access;
    }
    juce::String headers = "apikey: " + serverKey() + "\r\n";
    // signed in: the user's token. Signed out: the anon key, except Supabase's newer publishable keys (sb_publishable_...),
    // which aren't tokens and go in the apikey header only
    if (auth && token.isNotEmpty()) headers << "Authorization: Bearer " << token << "\r\n";
    else if (! serverKey().startsWith ("sb_")) headers << "Authorization: Bearer " << serverKey() << "\r\n";
    if (mime.isNotEmpty()) headers << "Content-Type: " << mime << "\r\n";
    for (auto& k : extra.getAllKeys()) headers << k << ": " << extra[k] << "\r\n";
    auto url = juce::URL::createWithoutParsing (serverUrl() + path);
    if (body) url = url.withPOSTData (*body);
    auto opts = juce::URL::InputStreamOptions (body ? juce::URL::ParameterHandling::inPostData : juce::URL::ParameterHandling::inAddress)
                    .withExtraHeaders (headers).withHttpRequestCmd (method).withConnectionTimeoutMs (30000)
                    .withStatusCode (&r.status)
                    .withProgressCallback ([progress] (int done, int total) {
                        if (progress && total > 0) progress ((float) done / (float) total);
                        return true; });
    auto in = url.createInputStream (opts);
    if (! in) { r.error = reason (r.status, {}, {}); return r; }
    if (saveTo)
    {
        auto tmp = saveTo->getSiblingFile (saveTo->getFileName() + ".part");
        tmp.deleteFile();
        if (r.status >= 200 && r.status < 300)
        {
            {
                juce::FileOutputStream os (tmp);
                if (! os.openedOk()) { r.error = "Couldn't write " + saveTo->getFullPathName(); return r; }
                os.writeFromInputStream (*in, -1);
            }
            if (! tmp.moveFileTo (*saveTo)) { r.error = "Couldn't save " + saveTo->getFileName(); tmp.deleteFile(); }
            return r;
        }
    }
    const auto text = in->readEntireStreamAsString();
    const auto trimmed = text.trimStart();
    // a single value (an invite code, a version number) isn't an object or list: read it inside one
    r.json = trimmed.startsWithChar ('{') || trimmed.startsWithChar ('[') ? juce::JSON::parse (text)
           : trimmed.isEmpty() ? juce::var() : juce::JSON::parse ("[" + text + "]")[0];
    if (r.status < 200 || r.status >= 300) r.error = reason (r.status, r.json, text);
    return r;
}

void applySession (const juce::var& j)
{
    std::lock_guard<std::mutex> g (lock);
    session.access = j["access_token"].toString();
    session.refresh = j["refresh_token"].toString();
    session.expires = juce::Time::currentTimeMillis() + (juce::int64) ((int) j["expires_in"] - 60) * 1000;
    auto u = j["user"];
    session.me.id = u["id"].toString();
    session.me.email = u["email"].toString();
}

void persist()
{
    std::lock_guard<std::mutex> g (lock);
    settings().setValue ("refresh", session.refresh);
    settings().saveIfNeeded();
}

Result refreshNow()
{
    juce::String rt;
    {
        std::lock_guard<std::mutex> g (lock);
        rt = session.refresh;
    }
    if (rt.isEmpty()) { Result r; r.error = "Not signed in"; return r; }
    auto body = juce::JSON::toString (obj ({ { "refresh_token", rt } }));
    juce::MemoryBlock mb (body.toRawUTF8(), body.getNumBytesAsUTF8());
    auto r = send ("POST", "/auth/v1/token?grant_type=refresh_token", &mb, "application/json", {}, false);
    if (r.ok()) { applySession (r.json); persist(); }
    return r;
}

// signed-in requests: refreshes the sign-in when it's about to run out, and once more if the server says so
Result authed (const juce::String& method, const juce::String& path, const juce::MemoryBlock* body, const juce::String& mime,
               juce::StringPairArray extra = {}, std::function<void (float)> progress = {}, const juce::File* saveTo = nullptr)
{
    bool expiring;
    {
        std::lock_guard<std::mutex> g (lock);
        expiring = session.refresh.isNotEmpty() && juce::Time::currentTimeMillis() > session.expires;
    }
    if (expiring) refreshNow();
    auto r = send (method, path, body, mime, extra, true, progress, saveTo);
    if (r.status == 401 && refreshNow().ok()) r = send (method, path, body, mime, extra, true, progress, saveTo);
    return r;
}

Result loadProfile()
{
    juce::String id;
    {
        std::lock_guard<std::mutex> g (lock);
        id = session.me.id;
    }
    auto r = authed ("GET", "/rest/v1/profiles?select=username,display_name,is_admin&id=eq." + id, nullptr, {});
    if (r.ok())
    {
        if (r.json.size() == 0) { r.error = "This account has no Roomtone profile"; return r; }
        std::lock_guard<std::mutex> g (lock);
        session.me.username = r.json[0]["username"].toString();
        session.me.displayName = r.json[0]["display_name"].toString();
        session.me.admin = (bool) r.json[0]["is_admin"];
    }
    return r;
}

void run (std::function<Result()> work, Done done)
{
    pool().addJob ([work = std::move (work), done = std::move (done)] {
        auto r = work();
        juce::MessageManager::callAsync ([r, done] { if (done) done (r); });
    });
}

juce::MemoryBlock jsonBytes (const juce::var& v)
{
    auto s = juce::JSON::toString (v, true);
    return juce::MemoryBlock (s.toRawUTF8(), s.getNumBytesAsUTF8());
}

} // namespace

juce::String serverUrl()
{
    auto u = settings().getValue ("url", ROOMTONE_COMMUNITY_URL).trim();
    while (u.endsWithChar ('/')) u = u.dropLastCharacters (1);
    return u;
}
juce::String serverKey() { return settings().getValue ("key", ROOMTONE_COMMUNITY_KEY).trim(); }
bool builtInServer() { return juce::String (ROOMTONE_COMMUNITY_URL).isNotEmpty() && serverUrl() == juce::String (ROOMTONE_COMMUNITY_URL).trim(); }
bool configured()
{
    const auto u = serverUrl();   // http only for a server on this computer (testing)
    return (u.startsWith ("https://") || u.startsWith ("http://127.0.0.1") || u.startsWith ("http://localhost")) && serverKey().length() > 20;
}

void setServer (const juce::String& url, const juce::String& key)
{
    if (url.trim().isEmpty()) settings().removeValue ("url"); else settings().setValue ("url", url.trim());   // empty: back to the built-in one
    if (key.trim().isEmpty()) settings().removeValue ("key"); else settings().setValue ("key", key.trim());
    settings().saveIfNeeded();
}

bool signedIn()
{
    std::lock_guard<std::mutex> g (lock);
    return session.access.isNotEmpty() && session.me.username.isNotEmpty();
}

const Me& me() { return session.me; }

std::function<void()>& onSignInChanged()
{
    static std::function<void()> f;
    return f;
}

static void changed() { if (onSignInChanged()) onSignInChanged()(); }

void restoreSession (std::function<void (bool)> done)
{
    {
        std::lock_guard<std::mutex> g (lock);
        session.refresh = settings().getValue ("refresh");
    }
    if (session.refresh.isEmpty() || ! configured()) { if (done) done (false); return; }
    run ([] { auto r = refreshNow(); return r.ok() ? loadProfile() : r; },
         [done] (const Result& r) { if (r.ok()) changed(); if (done) done (r.ok()); });
}

void signUp (const juce::String& email, const juce::String& password, const juce::String& username,
             const juce::String& invite, Done done)
{
    auto body = jsonBytes (obj ({ { "email", email.trim() }, { "password", password },
                                  { "data", obj ({ { "username", username.trim().toLowerCase() },
                                                   { "invite_code", invite.trim().toLowerCase() },
                                                   { "display_name", username.trim() } }) } }));
    run ([body] {
        auto r = send ("POST", "/auth/v1/signup", &body, "application/json", {}, false);
        if (r.ok() && r.json["access_token"].toString().isNotEmpty())
        {
            applySession (r.json); persist();
            return loadProfile();
        }
        if (r.ok()) { r.error = "CONFIRM"; }   // the server wants the email address confirmed first
        else if (r.error.containsIgnoreCase ("database error"))
            r.error = "That invite code or username didn't work. Check the code, or pick another username.";
        return r;
    }, [done] (const Result& r) { if (r.ok()) changed(); done (r); });
}

void signIn (const juce::String& email, const juce::String& password, Done done)
{
    auto body = jsonBytes (obj ({ { "email", email.trim() }, { "password", password } }));
    run ([body] {
        auto r = send ("POST", "/auth/v1/token?grant_type=password", &body, "application/json", {}, false);
        if (! r.ok()) return r;
        applySession (r.json); persist();
        return loadProfile();
    }, [done] (const Result& r) { if (r.ok()) changed(); done (r); });
}

void signOut()
{
    {
        std::lock_guard<std::mutex> g (lock);
        session = {};
    }
    settings().removeValue ("refresh");
    settings().saveIfNeeded();
    changed();
}

void get (const juce::String& path, Done done)
{
    run ([path] { return authed ("GET", "/rest/v1/" + path, nullptr, {}); }, std::move (done));
}

void post (const juce::String& path, const juce::var& body, Done done, bool returnRows)
{
    auto mb = jsonBytes (body);
    juce::StringPairArray h;
    h.set ("Prefer", returnRows ? "return=representation" : "return=minimal");
    run ([path, mb, h] { return authed ("POST", "/rest/v1/" + path, &mb, "application/json", h); }, std::move (done));
}

void patch (const juce::String& path, const juce::var& body, Done done)
{
    auto mb = jsonBytes (body);
    juce::StringPairArray h;
    h.set ("Prefer", "return=representation");
    run ([path, mb, h] { return authed ("PATCH", "/rest/v1/" + path, &mb, "application/json", h); }, std::move (done));
}

void del (const juce::String& path, Done done)
{
    run ([path] { return authed ("DELETE", "/rest/v1/" + path, nullptr, {}); }, std::move (done));
}

void rpc (const juce::String& fn, const juce::var& args, Done done)
{
    auto mb = jsonBytes (args.isObject() ? args : obj ({}));
    run ([fn, mb] { return authed ("POST", "/rest/v1/rpc/" + fn, &mb, "application/json"); }, std::move (done));
}

void upload (const juce::String& bucket, const juce::String& path, const juce::File& file, const juce::String& mime,
             Done done, std::function<void (float)> progress)
{
    run ([=] {
        Result r;
        juce::MemoryBlock mb;
        if (file.getSize() > 50 * 1024 * 1024) { r.error = file.getFileName() + " is over 50 MB, the most the server takes"; return r; }
        if (! file.loadFileAsData (mb)) { r.error = "Couldn't read " + file.getFileName(); return r; }
        juce::StringPairArray h;
        h.set ("x-upsert", "true");
        auto prog = progress ? std::function<void (float)> ([progress] (float f) {
            juce::MessageManager::callAsync ([progress, f] { progress (f); }); }) : std::function<void (float)>();
        return authed ("POST", "/storage/v1/object/" + bucket + "/" + path, &mb, mime, h, prog);
    }, std::move (done));
}

void download (const juce::String& bucket, const juce::String& path, const juce::File& dest, Done done)
{
    run ([=] {
        dest.getParentDirectory().createDirectory();
        return authed ("GET", "/storage/v1/object/authenticated/" + bucket + "/" + path, nullptr, {}, {}, {}, &dest);
    }, std::move (done));
}

void removeFile (const juce::String& bucket, const juce::String& path, Done done)
{
    run ([=] { return authed ("DELETE", "/storage/v1/object/" + bucket + "/" + path, nullptr, {}); }, std::move (done));
}

juce::File cacheFolder()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Roomtone").getChildFile ("Community");
    d.createDirectory();
    return d;
}

juce::String uuid() { return juce::Uuid().toDashedString(); }

juce::var obj (std::initializer_list<std::pair<const char*, juce::var>> kv)
{
    auto* o = new juce::DynamicObject();
    for (auto& [k, v] : kv) o->setProperty (k, v);
    return juce::var (o);
}

juce::String esc (const juce::String& s) { return juce::URL::addEscapeChars (s, true); }

} // namespace roomtone::cloud
