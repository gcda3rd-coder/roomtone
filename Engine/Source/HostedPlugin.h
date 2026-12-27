// Blenda's full desktop synth (its own screen, all its sounds and controls) as a Roomtone instrument.
// Its whole state is kept in the song. (Lyricore's full suite goes on tracks as an effect: FxPlugin "lyricoreFull".)
#pragma once
#include <tracktion_engine/tracktion_engine.h>

namespace roomtone {

juce::AudioProcessor* makeFullBlenda();     // defined in Hosted/ (Blenda's desktop edition)
// a sound pack whose instruments Blenda's slots can play (presets/<Category>/*.json, instruments/<Category>/*.sfz)
void addBlendaSoundPack (const juce::String& name, const juce::File& presets, const juce::File& instruments);
int blendaPackSoundsForTests (juce::AudioProcessor*);
bool blendaLoadSoundForTests (juce::AudioProcessor*, int slot, const juce::File& preset);
juce::AudioProcessor* makeFullLyricore();   // defined in Hosted/ (Lyricore's desktop edition)
juce::AudioProcessor* makeMasterSession();  // defined in Hosted/MasterSession (the Master Session mastering suite)

// a host play head for the hosted editions: the song's tempo and where it is
struct HostedPlayHead : juce::AudioPlayHead
{
    double bpm = 120, ppq = 0, seconds = 0;
    bool playing = false;
    int num = 4, den = 4;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setTimeInSeconds (seconds);
        p.setIsPlaying (playing);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { num, den });
        return p;
    }
};

class BlendaFullPlugin : public tracktion::Plugin
{
public:
    explicit BlendaFullPlugin (tracktion::PluginCreationInfo);
    ~BlendaFullPlugin() override;
    static const char* getPluginName() { return "Blenda (full)"; }
    static const char* xmlTypeName;
    juce::String getName() const override { return "Blenda"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return "Blenda"; }
    juce::String getSelectableDescription() override { return "Blenda synth"; }
    bool takesMidiInput() override { return true; }
    bool takesAudioInput() override { return false; }
    bool isSynth() override { return true; }
    bool producesAudioWhenNoAudioInput() override { return true; }
    int getNumOutputChannelsGivenInputs (int) override { return 2; }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override { return 4.0; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void deinitialise() override;
    void reset() override {}
    void applyToBuffer (const tracktion::PluginRenderContext&) override;
    void flushPluginStateToValueTree() override;
    juce::AudioProcessor* processor() { return proc.get(); }
    juce::String soundName() const;
private:
    std::unique_ptr<juce::AudioProcessor> proc;
    HostedPlayHead head;
    juce::MidiBuffer midi;
    double sr = 48000;
    bool ready = false;
};

} // namespace roomtone
