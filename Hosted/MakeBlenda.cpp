#include "PluginProcessor.h"
namespace roomtone {
juce::AudioProcessor* makeFullBlenda() { return new blenda::desktop::BlendaProcessor(); }
void addBlendaSoundPack (const juce::String& name, const juce::File& presets, const juce::File& instruments)
{
    blenda::desktop::BlendaProcessor::addSoundPack (name, presets, instruments);
}
}

namespace roomtone {
// tests: how many pack sounds Blenda lists, and one loaded into a slot
int blendaPackSoundsForTests (juce::AudioProcessor* p) { return (int) static_cast<blenda::desktop::BlendaProcessor*> (p)->packSounds().size(); }
bool blendaLoadSoundForTests (juce::AudioProcessor* p, int slot, const juce::File& f)
{
    return static_cast<blenda::desktop::BlendaProcessor*> (p)->loadSoundIntoSlot (slot, f);
}
}
