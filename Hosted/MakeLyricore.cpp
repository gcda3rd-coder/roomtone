#include "PluginProcessor.h"
namespace roomtone { juce::AudioProcessor* makeFullLyricore() { return new lyricore::desktop::LyricoreProcessor(); } }
