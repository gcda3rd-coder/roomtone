#include "LiveSync.h"
#include <juce_cryptography/juce_cryptography.h>

namespace roomtone {

namespace {
    const juce::String kMedia ("media:");
}

// an attribute that names an audio file (absolute, or relative to the song as Tracktion keeps them): that file
juce::File LiveSync::audioFileOf (const juce::String& v) const
{
    if (v.length() < 5 || v.length() > 1024 || v.startsWith (kMedia) || v.containsAnyOf ("\n\r<>\"")) return {};
    if (! (v.endsWithIgnoreCase (".wav") || v.endsWithIgnoreCase (".aif") || v.endsWithIgnoreCase (".aiff")
           || v.endsWithIgnoreCase (".flac") || v.endsWithIgnoreCase (".ogg") || v.endsWithIgnoreCase (".mp3"))) return {};
    juce::File f = juce::File::isAbsolutePath (v) ? juce::File (v) : songDir.getChildFile (v);
    return f.existsAsFile() ? f : juce::File();
}

bool LiveSync::sharedType (const juce::Identifier& t)
{
    // one computer's own: its audio inputs and outputs, the playhead and the view
    static const juce::Identifier local[] = { "INPUTDEVICES", "OUTPUTDEVICES", "TRANSPORT", "VIEWSTATE", "DEVICE",
                                             "INPUTDEVICEDESTINATION", "LIVEINPUT" };
    for (auto& l : local) if (t == l) return false;
    return true;
}

bool LiveSync::sharedProperty (const juce::Identifier& p)
{
    static const juce::Identifier local[] = { "lastSignificantChange", "modifiedBy", "appVersion", "creationTime",
                                             "projectID", "selected", "mediaId" };
    for (auto& l : local) if (p == l) return false;
    return true;
}

LiveSync::LiveSync (juce::ValueTree s, juce::File sd, juce::File mf) : song (s), songDir (sd), mediaFolder (mf)
{
    song.addListener (this);
}

LiveSync::~LiveSync() { song.removeListener (this); }

bool LiveSync::shared (const juce::ValueTree& t) const
{
    for (auto v = t; v.isValid(); v = v.getParent())
    {
        if (v == song) return true;
        if (! sharedType (v.getType())) return false;
    }
    return false;   // not in the song (removed already)
}

juce::String LiveSync::stepOf (const juce::ValueTree& child, const juce::ValueTree& parent) const
{
    const auto id = child.getProperty ("id").toString();
    if (id.isNotEmpty())
    {
        int same = 0;   // ids are unique among the parent's children of that type, or the index is used
        for (auto c : parent) if (c.getType() == child.getType() && c.getProperty ("id").toString() == id) ++same;
        if (same == 1) return child.getType().toString() + "#" + id;
    }
    return child.getType().toString() + "@" + juce::String (sameTypeIndex (parent, child));
}

int LiveSync::sameTypeIndex (const juce::ValueTree& parent, const juce::ValueTree& child)
{
    int k = 0;
    for (auto c : parent)
    {
        if (c == child) return k;
        if (c.getType() == child.getType()) ++k;
    }
    return k;
}

juce::ValueTree LiveSync::nthOfType (const juce::ValueTree& parent, const juce::Identifier& type, int k)
{
    for (auto c : parent)
        if (c.getType() == type && k-- == 0) return c;
    return {};
}

juce::ValueTree LiveSync::childByStep (const juce::ValueTree& t, const juce::String& step)
{
    if (step.containsChar ('#'))
    {
        const juce::Identifier type (step.upToFirstOccurrenceOf ("#", false, false));
        const auto id = step.fromFirstOccurrenceOf ("#", false, false);
        for (auto c : t) if (c.getType() == type && c.getProperty ("id").toString() == id) return c;
        return {};
    }
    return nthOfType (t, juce::Identifier (step.upToFirstOccurrenceOf ("@", false, false)),
                      step.fromFirstOccurrenceOf ("@", false, false).getIntValue());
}

juce::var LiveSync::pathOf (const juce::ValueTree& t) const
{
    juce::Array<juce::var> steps;
    for (auto v = t; v.isValid() && v != song; v = v.getParent())
        steps.insert (0, stepOf (v, v.getParent()));
    return steps;
}

juce::ValueTree LiveSync::resolve (const juce::var& path) const
{
    auto t = song;
    if (! path.isArray()) return {};
    for (auto& stepV : *path.getArray())
    {
        t = childByStep (t, stepV.toString());
        if (! t.isValid()) return {};
    }
    return t;
}

juce::String LiveSync::tokenFor (const juce::File& f)
{
    const auto key = f.getFullPathName();
    if (auto it = tokenOfPath.find (key); it != tokenOfPath.end()) return it->second;
    // a file someone else sent us: its token is its name
    if (f.getParentDirectory() == mediaFolder && f.getFileName().startsWith ("m-"))
    {
        const auto tok = kMedia + f.getFileName().substring (2);
        tokenOfPath[key] = tok;
        fileOfToken[tok] = f;
        uploaded.insert (tok);
        return tok;
    }
    // ours: named by its content (the same sound recorded twice is one file)
    juce::MemoryBlock head;
    {
        juce::FileInputStream in (f);
        if (in.openedOk()) in.readIntoMemoryBlock (head, 1 << 20);
    }
    juce::String sig = juce::String (f.getSize()) + ":" + juce::SHA256 (head.getData(), head.getSize()).toHexString();
    const auto tok = kMedia + juce::SHA256 (sig.toUTF8()).toHexString().substring (0, 20) + f.getFileExtension().toLowerCase();
    tokenOfPath[key] = tok;
    fileOfToken[tok] = f;
    return tok;
}

juce::String LiveSync::outValue (const juce::var& v)
{
    const auto s = v.toString();
    const auto f = audioFileOf (s);
    if (f == juce::File()) return s;
    const auto tok = tokenFor (f);
    if (! uploaded.count (tok)) { uploaded.insert (tok); toUpload.push_back ({ tok, f }); }
    return tok;
}

juce::File LiveSync::mediaFile (const juce::String& token) const
{
    if (auto it = fileOfToken.find (token); it != fileOfToken.end()) return it->second;
    return mediaFolder.getChildFile ("m-" + token.substring (kMedia.length()));
}

juce::var LiveSync::inValue (const juce::String& v) const
{
    return v.startsWith (kMedia) ? juce::var (mediaFile (v).getFullPathName()) : juce::var (v);
}

void LiveSync::tokenizeXml (juce::XmlElement& e, bool forSending)
{
    for (int i = e.getNumAttributes(); --i >= 0;)
    {
        if (! sharedProperty (e.getAttributeName (i))) { e.removeAttribute (e.getAttributeName (i)); continue; }
        const auto v = e.getAttributeValue (i);
        if (auto f = audioFileOf (v); f != juce::File())
            e.setAttribute (e.getAttributeName (i), forSending ? outValue (v) : tokenFor (f));
    }
    for (int i = e.getNumChildElements(); --i >= 0;)
    {
        auto* c = e.getChildElement (i);
        if (! sharedType (c->getTagName())) e.removeChildElement (c, true);
        else tokenizeXml (*c, forSending);
    }
}

void LiveSync::localizeXml (juce::XmlElement& e) const
{
    for (int i = 0; i < e.getNumAttributes(); ++i)
        if (e.getAttributeValue (i).startsWith (kMedia))
            e.setAttribute (e.getAttributeName (i), mediaFile (e.getAttributeValue (i)).getFullPathName());
    for (auto* c : e.getChildIterator()) localizeXml (*c);
}

bool LiveSync::needsMedia (const juce::String& text, juce::StringArray* missing) const
{
    bool ok = true;
    for (int at = text.indexOf (kMedia); at >= 0; at = text.indexOf (at + 1, kMedia))
    {
        int end = at + kMedia.length();
        while (end < text.length() && (juce::CharacterFunctions::isLetterOrDigit (text[end]) || text[end] == '.')) ++end;
        const auto tok = text.substring (at, end);
        if (! mediaFile (tok).existsAsFile())
        {
            ok = false;
            if (missing) missing->addIfNotAlreadyThere (tok);
        }
    }
    return ok;
}

void LiveSync::push (juce::DynamicObject::Ptr op, juce::ValueTree target, juce::ValueTree child)
{
    // a run of changes to one property (dragging a fader) is sent once, with its last value
    if (op->getProperty ("k") == "set" && ! pending.empty())
    {
        auto& last = pending.back();
        if (last.op->getProperty ("k") == "set" && last.target == target && last.op->getProperty ("n") == op->getProperty ("n"))
            return;   // the value is read when it is sent
    }
    pending.push_back ({ op, target, child });
}

// ------------------------------------------------------------------ changes made here
void LiveSync::valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& prop)
{
    if (applying || ! sharedProperty (prop) || ! shared (t)) return;
    juce::DynamicObject::Ptr op (new juce::DynamicObject());
    op->setProperty ("k", "set");
    op->setProperty ("n", prop.toString());
    push (op, t);
}

void LiveSync::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child)
{
    if (applying || ! sharedType (child.getType()) || ! shared (parent)) return;
    juce::DynamicObject::Ptr op (new juce::DynamicObject());
    op->setProperty ("k", "add");
    push (op, parent, child);
}

void LiveSync::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int index)
{
    if (applying || ! sharedType (child.getType()) || ! shared (parent)) return;
    juce::DynamicObject::Ptr op (new juce::DynamicObject());
    op->setProperty ("k", "rem");
    op->setProperty ("t", child.getType().toString());
    op->setProperty ("id", child.getProperty ("id").toString());
    int k = 0;   // its place among the siblings of its type (they're still in order)
    for (int c = 0; c < index && c < parent.getNumChildren(); ++c) if (parent.getChild (c).getType() == child.getType()) ++k;
    op->setProperty ("i", k);
    push (op, parent, child);
}

void LiveSync::valueTreeChildOrderChanged (juce::ValueTree& parent, int, int newIndex)
{
    if (applying || ! shared (parent)) return;
    auto child = parent.getChild (newIndex);
    if (! child.isValid() || ! sharedType (child.getType())) return;
    juce::DynamicObject::Ptr op (new juce::DynamicObject());
    op->setProperty ("k", "mov");
    push (op, parent, child);
}

juce::String LiveSync::takeOutgoing()
{
    if (pending.empty()) return {};
    // elements added in this batch go whole (as they are now): changes inside them are already in the copy
    std::vector<juce::ValueTree> addedWhole;
    // (Tracktion fills a new element in while it's being added, so those changes can come before the add itself)
    auto insideAdded = [&] (const juce::ValueTree& t, size_t upTo) {
        for (size_t i = 0; i < upTo; ++i)
            if (pending[i].op->getProperty ("k") == "add" && pending[i].child.isValid())
                for (auto v = t; v.isValid(); v = v.getParent())
                    if (v == pending[i].child) return true;
        return false;
    };
    juce::Array<juce::var> out;
    for (size_t i = 0; i < pending.size(); ++i)
    {
        auto& p = pending[i];
        const auto kind = p.op->getProperty ("k").toString();
        if (kind == "add")
        {
            if (! shared (p.child) || insideAdded (p.target, pending.size())) continue;   // gone again, or inside a bigger copy
            auto xml = p.child.createXml();
            if (! xml) continue;
            tokenizeXml (*xml, true);
            p.op->setProperty ("p", pathOf (p.target));
            p.op->setProperty ("i", sameTypeIndex (p.target, p.child));
            p.op->setProperty ("x", xml->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()));
        }
        else if (kind == "set")
        {
            if (! shared (p.target) || insideAdded (p.target, pending.size())) continue;
            const juce::Identifier prop (p.op->getProperty ("n").toString());
            p.op->setProperty ("p", pathOf (p.target));
            if (p.target.hasProperty (prop)) p.op->setProperty ("v", outValue (p.target[prop]));
            else p.op->setProperty ("k", "del");
        }
        else if (kind == "rem")
        {
            if (! shared (p.target)) continue;
            bool addedHere = false;   // added and removed in the same batch: nothing to send
            for (size_t j = 0; j < i; ++j) if (pending[j].op->getProperty ("k") == "add" && pending[j].child == p.child) addedHere = true;
            if (addedHere || insideAdded (p.target, pending.size())) continue;
            p.op->setProperty ("p", pathOf (p.target));
        }
        else if (kind == "mov")
        {
            if (! shared (p.target) || ! shared (p.child) || insideAdded (p.target, pending.size())) continue;
            p.op->setProperty ("p", pathOf (p.target));
            // the child by its id (its old same-type place would be ambiguous), and its new place among its type
            p.op->setProperty ("c", p.child.getProperty ("id").toString().isNotEmpty() ? stepOf (p.child, p.target) : juce::String());
            p.op->setProperty ("t", p.child.getType().toString());
            p.op->setProperty ("to", sameTypeIndex (p.target, p.child));
        }
        out.add (juce::var (p.op.get()));
    }
    pending.clear();
    sent += out.size();
    return out.isEmpty() ? juce::String() : juce::JSON::toString (juce::var (out), true);
}

std::vector<std::pair<juce::String, juce::File>> LiveSync::takeMediaToUpload()
{
    auto out = std::move (toUpload);
    toUpload.clear();
    return out;
}

// ------------------------------------------------------------------ changes made elsewhere
bool LiveSync::applyIncoming (const juce::String& text, juce::StringArray* missing)
{
    if (! needsMedia (text, missing)) return false;
    const auto ops = juce::JSON::parse (text);
    if (! ops.isArray()) return true;   // nothing usable: skip it
    const juce::ScopedValueSetter<bool> guard (applying, true);
    for (auto& opV : *ops.getArray())
    {
        auto* op = opV.getDynamicObject();
        if (! op) continue;
        const auto kind = op->getProperty ("k").toString();
        auto t = resolve (op->getProperty ("p"));
        if (! t.isValid())   // its element is gone here: the fingerprint check puts it right
        {
            if (getenv ("ROOMTONE_LIVE_DEBUG")) std::fprintf (stderr, "live: not found %s %s\n", kind.toRawUTF8(),
                                                             juce::JSON::toString (op->getProperty ("p"), true).toRawUTF8());
            continue;
        }
        if (kind == "set") t.setProperty (op->getProperty ("n").toString(), inValue (op->getProperty ("v").toString()), nullptr);
        else if (kind == "del") t.removeProperty (op->getProperty ("n").toString(), nullptr);
        else if (kind == "add")
        {
            auto xml = juce::parseXML (op->getProperty ("x").toString());
            if (! xml) continue;
            localizeXml (*xml);
            auto child = juce::ValueTree::fromXml (*xml);
            const auto id = child.getProperty ("id").toString();
            if (id.isNotEmpty())   // already here (sent twice): replace it
                for (auto c : t) if (c.getType() == child.getType() && c.getProperty ("id").toString() == id) { t.removeChild (c, nullptr); break; }
            // before the i-th sibling of its type here, else after the last of its type, else at the end
            const int k = op->getProperty ("i");
            int at = -1, lastOfType = -1, seen = 0;
            for (int c = 0; c < t.getNumChildren(); ++c)
                if (t.getChild (c).getType() == child.getType())
                {
                    if (seen++ == k) { at = c; break; }
                    lastOfType = c;
                }
            if (at < 0 && lastOfType >= 0) at = lastOfType + 1;
            t.addChild (child, at, nullptr);
        }
        else if (kind == "rem")
        {
            const juce::Identifier type (op->getProperty ("t").toString());
            const auto id = op->getProperty ("id").toString();
            juce::ValueTree victim;
            if (id.isNotEmpty())
                for (auto c : t) if (c.getType() == type && c.getProperty ("id").toString() == id) { victim = c; break; }
            if (! victim.isValid() && id.isEmpty()) victim = nthOfType (t, type, (int) op->getProperty ("i"));
            if (victim.isValid()) t.removeChild (victim, nullptr);
        }
        else if (kind == "mov")
        {
            const auto step = op->getProperty ("c").toString();
            auto child = step.isNotEmpty() ? childByStep (t, step) : juce::ValueTree();
            auto dest = nthOfType (t, juce::Identifier (op->getProperty ("t").toString()), (int) op->getProperty ("to"));
            if (child.isValid() && dest.isValid() && child != dest) t.moveChild (t.indexOf (child), t.indexOf (dest), nullptr);
        }
        ++applied;
        if (onApplied) onApplied (t);
    }
    return true;
}

// ------------------------------------------------------------------ staying in step
std::unique_ptr<juce::XmlElement> LiveSync::sharedXml (bool forSending)
{
    auto xml = song.createXml();
    if (xml) tokenizeXml (*xml, forSending);
    return xml;
}

static void canonical (const juce::XmlElement& e, juce::String& out)
{
    juce::StringArray attrs;
    for (int i = 0; i < e.getNumAttributes(); ++i) attrs.add (e.getAttributeName (i) + "=" + e.getAttributeValue (i));
    attrs.sort (false);
    std::vector<const juce::XmlElement*> kids;
    for (auto* c : e.getChildIterator())
        if (c->getNumAttributes() > 0 || c->getNumChildElements() > 0 || c->isTextElement()) kids.push_back (c);   // empty parts: defaults
    std::stable_sort (kids.begin(), kids.end(), [] (auto* x, auto* y) { return x->getTagName() < y->getTagName(); });
    out << "<" << e.getTagName() << " " << attrs.joinIntoString (" ") << ">";
    if (e.isTextElement()) out << e.getText();
    for (auto* c : kids) canonical (*c, out);
    out << "</>";
}

juce::String LiveSync::fingerprint()
{
    auto xml = sharedXml (false);
    if (! xml) return {};
    juce::String text;
    canonical (*xml, text);
    return juce::SHA256 (text.toUTF8()).toHexString().substring (0, 24);
}

juce::String LiveSync::snapshot()
{
    auto xml = sharedXml (true);
    return xml ? xml->toString (juce::XmlElement::TextFormat().singleLine().withoutHeader()) : juce::String();
}

bool LiveSync::applySnapshot (const juce::String& text, juce::StringArray* missing)
{
    if (! needsMedia (text, missing)) return false;
    auto xml = juce::parseXML (text);
    if (! xml || xml->getTagName() != song.getType().toString()) return false;
    localizeXml (*xml);
    const auto incoming = juce::ValueTree::fromXml (*xml);
    const juce::ScopedValueSetter<bool> guard (applying, true);
    // the shared parts are replaced; this computer's own parts (devices, playhead) stay
    for (int i = song.getNumProperties(); --i >= 0;)
        if (sharedProperty (song.getPropertyName (i)) && ! incoming.hasProperty (song.getPropertyName (i)))
            song.removeProperty (song.getPropertyName (i), nullptr);
    for (int i = 0; i < incoming.getNumProperties(); ++i)
        song.setProperty (incoming.getPropertyName (i), incoming[incoming.getPropertyName (i)], nullptr);
    for (int i = song.getNumChildren(); --i >= 0;)
        if (sharedType (song.getChild (i).getType())) song.removeChild (i, nullptr);
    for (auto c : incoming) song.addChild (c.createCopy(), -1, nullptr);
    if (onApplied) onApplied (song);
    return true;
}

} // namespace roomtone
