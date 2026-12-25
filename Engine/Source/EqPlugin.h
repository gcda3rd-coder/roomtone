// The 6-band EQ (roomtone::fx::Eq6) as a Tracktion plug-in: settings live in the song (with undo), the audio thread
// picks them up without locking, and the recent audio is kept for the display's spectrum.
#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include "roomtone/fx/Eq6.h"
#include <atomic>

namespace roomtone {

class EqPlugin : public tracktion::Plugin
{
public:
    explicit EqPlugin (tracktion::PluginCreationInfo);
    ~EqPlugin() override;

    static const char* getPluginName() { return "Roomtone EQ"; }
    static const char* xmlTypeName;

    juce::String getName() const override { return "EQ"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getShortName (int) override { return "EQ"; }
    juce::String getSelectableDescription() override { return "Roomtone 6-band EQ"; }
    void initialise (const tracktion::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    int getNumOutputChannelsGivenInputs (int n) override { return juce::jmin (n, 2); }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    void applyToBuffer (const tracktion::PluginRenderContext&) override;

    // message thread
    fx::EqBand band (int i) const { return bands[(size_t) i]; }
    void setBand (int i, const fx::EqBand&, juce::UndoManager*);
    double responseDb (double f) const { return display.responseDb (f); }
    double bandResponseDb (int i, double f) const { return display.bandResponseDb (i, f); }
    // copies the latest `n` mono samples (newest last); returns the sample rate
    double recentAudio (float* out, int n) const;

    static juce::String encode (const fx::EqBand&);
    static fx::EqBand decode (const juce::String&);

private:
    void readState();
    struct StateWatcher : juce::ValueTree::Listener
    {
        explicit StateWatcher (EqPlugin& o) : owner (o) {}
        void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier& id) override
        {
            if (t == owner.state && id.toString().startsWith ("band"))
                owner.readState();
        }
        EqPlugin& owner;
    } watcher { *this };

    std::array<fx::EqBand, fx::Eq6::kBands> bands {};
    fx::Eq6 display;   // message-thread copy for drawing the curve

    fx::Eq6 eq;        // audio thread
    juce::SpinLock pendingLock;
    std::array<fx::EqBand, fx::Eq6::kBands> pending {};
    std::atomic<bool> dirty { true };
    double sr = 48000;

    static constexpr int kRing = 16384;
    std::vector<float> ring = std::vector<float> (kRing, 0.0f);
    std::atomic<int> ringPos { 0 };
};

} // namespace roomtone
