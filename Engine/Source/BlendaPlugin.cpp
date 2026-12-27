#include "BlendaPlugin.h"
#include <thread>

namespace roomtone {

namespace te = tracktion;
using namespace blenda::engine;

const char* BlendaPlugin::xmlTypeName = "roomtoneBlenda";

BlendaLibrary& BlendaLibrary::get()
{
    static BlendaLibrary lib;
    return lib;
}

bool BlendaLibrary::setFolder (const std::string& d)
{
    if (d == dir && found > 0) return true;
    if (! juce::File (d).isDirectory()) return false;
    const int n = bank.scanLibrary (d);
    if (n > 0) { dir = d; found = n; }
    return n > 0;
}

bool BlendaLibrary::addFolder (const std::string& d)
{
    for (auto& e : extras) if (e == d) return true;
    if (d == dir || ! juce::File (d).isDirectory()) return false;
    const int n = bank.scanLibrary (d);
    if (n > 0) extras.push_back (d);
    return n > 0;
}

BlendaPlugin::BlendaPlugin (te::PluginCreationInfo info) : Plugin (info)
{
    synth.setSampleBank (&BlendaLibrary::get().bank);
    if (isSampler()) applySampler(); else applyFromState();
    state.addListener (&watch);
}

BlendaPlugin::~BlendaPlugin()
{
    state.removeListener (&watch);
    notifyListenersOfDeletion();
}

void BlendaPlugin::applyFromState()
{
    if (isSampler()) return;   // the sampler builds its own sound
    const auto json = state[jsonId].toString();
    if (json == appliedJson) return;
    Preset p;
    if (json.isNotEmpty() && ! p.parse (json.toStdString()))
        return;
    // keep the audio thread out while the sound changes (it plays silence for those few ms)
    swapping = true;
    if (prepared) std::this_thread::sleep_for (std::chrono::milliseconds (25));
    {
        std::lock_guard<std::mutex> l (BlendaLibrary::get().loading);
        synth.stopAllVoices();
        if (json.isNotEmpty())
            p.apply (synth, &BlendaLibrary::get().bank, nullptr, true);
        else
            Preset().apply (synth, &BlendaLibrary::get().bank, nullptr, true);   // the default sound
    }
    appliedJson = json;
    cur = json.isNotEmpty() ? p : Preset();
    for (int i = 0; i < blenda::params::kNumParams; ++i) base[(size_t) i] = synth.params().get (i);
    morphed.clear();
    swapping = false;
    applyMorph();
}

// ------------------------------------------------------------------ editing
float BlendaPlugin::param (const std::string& id) const
{
    const int i = blenda::params::indexOfId (id.c_str());
    return i < 0 ? 0.f : base[(size_t) i];
}

float BlendaPlugin::playedParam (const std::string& id) const
{
    const int i = blenda::params::indexOfId (id.c_str());
    return i < 0 ? 0.f : synth.params().get (i);
}

bool BlendaPlugin::setParam (const std::string& id, float v, juce::UndoManager* um)
{
    if (isSampler()) return false;
    const int i = blenda::params::indexOfId (id.c_str());
    if (i < 0) return false;
    v = blenda::params::clampPlain (blenda::params::defOf (i), v);
    if (blenda::params::defOf (i).discrete()) v = std::round (v);
    base[(size_t) i] = v;
    bool found = false;
    for (auto& [k, val] : cur.params) if (k == id) { val = v; found = true; }
    if (! found) cur.params.push_back ({ id, v });
    synth.params().set (i, v);
    applyMorph();   // the wheel's character stays on top of the edit
    const juce::String json (cur.toJson());
    appliedJson = json;   // already playing: no need to load the sound again
    state.setProperty (jsonId, json, um);
    return true;
}

std::string BlendaPlugin::layerSource (int l) const
{
    return l >= 0 && l < blenda::params::kNumLayers ? cur.sources[l] : std::string();
}

bool BlendaPlugin::setLayerSource (int l, const std::string& src, juce::UndoManager* um)
{
    if (isSampler() || l < 0 || l >= blenda::params::kNumLayers) return false;
    Preset p = cur;
    p.sources[l] = src;
    state.setProperty (jsonId, juce::String (p.toJson()), um);   // loads the instrument (the listener applies it)
    return true;
}

std::string BlendaPlugin::macroName (int m) const
{
    if (m < 0 || m >= Synth::kMacros) return {};
    return cur.macroNames[m].empty() ? std::string (defaultMacroName (m + 1)) : cur.macroNames[m];
}

bool BlendaPlugin::macroUsed (int m) const
{
    for (auto& x : cur.macros) if (x.macro == m + 1 && std::abs (x.depth) > 0) return true;
    return false;
}

const char* BlendaPlugin::morphDirectionName (int i)
{
    static const char* n[kMorphDirections] = { "Bright", "Wide", "Space", "Warm", "Grit", "Motion" };
    return i >= 0 && i < kMorphDirections ? n[i] : "";
}

void BlendaPlugin::setMorph (float x, float y, juce::UndoManager* um)
{
    const float r = std::sqrt (x * x + y * y);
    if (r > 1.f) { x /= r; y /= r; }
    state.setProperty (morphXId, x, um);
    state.setProperty (morphYId, y, um);
}

bool BlendaPlugin::resetEdits (juce::UndoManager* um)
{
    if (isSampler()) return false;
    state.removeProperty (morphXId, um);
    state.removeProperty (morphYId, um);
    if (state[originalId].toString().isNotEmpty()) state.setProperty (jsonId, state[originalId], um);
    applyMorph();
    return true;
}

// The wheel: six directions 60 degrees apart (Bright at the right, going round anticlockwise). Each one's
// amount is the distance from the centre, shared between the two nearest directions. The changes are made on
// top of the sound's own values, so the centre is always the sound as it is.
void BlendaPlugin::applyMorph()
{
    if (isSampler()) return;
    using namespace blenda::params;
    auto& st = synth.params();
    for (int i : morphed) st.set (i, base[(size_t) i]);   // undo last time's changes
    morphed.clear();
    const auto m = morph();
    const float r = juce::jlimit (0.f, 1.f, std::sqrt (m.x * m.x + m.y * m.y));
    if (r < 0.002f) return;
    float w[kMorphDirections] = {};
    const float ang = std::atan2 (m.y, m.x) * 180.f / juce::MathConstants<float>::pi;   // y up
    for (int k = 0; k < kMorphDirections; ++k)
    {
        float d = std::abs (std::remainder (ang - 60.f * (float) k, 360.f));
        w[k] = r * std::max (0.f, 1.f - d / 60.f);
    }
    const float bright = w[0], wide = w[1], space = w[2], warm = w[3], grit = w[4], motion = w[5];
    auto add = [&] (int i, float delta) {
        st.set (i, base[(size_t) i] + delta);
        morphed.push_back (i);
    };
    auto setTo = [&] (int i, float v) { st.set (i, v); morphed.push_back (i); };
    for (int l = 0; l < kNumLayers; ++l)
    {
        if (base[(size_t) layerIndex (l, On)] < 0.5f) continue;
        const int eng = (int) base[(size_t) layerIndex (l, LayerParam::Engine)];
        // Bright / Warm: the layer's EQ (every engine has it), the filter if it is on
        add (layerIndex (l, EqHigh), 9.f * bright - 9.f * warm);
        add (layerIndex (l, EqLow), -2.f * bright + 4.f * warm);
        const int ft = (int) base[(size_t) layerIndex (l, FiltType)];
        const float cut = base[(size_t) layerIndex (l, Cutoff)];
        if (ft != 0) setTo (layerIndex (l, Cutoff), cut * std::exp2 (1.5f * bright - 3.f * warm));
        else if (warm > 0.f) { setTo (layerIndex (l, FiltType), 2.f); setTo (layerIndex (l, Cutoff), 20000.f * std::exp2 (-4.3f * warm)); }
        if (eng == 1) add (layerIndex (l, E2), 30.f * bright - 30.f * warm);   // the sample engine's own tone
        if (std::abs (base[(size_t) layerIndex (l, EqMid)]) < 0.01f && bright > 0.f)   // presence, if the mid band is free
        {
            setTo (layerIndex (l, EqMidFreq), 3500.f);
            add (layerIndex (l, EqMid), 6.f * bright);
        }
        // Wide: the stereo width of the sound itself, unison spread
        if (eng == 1) add (layerIndex (l, E3), 45.f * wide);
        add (layerIndex (l, UniSpread), 40.f * wide);
        // Space: more reverb; Motion: vibrato, tremolo and a touch of echo
        add (layerIndex (l, Send1), 50.f * space);
        add (layerIndex (l, L1Pitch), 14.f * motion);
        add (layerIndex (l, L1Amp), 22.f * motion);
        add (layerIndex (l, Send2), 30.f * motion);
        // Grit and the wide ensemble use the layer's free effect slots (not the ones the sound uses)
        int freeSlots[3], nFree = 0;
        for (int fx = 2; fx >= 0; --fx)
            if ((int) base[(size_t) layerIndex (l, LayerParam (Fx1Type + fx * 5))] == 0) freeSlots[nFree++] = fx;
        int used = 0;
        auto useSlot = [&] (int type, float p1, float p2, float p3, float mix) {
            if (used >= nFree) return false;
            const int fx = freeSlots[used++];
            const int t0 = layerIndex (l, LayerParam (Fx1Type + fx * 5));
            setTo (t0, (float) type); setTo (t0 + 1, p1); setTo (t0 + 2, p2); setTo (t0 + 3, p3); setTo (t0 + 4, mix);
            return true;
        };
        if (grit > 0.f && ! useSlot (5, 25.f + 50.f * grit, 20.f, 45.f, 90.f * grit) && ft != 0)
            add (layerIndex (l, FiltDrive), 60.f * grit);
        if (wide > 0.f) useSlot (2, 40.f, 30.f, 0.f, 55.f * wide);
    }
    add (globalIndex (RevSize), 25.f * space);
}

bool BlendaPlugin::setSampler (const std::string& path, int mode, juce::UndoManager* um)
{
    if (! juce::File (path).existsAsFile()) return false;
    state.setProperty (nameId, "Sampler: " + juce::File (path).getFileNameWithoutExtension(), um);
    state.setProperty (modeId, mode, um);
    state.setProperty (fileId, juce::String (path), um);
    applySampler();
    return ! slices.empty() || mode == chromatic;
}

// hits in the audio: where the level jumps well above what came just before (at least 90 ms apart, at most 16)
std::vector<int> findAudioHits (const std::vector<float>& m, double sr)
{
    const int hop = 256;
    std::vector<float> env;
    for (size_t i = 0; i + hop <= m.size(); i += hop)
    {
        double e = 0;
        for (int k = 0; k < hop; ++k) e += m[i + (size_t) k] * m[i + (size_t) k];
        env.push_back ((float) (10 * std::log10 (e / hop + 1e-12)));
    }
    std::vector<int> hits;
    const int look = (int) (0.1 * sr / hop), gap = (int) (0.09 * sr / hop);
    float loudest = -200;
    for (float e : env) loudest = std::max (loudest, e);
    for (int i = 1; i < (int) env.size(); ++i)
    {
        float before = 200;
        for (int k = std::max (0, i - look); k < i; ++k) before = std::min (before, env[(size_t) k]);
        const bool rising = env[(size_t) i] - env[(size_t) i - 1] > 4;   // the level is going up now, not just high
        const bool jump = rising && env[(size_t) i] - before > 9 && env[(size_t) i] > loudest - 40;
        if (jump && (hits.empty() || i - hits.back() / hop >= gap))
            hits.push_back (i * hop);
        if (hits.size() >= 16) break;
    }
    if (hits.empty() || hits.front() > (int) (0.02 * sr)) hits.insert (hits.begin(), 0);
    if (hits.size() > 16) hits.resize (16);
    return hits;
}

void BlendaPlugin::applySampler()
{
    const juce::String key = state[fileId].toString() + "|" + state[modeId].toString();
    const int tune = juce::jlimit (-24, 24, (int) state[tuneId]);
    if (isSampler() && key == appliedSampler && tune != appliedTune && prepared)   // only the tune changed: no reload
    {
        if ((int) state[modeId] == chromatic)
        {
            const int ti = blenda::params::indexOfId ("l1.transpose");
            if (ti >= 0) synth.params().set (ti, (float) tune);
            appliedTune = tune;
            return;
        }
        appliedSampler = {};   // slices: rebuilt, each slice tuned
    }
    if (! isSampler() || (key == appliedSampler && tune == appliedTune)) return;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (state[fileId].toString())));
    if (! r || r->lengthInSamples <= 0) return;
    const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 120));   // 2 minutes at most
    juce::AudioBuffer<float> b (2, n);
    b.clear();
    r->read (&b, 0, n, 0, true, true);
    std::vector<float> L (b.getReadPointer (0), b.getReadPointer (0) + n), R (b.getReadPointer (1), b.getReadPointer (1) + n);
    if (r->numChannels == 1) R = L;
    sampleSeconds = n / r->sampleRate;

    auto bank = std::make_unique<SampleBank>();
    const int inst = bank->addInstrument ("Sampler");
    const int mode = juce::jlimit (0, 2, (int) state[modeId]);
    std::vector<double> starts;
    if (mode == chromatic)
    {
        SampleZone z; z.root = 60; z.loKey = 0; z.hiKey = 127; z.sampleRate = (float) r->sampleRate;
        bank->addZone (inst, z, L, R);
    }
    else
    {
        std::vector<int> at;
        if (mode == autoSlices)
        {
            std::vector<float> mono ((size_t) n);
            for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (L[(size_t) i] + R[(size_t) i]);
            at = findAudioHits (mono, r->sampleRate);
        }
        if (at.size() < 2)   // no clear hits (or 16 equal slices asked for)
        {
            at.clear();
            for (int i = 0; i < 16; ++i) at.push_back ((int) ((juce::int64) n * i / 16));
        }
        for (size_t i = 0; i < at.size(); ++i)
        {
            const int a = at[i], e = i + 1 < at.size() ? at[i + 1] : n;
            if (e - a < 64) continue;
            std::vector<float> sl (L.begin() + a, L.begin() + e), sr2 (R.begin() + a, R.begin() + e);
            const int fade = std::min (64, (e - a) / 4);   // no click at the slice's end
            for (int k = 0; k < fade; ++k)
            {
                const float g = (float) k / fade;
                sl[sl.size() - 1 - (size_t) k] *= g;
                sr2[sr2.size() - 1 - (size_t) k] *= g;
            }
            SampleZone z;
            z.root = z.loKey = z.hiKey = kFirstSliceNote + (int) starts.size();
            z.tuneCents = 100.0f * (float) tune;
            z.sampleRate = (float) r->sampleRate;
            bank->addZone (inst, z, sl, sr2);
            starts.push_back (a / r->sampleRate);
        }
    }
    bank->markReady (inst);

    // the sound: one sample layer, the whole sample as it was (no filter, quick release for slices)
    Preset p;
    p.name = state[nameId].toString().toStdString();
    p.params = { { "l1.on", 1 }, { "l1.engine", 1 }, { "l1.e1", 0 }, { "l1.e2", 50 }, { "l1.e3", 0 }, { "l1.e4", 0 }, { "l1.e5", 0 },
                 { "l1.e6", 100 }, { "l1.e7", 0 }, { "l1.e8", 0 }, { "l1.f.cutoff", 20000 }, { "l1.f.env", 0 }, { "l1.f.key", 0 },
                 { "l1.a.att", 0.001f }, { "l1.a.dec", 1 }, { "l1.a.sus", 100 }, { "l1.a.rel", mode == chromatic ? 0.25f : 0.03f },
                 { "l1.velAmp", 40 }, { "l1.send1", 0 }, { "l1.send2", 0 }, { "l1.voices", 32 }, { "l1.volume", 0 },
                 { "l1.drift", 0 }, { "l1.transpose", mode == chromatic ? (float) tune : 0.0f },
                 { "l2.on", 0 }, { "l3.on", 0 }, { "l4.on", 0 } };   // (layers are on unless switched off)
    p.sources[0] = "Sampler";
    swapping = true;
    if (prepared) std::this_thread::sleep_for (std::chrono::milliseconds (25));
    synth.stopAllVoices();
    synth.setSampleBank (bank.get());
    p.apply (synth, bank.get(), nullptr, true);
    ownBank = std::move (bank);   // the old one goes only after the synth has let go of it
    slices = starts;
    appliedSampler = key;
    appliedTune = tune;
    swapping = false;
}

bool BlendaPlugin::loadPresetFile (const std::string& path, juce::UndoManager* um, std::string* error)
{
    if (isSampler())   // back to a normal sound
    {
        state.removeProperty (fileId, um);
        state.removeProperty (modeId, um);
        appliedSampler = {};
        appliedJson = {};
        swapping = true;
        if (prepared) std::this_thread::sleep_for (std::chrono::milliseconds (25));
        synth.setSampleBank (&BlendaLibrary::get().bank);
        swapping = false;
    }
    Preset p;
    if (! p.load (path, error))
        return false;
    // store the full sound in the song; the listener applies it
    state.setProperty (nameId, juce::String (p.name.empty() ? juce::File (path).getFileNameWithoutExtension().toStdString() : p.name), um);
    state.removeProperty (morphXId, um);
    state.removeProperty (morphYId, um);
    state.setProperty (originalId, juce::String (p.toJson()), um);
    state.setProperty (jsonId, juce::String (p.toJson()), um);
    return true;
}

void BlendaPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sr = info.sampleRate;
    maxBlock = juce::jmax (64, info.blockSizeSamples);
    swapping = true;
    synth.prepare (sr, maxBlock);
    events.reserve (512);
    prepared = true;
    swapping = false;
}

void BlendaPlugin::reset()
{
    if (! swapping) synth.stopAllVoices();
}

void BlendaPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;
    auto& buf = *fc.destBuffer;
    buf.clear (fc.bufferStartSample, fc.bufferNumSamples);
    if (swapping.load() || ! prepared.load())
        return;
    if (fc.bufferForMidiMessages != nullptr && fc.bufferForMidiMessages->isAllNotesOff)
        synth.stopAllVoices();

    events.clear();
    if (fc.bufferForMidiMessages != nullptr)
        for (auto& m : *fc.bufferForMidiMessages)
        {
            // as Tracktion's own synth does: the time stamp is from the buffer's start, in seconds
            const int pos = juce::jlimit (fc.bufferStartSample, fc.bufferStartSample + fc.bufferNumSamples - 1,
                                          juce::roundToInt (m.getTimeStamp() * sr)) - fc.bufferStartSample;
            const auto* raw = m.getRawData();
            const int size = m.getRawDataSize();
            if (size < 1 || raw[0] < 0x80 || raw[0] >= 0xf0) continue;
            if (events.size() < events.capacity())
                events.push_back ({ pos, raw[0], size > 1 ? raw[1] : (uint8_t) 0, size > 2 ? raw[2] : (uint8_t) 0 });
        }
    std::stable_sort (events.begin(), events.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });

    float* L = buf.getWritePointer (0, fc.bufferStartSample);
    float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1, fc.bufferStartSample) : nullptr;
    const double bpm = edit.tempoSequence.getTempos()[0]->getBpm();
    const double ppq = edit.tempoSequence.toBeats (fc.editTime.getStart()).inBeats();
    if (R)
        synth.process (L, R, fc.bufferNumSamples, events.data(), (int) events.size(), bpm, ppq, fc.isPlaying);
    else
    {
        std::vector<float> tmp ((size_t) fc.bufferNumSamples);
        synth.process (L, tmp.data(), fc.bufferNumSamples, events.data(), (int) events.size(), bpm, ppq, fc.isPlaying);
        for (int i = 0; i < fc.bufferNumSamples; ++i) L[i] = 0.5f * (L[i] + tmp[(size_t) i]);
    }
}

} // namespace roomtone
