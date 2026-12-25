#include "EqPlugin.h"

namespace roomtone {

namespace te = tracktion;
const char* EqPlugin::xmlTypeName = "roomtoneEq6";

static juce::Identifier bandId (int i) { return juce::Identifier ("band" + juce::String (i)); }

// a new EQ starts with sensible, switched-off bands spread across the range
static fx::EqBand defaultBand (int i)
{
    fx::EqBand b;
    const double f[] = { 40, 160, 500, 1600, 5000, 12000 };
    const fx::Shape s[] = { fx::Shape::LowCut, fx::Shape::LowShelf, fx::Shape::Bell, fx::Shape::Bell,
                            fx::Shape::HighShelf, fx::Shape::HighCut };
    b.freq = f[i];
    b.shape = s[i];
    b.q = 0.7071;
    b.slope = 12;
    return b;
}

juce::String EqPlugin::encode (const fx::EqBand& b)
{
    juce::StringArray v;
    v.add (b.on ? "1" : "0");
    v.add (juce::String ((int) b.shape));
    v.add (juce::String (b.freq, 3));
    v.add (juce::String (b.gainDb, 3));
    v.add (juce::String (b.q, 4));
    v.add (juce::String (b.slope));
    v.add (juce::String ((int) b.place));
    v.add (b.dynamic ? "1" : "0");
    v.add (juce::String (b.threshold, 2));
    v.add (juce::String (b.range, 2));
    v.add (juce::String (b.attackMs, 2));
    v.add (juce::String (b.releaseMs, 2));
    return v.joinIntoString (",");
}

fx::EqBand EqPlugin::decode (const juce::String& s)
{
    fx::EqBand b;
    auto v = juce::StringArray::fromTokens (s, ",", "");
    if (v.size() < 7)
        return b;
    b.on = v[0] == "1";
    b.shape = (fx::Shape) juce::jlimit (0, (int) fx::Shape::Tilt, v[1].getIntValue());
    b.freq = juce::jlimit (10.0, 22000.0, v[2].getDoubleValue());
    b.gainDb = juce::jlimit (-30.0, 30.0, v[3].getDoubleValue());
    b.q = juce::jlimit (0.1, 40.0, v[4].getDoubleValue());
    b.slope = juce::jlimit (6, 96, v[5].getIntValue());
    b.place = (fx::Placement) juce::jlimit (0, (int) fx::Placement::Right, v[6].getIntValue());
    if (v.size() >= 12)
    {
        b.dynamic = v[7] == "1";
        b.threshold = v[8].getDoubleValue();
        b.range = v[9].getDoubleValue();
        b.attackMs = v[10].getDoubleValue();
        b.releaseMs = v[11].getDoubleValue();
    }
    return b;
}

EqPlugin::EqPlugin (te::PluginCreationInfo info) : Plugin (info)
{
    for (int i = 0; i < fx::Eq6::kBands; ++i)
        if (! state.hasProperty (bandId (i)))
            state.setProperty (bandId (i), encode (defaultBand (i)), nullptr);
    display.prepare (48000);
    readState();
    state.addListener (&watcher);
}

EqPlugin::~EqPlugin()
{
    state.removeListener (&watcher);
    notifyListenersOfDeletion();
}

void EqPlugin::readState()
{
    for (int i = 0; i < fx::Eq6::kBands; ++i)
    {
        bands[(size_t) i] = decode (state[bandId (i)].toString());
        display.setBand (i, bands[(size_t) i]);
    }
    {
        const juce::SpinLock::ScopedLockType sl (pendingLock);
        pending = bands;
    }
    dirty = true;
}

void EqPlugin::setBand (int i, const fx::EqBand& b, juce::UndoManager* um)
{
    if (juce::isPositiveAndBelow (i, fx::Eq6::kBands))
        state.setProperty (bandId (i), encode (b), um);
}

void EqPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sr = info.sampleRate;
    eq.prepare (sr);
    eq.reset();
    dirty = true;
}

void EqPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;
    if (dirty.load (std::memory_order_acquire))
    {
        const juce::SpinLock::ScopedTryLockType sl (pendingLock);
        if (sl.isLocked())
        {
            for (int i = 0; i < fx::Eq6::kBands; ++i)
                eq.setBand (i, pending[(size_t) i]);
            dirty = false;
        }
    }
    auto& buf = *fc.destBuffer;
    const int n = fc.bufferNumSamples;
    float* L = buf.getWritePointer (0, fc.bufferStartSample);
    float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1, fc.bufferStartSample) : L;
    eq.process (L, R, n);

    int p = ringPos.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) p] = 0.5f * (L[i] + R[i]);
        p = (p + 1) & (kRing - 1);
    }
    ringPos.store (p, std::memory_order_release);
}

double EqPlugin::recentAudio (float* out, int n) const
{
    n = juce::jmin (n, kRing);
    int p = ringPos.load (std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        out[i] = ring[(size_t) ((p - n + i + kRing) & (kRing - 1))];
    return sr;
}

} // namespace roomtone
