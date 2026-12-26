// Live co-editing: turns every change to the open song into small operations to send, and applies the
// operations other people send. Not tied to any server: the app moves the text (LiveSession, via Community).
//
// An operation names the element it changes by a path from the song's root. A step is "TYPE#id" for an element
// with an id (tracks, clips, plug-ins: still right when someone else added or removed elements before it) or
// "TYPE@n" for the n-th child. Audio files are named by a token ("media:..."), the same on every computer:
// the file is uploaded once and each computer keeps its own copy. Parts that belong to one computer (its
// audio devices, the playhead) are not shared.
//
// Two people changing the same thing at the same moment can leave two copies slightly different. Each side
// sends a fingerprint of its song with its changes; a copy that differs from the newest one is replaced by a
// full copy of the song (snapshot).
#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <functional>
#include <map>
#include <set>

namespace roomtone {

class LiveSync : private juce::ValueTree::Listener
{
public:
    // songDir: the song's folder (Tracktion keeps audio paths relative to it); mediaFolder: where other people's
    // audio files are kept on this computer
    LiveSync (juce::ValueTree song, juce::File songDir, juce::File mediaFolder);
    ~LiveSync() override;

    // ---- sending
    bool hasOutgoing() const { return ! pending.empty(); }
    juce::String takeOutgoing();                         // a JSON array of operations ("" if none); clears them
    std::vector<std::pair<juce::String, juce::File>> takeMediaToUpload();   // (token, file) first seen in what was taken

    // ---- receiving: false (nothing applied) if it needs audio files that aren't here yet (missing: their tokens)
    bool applyIncoming (const juce::String& opsJson, juce::StringArray* missing = nullptr);
    juce::File mediaFile (const juce::String& token) const;   // where an incoming token's file goes on this computer

    // ---- staying in step
    juce::String fingerprint();                          // the same on every computer for the same song
    juce::String snapshot();                             // the whole song (shared parts), as text
    bool applySnapshot (const juce::String& text, juce::StringArray* missing = nullptr);

    int applied = 0, sent = 0;   // operations (for the status line)
    // called for every element changed by what came in (the app lets the song's objects catch up: Studio::liveApplied)
    std::function<void (const juce::ValueTree&)> onApplied;

    static bool sharedType (const juce::Identifier& type);         // false for one computer's own parts
    static bool sharedProperty (const juce::Identifier& prop);

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override;
    void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int index) override;
    void valueTreeChildOrderChanged (juce::ValueTree& parent, int oldIndex, int newIndex) override;
    void valueTreeRedirected (juce::ValueTree&) override {}

    bool shared (const juce::ValueTree& t) const;   // t and all its parents are shared
    juce::var pathOf (const juce::ValueTree& t) const;
    juce::ValueTree resolve (const juce::var& path) const;
    juce::String stepOf (const juce::ValueTree& child, const juce::ValueTree& parent) const;
    static int sameTypeIndex (const juce::ValueTree& parent, const juce::ValueTree& child);
    static juce::ValueTree nthOfType (const juce::ValueTree& parent, const juce::Identifier& type, int k);
    static juce::ValueTree childByStep (const juce::ValueTree& t, const juce::String& step);
    juce::String outValue (const juce::var& v);          // audio file paths -> tokens
    juce::var inValue (const juce::String& v) const;     // tokens -> this computer's files
    juce::String tokenFor (const juce::File& f);
    void tokenizeXml (juce::XmlElement&, bool forSending);
    void localizeXml (juce::XmlElement&) const;
    bool needsMedia (const juce::String& text, juce::StringArray* missing) const;
    std::unique_ptr<juce::XmlElement> sharedXml (bool forSending);
    void push (juce::DynamicObject::Ptr op, juce::ValueTree target, juce::ValueTree child = {});

    juce::File audioFileOf (const juce::String& value) const;
    juce::ValueTree song;
    juce::File songDir, mediaFolder;
    // changes are kept as (operation, the element it's about) and written out when sent, so an element added and
    // then filled in (Tracktion gives a new track its id and parts just after adding it) goes as one complete copy
    struct Pending { juce::DynamicObject::Ptr op; juce::ValueTree target, child; };
    std::vector<Pending> pending;
    bool applying = false;
    std::map<juce::String, juce::String> tokenOfPath;   // local file -> token
    std::map<juce::String, juce::File> fileOfToken;     // token -> local file (ours or downloaded)
    std::set<juce::String> uploaded;
    std::vector<std::pair<juce::String, juce::File>> toUpload;
};

} // namespace roomtone
