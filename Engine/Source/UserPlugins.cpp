#include "UserPlugins.h"
#include <atomic>

namespace roomtone::userplugins {
namespace {

struct State
{
    juce::AudioPluginFormatManager formats;
    juce::KnownPluginList known;
    juce::Time loadedAt;
    juce::CriticalSection lock;
    juce::String status;
    std::atomic<bool> scanning { false };
    std::unique_ptr<juce::Thread> thread;
    State() { juce::addDefaultFormatsToManager (formats); }   // VST3 on Windows/Mac, AU/AUv3 on Mac and iPad
    ~State() { if (thread) thread->stopThread (60000); }
};

State& st()
{
    static State s;
    return s;
}

std::unique_ptr<juce::XmlElement> readFile()
{
    return juce::XmlDocument::parse (listFile());
}

void reloadIfChanged()
{
    auto& s = st();
    const auto f = listFile();
    if (! f.existsAsFile() || f.getLastModificationTime() == s.loadedAt) return;
    if (auto xml = readFile())
        if (auto* list = xml->getChildByName ("KNOWNPLUGINS"))
        {
            juce::KnownPluginList fromFile;
            fromFile.recreateFromXml (*list);
            for (const auto& d : fromFile.getTypes()) s.known.addType (d);
        }
    s.loadedAt = f.getLastModificationTime();
}

// writes the list back, keeping what Blenda keeps there (your folders, favourites, recently used)
void save()
{
    auto& s = st();
    auto root = readFile();
    if (! root) root = std::make_unique<juce::XmlElement> ("BLENDAPLUGINS");
    if (auto* old = root->getChildByName ("KNOWNPLUGINS")) root->removeChildElement (old, true);
    if (auto list = s.known.createXml()) root->insertChildElement (list.release(), 0);
    root->writeTo (listFile());
    s.loadedAt = listFile().getLastModificationTime();
}

struct Scanner : juce::Thread
{
    std::function<void()> done;
    explicit Scanner (std::function<void()> d) : juce::Thread ("Roomtone plug-in scan"), done (std::move (d)) {}
    void run() override
    {
        auto& s = st();
        int failed = 0;
        for (auto* format : s.formats.getFormats())
        {
            juce::FileSearchPath path;
            for (const auto& f : folders()) path.add (juce::File (f));
            const auto pedal = listFile().getSiblingFile ("scan-in-progress.txt");   // a plug-in that crashes the scan is skipped next time
            juce::PluginDirectoryScanner scanner (s.known, *format, path, true, pedal, false);
            juce::String name;
            while (! threadShouldExit())
            {
                {
                    const juce::ScopedLock sl (s.lock);
                    s.status = "Scanning " + scanner.getNextPluginFileThatWillBeScanned() + " ("
                               + juce::String (juce::roundToInt (scanner.getProgress() * 100.f)) + "%)";
                }
                if (! scanner.scanNextFile (true, name)) break;
            }
            failed += scanner.getFailedFiles().size();
        }
        {
            const juce::ScopedLock sl (s.lock);
            int fx = 0, inst = 0;
            for (const auto& d : s.known.getTypes()) (d.isInstrument ? inst : fx)++;
            s.status = "Found " + juce::String (fx) + " effect(s) and " + juce::String (inst) + " instrument(s)"
                       + (failed ? ", " + juce::String (failed) + " could not be read" : juce::String());
        }
        juce::MessageManager::callAsync ([d = done] {
            save();
            st().scanning = false;
            if (d) d();
        });
    }
};

} // namespace

juce::File listFile()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Blenda");
    dir.createDirectory();
    return dir.getChildFile ("plugins.xml");
}

juce::AudioPluginFormatManager& formats() { return st().formats; }

juce::Array<juce::PluginDescription> all()
{
    reloadIfChanged();
    auto out = st().known.getTypes();
    std::sort (out.begin(), out.end(), [] (const auto& a, const auto& b) {
        return a.manufacturerName.compareIgnoreCase (b.manufacturerName) < 0
            || (a.manufacturerName.equalsIgnoreCase (b.manufacturerName) && a.name.compareIgnoreCase (b.name) < 0);
    });
    return out;
}

std::optional<juce::PluginDescription> find (const juce::String& id)
{
    reloadIfChanged();
    for (const auto& d : st().known.getTypes())
        if (idOf (d) == id) return d;
    return std::nullopt;
}

juce::String idOf (const juce::PluginDescription& d) { return d.createIdentifierString(); }

juce::StringArray folders()
{
    juce::StringArray out;
    for (auto* f : st().formats.getFormats())
        for (int i = 0; i < f->getDefaultLocationsToSearch().getNumPaths(); ++i)
            out.addIfNotAlreadyThere (f->getDefaultLocationsToSearch()[i].getFullPathName());
    if (auto xml = readFile())
        if (auto* fs = xml->getChildByName ("FOLDERS"))
            for (auto* f : fs->getChildIterator()) out.addIfNotAlreadyThere (f->getStringAttribute ("path"));
    out.removeEmptyStrings();
    return out;
}

void addFolder (const juce::File& dir)
{
    auto root = readFile();
    if (! root) root = std::make_unique<juce::XmlElement> ("BLENDAPLUGINS");
    auto* fs = root->getChildByName ("FOLDERS");
    if (! fs) fs = root->createNewChildElement ("FOLDERS");
    for (auto* f : fs->getChildIterator()) if (f->getStringAttribute ("path") == dir.getFullPathName()) return;
    fs->createNewChildElement ("FOLDER")->setAttribute ("path", dir.getFullPathName());
    root->writeTo (listFile());
}

void scan (std::function<void()> done)
{
    auto& s = st();
    if (s.scanning.exchange (true)) return;
    reloadIfChanged();
    if (s.thread) s.thread->stopThread (1000);
    s.thread = std::make_unique<Scanner> (std::move (done));
    s.thread->startThread();
}

bool scanning() { return st().scanning.load(); }

juce::String status()
{
    const juce::ScopedLock sl (st().lock);
    return st().status;
}

void open (const juce::PluginDescription& d, double sr, int block,
           std::function<void (std::unique_ptr<juce::AudioPluginInstance>, juce::String)> done)
{
    // always asynchronous: AUv3 (iPad, Mac) needs it, and a slow VST3 doesn't freeze the song while it opens
    st().formats.createPluginInstanceAsync (d, sr, block, [done] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& err) {
        done (std::move (p), err);
    });
}

} // namespace roomtone::userplugins
