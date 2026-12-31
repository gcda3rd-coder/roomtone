#include "NudgePlugin.h"

namespace roomtone {

namespace te = tracktion;
const char* NudgePlugin::xmlTypeName = "roomtoneNudge";

NudgePlugin::NudgePlugin (te::PluginCreationInfo info) : Plugin (info)
{
    readState();
    state.addListener (&watch);
}

NudgePlugin::~NudgePlugin()
{
    state.removeListener (&watch);
    notifyListenersOfDeletion();
}

void NudgePlugin::readState()
{
    const double v = juce::jlimit (-kMaxMs, kMaxMs, (double) state.getProperty ("nudgeMs", 0.0));
    if (v != ms.load())
    {
        ms = v;
        edit.restartPlayback();   // the delay it reports changed: the engine lines the tracks up again
    }
}

void NudgePlugin::setNudgeMs (double v, juce::UndoManager* um)
{
    state.setProperty ("nudgeMs", juce::jlimit (-kMaxMs, kMaxMs, v), um);
}

void NudgePlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sr = info.sampleRate;
    const int maxD = (int) std::ceil (kMaxMs / 1000.0 * sr) + 8;
    ringL.assign ((size_t) maxD, 0.0f);
    ringR.assign ((size_t) maxD, 0.0f);
    pos = 0;
}

void NudgePlugin::reset()
{
    std::fill (ringL.begin(), ringL.end(), 0.0f);
    std::fill (ringR.begin(), ringR.end(), 0.0f);
}

void NudgePlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0 || ringL.empty()) return;
    const int d = juce::jlimit (0, (int) ringL.size() - 1, (int) std::lround (juce::jmax (0.0, ms.load()) / 1000.0 * sr));
    if (d != delaySamples) { reset(); delaySamples = d; }
    if (d == 0) return;   // earlier, or no nudge: the engine's compensation does it (nothing to do here)
    auto& buf = *fc.destBuffer;
    float* L = buf.getWritePointer (0, fc.bufferStartSample);
    float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1, fc.bufferStartSample) : nullptr;
    const int size = (int) ringL.size();
    for (int i = 0; i < fc.bufferNumSamples; ++i)
    {
        const int rd = (pos - d + size) % size;
        const float l = L[i], r = R ? R[i] : 0.0f;
        L[i] = ringL[(size_t) rd];
        if (R) R[i] = ringR[(size_t) rd];
        ringL[(size_t) pos] = l;
        ringR[(size_t) pos] = r;
        pos = (pos + 1) % size;
    }
}

} // namespace roomtone
