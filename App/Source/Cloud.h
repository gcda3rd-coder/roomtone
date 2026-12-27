// Roomtone Community: talks to the community server (Supabase: accounts, the database, file storage).
// Only the public "anon" key is used; what each person may see or change is enforced by the server's rules
// (Community/supabase/schema.sql). Network work runs on background threads; every callback comes back on the
// message thread.
#pragma once
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <functional>

namespace roomtone::cloud {

struct Result
{
    int status = 0;            // HTTP status (0 = couldn't connect)
    juce::var json;            // the reply, parsed
    juce::String error;        // a plain-words reason when it failed
    bool ok() const { return error.isEmpty() && status >= 200 && status < 300; }
};

struct Me
{
    juce::String id, username, displayName, email;
    bool admin = false;
};

using Done = std::function<void (const Result&)>;

// the server: from Roomtone's settings, else the one this build was made with
juce::String serverUrl();
juce::String serverKey();
bool configured();
bool builtInServer();   // this copy of Roomtone came with the server built in
void setServer (const juce::String& url, const juce::String& key);   // saved in Roomtone's settings

bool signedIn();
const Me& me();
void restoreSession (std::function<void (bool)> done);   // at start: signs back in if you were
void signUp (const juce::String& email, const juce::String& password, const juce::String& username,
             const juce::String& inviteCode, Done);
void signIn (const juce::String& email, const juce::String& password, Done);
void signOut();
std::function<void()>& onSignInChanged();

// the database (PostgREST): path like "songs?select=*&id=eq.<id>"
void get (const juce::String& path, Done);
void post (const juce::String& path, const juce::var& body, Done, bool returnRows = true);
void patch (const juce::String& path, const juce::var& body, Done);
void del (const juce::String& path, Done);
void rpc (const juce::String& function, const juce::var& args, Done);

// files
void upload (const juce::String& bucket, const juce::String& path, const juce::File& file, const juce::String& mime,
             Done, std::function<void (float)> progress = {});
void download (const juce::String& bucket, const juce::String& path, const juce::File& dest, Done);
void removeFile (const juce::String& bucket, const juce::String& path, Done);
juce::File cacheFolder();   // downloaded songs, in Roomtone's app data

juce::String uuid();
juce::var obj (std::initializer_list<std::pair<const char*, juce::var>>);   // a JSON object
juce::String esc (const juce::String&);   // for values in a query string

} // namespace roomtone::cloud
