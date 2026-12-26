#include "PluginProcessor.h"
namespace roomtone { juce::AudioProcessor* makeFullBlenda() { return new blenda::desktop::BlendaProcessor(); } }
