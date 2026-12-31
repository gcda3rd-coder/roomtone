#include "HostedPlugin.h"
#include "HostedParams.h"

namespace roomtone {

namespace te = tracktion;
const char* BlendaFullPlugin::xmlTypeName = "roomtoneBlendaFull";
static const juce::Identifier kHostedState ("hostedState");

BlendaFullPlugin::BlendaFullPlugin (te::PluginCreationInfo info) : Plugin (info)
{
    proc.reset (makeFullBlenda());
    proc->setPlayHead (&head);
    juce::MemoryBlock mb;
    if (mb.fromBase64Encoding (state[kHostedState].toString()) && mb.getSize() > 0)
        proc->setStateInformation (mb.getData(), (int) mb.getSize());
    for (auto& hp : makeHostedParams (*this, *proc)) addAutomatableParameter (hp);   // Blenda's knobs can be automated
    latencyWatch.o = this;
    latencyWatch.startTimer (500);
}

BlendaFullPlugin::~BlendaFullPlugin()
{
    latencyWatch.stopTimer();
    removeHostedParams (*this);
    notifyListenersOfDeletion();
    if (proc) proc->releaseResources();
}

juce::String BlendaFullPlugin::soundName() const
{
    return proc && proc->getNumPrograms() > 0 ? proc->getProgramName (proc->getCurrentProgram()) : juce::String ("Blenda");
}

void BlendaFullPlugin::flushPluginStateToValueTree()
{
    Plugin::flushPluginStateToValueTree();
    if (! proc) return;
    juce::MemoryBlock mb;
    proc->getStateInformation (mb);
    state.setProperty (kHostedState, mb.toBase64Encoding(), nullptr);
}

void BlendaFullPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sr = info.sampleRate;
    const int block = juce::jmax (512, info.blockSizeSamples);
    proc->setPlayConfigDetails (0, 2, sr, block);
    proc->prepareToPlay (sr, block);
    midi.ensureSize (4096);
    ready = true;
}

void BlendaFullPlugin::deinitialise()
{
    ready = false;
    if (proc) proc->releaseResources();
}

void BlendaFullPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;
    auto& buf = *fc.destBuffer;
    buf.clear (fc.bufferStartSample, fc.bufferNumSamples);
    if (! ready || buf.getNumChannels() < 1) return;
    const int n = fc.bufferNumSamples;
    midi.clear();
    if (fc.bufferForMidiMessages)
    {
        if (fc.bufferForMidiMessages->isAllNotesOff)
            for (int ch = 1; ch <= 16; ++ch) midi.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
        for (auto& m : *fc.bufferForMidiMessages)
        {
            const int at = juce::jlimit (fc.bufferStartSample, fc.bufferStartSample + n - 1, juce::roundToInt (m.getTimeStamp() * sr)) - fc.bufferStartSample;
            midi.addEvent (m, at);
        }
    }
    head.bpm = edit.tempoSequence.getTempos()[0]->getBpm();
    head.ppq = edit.tempoSequence.toBeats (fc.editTime.getStart()).inBeats();
    head.seconds = fc.editTime.getStart().inSeconds();
    head.playing = fc.isPlaying;
    float* chans[2] = { buf.getWritePointer (0, fc.bufferStartSample),
                        buf.getNumChannels() > 1 ? buf.getWritePointer (1, fc.bufferStartSample) : nullptr };
    if (! chans[1])
    {
        juce::AudioBuffer<float> tmp (2, n);
        tmp.clear();
        proc->processBlock (tmp, midi);
        buf.copyFrom (0, fc.bufferStartSample, tmp, 0, 0, n);
        buf.addFrom (0, fc.bufferStartSample, tmp, 1, 0, n);
        buf.applyGain (0, fc.bufferStartSample, n, 0.5f);
        return;
    }
    juce::AudioBuffer<float> view (chans, 2, n);
    proc->processBlock (view, midi);
}

} // namespace roomtone
