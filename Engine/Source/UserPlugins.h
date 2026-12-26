// Your own plug-ins (VST3 on Windows and Mac, AU / AUv3 on Mac and iPad): one scan, shared with Blenda (the list is
// kept in Blenda's plugins.xml, so a plug-in found by either is offered in both).
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <memory>
#include <optional>

namespace roomtone::userplugins {

juce::AudioPluginFormatManager& formats();          // message thread
juce::Array<juce::PluginDescription> all();         // everything scanned (re-read from disk when the file changes)
std::optional<juce::PluginDescription> find (const juce::String& identifier);
juce::String idOf (const juce::PluginDescription&);
juce::StringArray folders();                         // where VST3s are looked for (the standard places + yours)
void addFolder (const juce::File&);
void scan (std::function<void()> done);              // in the background; done on the message thread
bool scanning();
juce::String status();
juce::File listFile();

// opens one (AUv3 must open without blocking): done on the message thread, with nullptr and a reason on failure
void open (const juce::PluginDescription&, double sampleRate, int block,
           std::function<void (std::unique_ptr<juce::AudioPluginInstance>, juce::String)> done);

} // namespace roomtone::userplugins
