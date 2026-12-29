#include "FxPlugin.h"
#include "HostedPlugin.h"
#include "HostedParams.h"
#include "UserPlugins.h"
#include "ClassicTune.h"
#include "roomtone/fx/Eq6.h"
#include "roomtone/fx/Gate6.h"
#include "roomtone/fx/Limiter6.h"
#include "roomtone/fx/MultiComp.h"
#include "roomtone/fx/Shape6.h"
#include "lyricore/modules/PitchModule.h"
#include "lyricore/modules/IntelligentModules.h"
#include "lyricore/engine/Engine.h"
#include "lyricore/presets/Presets.h"
#include "lyricore/params/ParamDefs.h"
#include <cmath>
#include <map>

namespace roomtone {

namespace te = tracktion;
using namespace fx;

// ============================================================================ the kinds

std::string bandParamId (int band, const std::string& id) { return "b" + std::to_string (band) + "_" + id; }

static FxParam P (std::string id, std::string label, double lo, double hi, double def, std::string unit = "", double mid = 0)
{
    FxParam p; p.id = std::move (id); p.label = std::move (label); p.lo = lo; p.hi = hi; p.def = def; p.unit = std::move (unit); p.mid = mid;
    return p;
}
static FxParam B (FxParam p) { p.perBand = true; return p; }
static FxParam T (std::string id, std::string label, bool def, bool perBand = false)
{
    FxParam p = P (std::move (id), std::move (label), 0, 1, def ? 1 : 0); p.toggle = true; p.perBand = perBand; return p;
}
static FxParam C (std::string id, std::string label, std::vector<std::string> choices, int def, bool perBand = false)
{
    FxParam p = P (std::move (id), std::move (label), 0, (double) choices.size() - 1, def); p.choices = std::move (choices); p.perBand = perBand; return p;
}

static std::vector<FxParam> crossover (int bands, std::vector<double> xo)
{
    std::vector<FxParam> v { P ("bands", "Bands", 1, 6, bands) };
    v.back().mid = 0;
    for (int i = 0; i < 5; ++i)
        v.push_back (P ("xo" + std::to_string (i + 1), "Split " + std::to_string (i + 1), 30, 18000, xo[(size_t) i], " Hz", 1000));
    return v;
}

static std::vector<FxParam> join (std::vector<FxParam> a, const std::vector<FxParam>& b) { a.insert (a.end(), b.begin(), b.end()); return a; }

static std::vector<FxParam> wetFilters (double lowCut, double highCut)
{
    return { P ("lowcut", "Wet low cut", 20, 2000, lowCut, " Hz", 200), P ("highcut", "Wet high cut", 1000, 20000, highCut, " Hz", 6000) };
}

const std::vector<FxKind>& fxKinds()
{
    static const std::vector<FxKind> kinds = [] {
        const std::vector<double> xo3 { 150, 2500, 8000, 12000, 16000 };
        std::vector<FxKind> k;
        k.push_back ({ "comp6", "Multiband compressor", "Dynamics", true, join (crossover (3, xo3), {
            P ("mix", "Mix", 0, 100, 100, " %"), P ("out", "Output", -24, 24, 0, " dB"),
            B (P ("threshold", "Threshold", -60, 0, -18, " dB")), B (P ("ratio", "Ratio", 1, 20, 3, ":1", 4)),
            B (P ("knee", "Knee", 0, 24, 6, " dB")), B (P ("attack", "Attack", 0.1, 200, 10, " ms", 20)),
            B (P ("release", "Release", 5, 2000, 120, " ms", 200)), B (P ("makeup", "Makeup", -12, 24, 0, " dB")),
            T ("solo", "Solo", false, true), T ("bypass", "Bypass", false, true) }) });
        k.push_back ({ "gate6", "Multiband gate", "Dynamics", true, join (crossover (1, xo3), {
            B (P ("threshold", "Threshold", -90, 0, -50, " dB")), B (P ("ratio", "Ratio", 1, 20, 4, ":1", 4)),
            B (P ("range", "Range", 0, 80, 40, " dB")), B (P ("attack", "Attack", 0.1, 50, 1, " ms", 5)),
            B (P ("hold", "Hold", 0, 500, 30, " ms", 60)), B (P ("release", "Release", 5, 2000, 150, " ms", 200)),
            T ("solo", "Solo", false, true), T ("bypass", "Bypass", false, true) }) });
        k.push_back ({ "deess6", "De-esser", "Dynamics", true, join (crossover (3, { 4000, 9000, 12000, 15000, 17000 }), {
            T ("listen", "Listen", false),
            T ("on", "On", false, true), B (P ("threshold", "Threshold (over the mix)", 0, 24, 6, " dB")),
            B (P ("maxReduction", "Max reduction", 0, 24, 8, " dB")), B (P ("attack", "Attack", 0.1, 20, 0.5, " ms", 2)),
            B (P ("release", "Release", 5, 500, 60, " ms", 80)) }) });
        k.push_back ({ "sat6", "Multiband saturation", "Character", true, join (crossover (3, xo3), {
            T ("autoGain", "Auto gain", true),
            B (P ("drive", "Drive", 0, 36, 6, " dB")), C ("type", "Type", { "Tape", "Tube", "Clip", "Fuzz" }, 0, true),
            B (P ("mix", "Mix", 0, 100, 100, " %")), B (P ("out", "Output", -24, 12, 0, " dB")),
            T ("solo", "Solo", false, true), T ("bypass", "Bypass", false, true) }) });
        k.push_back ({ "imager6", "Stereo imager", "Tone", true, join (crossover (3, xo3), {
            B (P ("width", "Width", 0, 200, 100, " %")), B (P ("pan", "Pan", -100, 100, 0, "")),
            T ("solo", "Solo", false, true), T ("bypass", "Bypass", false, true) }) });
        k.push_back ({ "trans6", "Transient shaper", "Dynamics", true, join (crossover (1, xo3), {
            B (P ("attackDb", "Attack", -24, 24, 0, " dB")), B (P ("sustainDb", "Sustain", -24, 24, 0, " dB")),
            B (P ("speed", "Speed", 1, 200, 20, " ms", 20)), T ("solo", "Solo", false, true), T ("bypass", "Bypass", false, true) }) });
        k.push_back ({ "limit6", "Multiband limiter", "Dynamics", true, join (crossover (1, xo3), {
            P ("input", "Input gain", -12, 24, 0, " dB"), P ("ceiling", "Ceiling", -12, 0, -1, " dB"), P ("release", "Release", 5, 1000, 80, " ms", 100),
            B (P ("threshold", "Band threshold", -24, 0, 0, " dB")), T ("solo", "Solo", false, true), T ("bypass", "Bypass", false, true) }) });
        k.push_back ({ "reverb", "Reverb", "Space", false, join ({
            C ("type", "Type", { "Room", "Hall", "Plate", "Spring" }, 1), P ("size", "Size", 0, 100, 60, " %"),
            P ("damping", "Damping", 0, 100, 45, " %"), P ("width", "Width", 0, 100, 100, " %"),
            P ("predelay", "Pre-delay", 0, 200, 20, " ms", 40), P ("mix", "Mix", 0, 100, 25, " %") }, wetFilters (200, 9000)) });
        k.push_back ({ "delay", "Delay", "Space", false, join ({
            T ("sync", "Tempo sync", true), C ("note", "Note", { "1/2", "1/4", "1/4 dotted", "1/4 triplet", "1/8", "1/8 dotted", "1/8 triplet", "1/16" }, 4),
            P ("time", "Time (not synced)", 1, 2000, 350, " ms", 300), P ("feedback", "Feedback", 0, 95, 35, " %"),
            T ("pingpong", "Ping-pong", false), T ("tape", "Tape", false), P ("mix", "Mix", 0, 100, 25, " %") }, wetFilters (150, 8000)) });
        k.push_back ({ "chorus", "Chorus", "Modulation", false, join ({
            P ("rate", "Rate", 0.05, 5, 0.8, " Hz", 1), P ("depth", "Depth", 0, 100, 40, " %"), P ("mix", "Mix", 0, 100, 50, " %") },
            wetFilters (80, 16000)) });
        k.push_back ({ "flanger", "Flanger", "Modulation", false, join ({
            P ("rate", "Rate", 0.05, 5, 0.25, " Hz", 0.8), P ("depth", "Depth", 0, 100, 60, " %"),
            P ("feedback", "Feedback", -95, 95, 40, " %"), P ("mix", "Mix", 0, 100, 50, " %") }, wetFilters (40, 18000)) });
        k.push_back ({ "phaser", "Phaser", "Modulation", false, {
            P ("rate", "Rate", 0.05, 5, 0.4, " Hz", 0.8), P ("depth", "Depth", 0, 100, 70, " %"),
            C ("stages", "Stages", { "4", "8", "12" }, 1), P ("feedback", "Feedback", 0, 90, 30, " %"), P ("mix", "Mix", 0, 100, 50, " %") } });
        k.push_back ({ "tremolo", "Tremolo / auto-pan", "Modulation", false, {
            C ("mode", "Mode", { "Tremolo", "Auto-pan" }, 0), C ("shape", "Shape", { "Smooth", "Square" }, 0),
            P ("rate", "Rate", 0.1, 20, 4, " Hz", 3), P ("depth", "Depth", 0, 100, 60, " %") } });
        k.push_back ({ "autopitch", "AutoPitch", "Vocal", false, {
            C ("sound", "Sound", { "Modern (keeps your tone)", "Natural (classic method, keeps tone)", "Classic (1997 hard-tune sound)" }, 0),
            C ("key", "Key", { "Song key", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0),
            C ("scale", "Scale", { "Song scale", "Chromatic", "Major", "Minor", "Major pentatonic", "Minor pentatonic", "Blues" }, 0),
            C ("style", "Style", { "Natural", "Robotic" }, 0),
            P ("speed", "Retune speed", 0, 400, 40, " ms", 50), P ("humanize", "Humanize", 0, 100, 30, " %"),
            P ("strength", "Strength", 0, 100, 100, " %"), P ("transpose", "Transpose", -12, 12, 0, " st"),
            P ("formant", "Formant", -12, 12, 0, " st"),
            C ("voice", "Voice range", { "Low (50-500 Hz)", "Mid (70-1000 Hz)", "High (150-1600 Hz)" }, 1) },
            {   // presets: the settings they set (the rest stay as they are)
                { "Subtle (fix the odd note)", { { "sound", 1 }, { "speed", 80 }, { "humanize", 40 }, { "strength", 70 }, { "style", 0 } } },
                { "Natural pop", { { "sound", 1 }, { "speed", 30 }, { "humanize", 25 }, { "strength", 100 }, { "style", 0 } } },
                { "Modern smooth", { { "sound", 0 }, { "speed", 40 }, { "humanize", 30 }, { "strength", 100 }, { "style", 0 } } },
                { "Hard snap (T-Pain)", { { "sound", 2 }, { "speed", 0 }, { "humanize", 0 }, { "strength", 100 } } },
                { "Classic 1998 (Cher)", { { "sound", 2 }, { "speed", 0 }, { "humanize", 0 }, { "strength", 100 }, { "scale", 1 } } },
                { "Robot", { { "sound", 0 }, { "style", 1 }, { "speed", 0 }, { "humanize", 0 }, { "strength", 100 } } },
                { "Melodic rap", { { "sound", 2 }, { "speed", 10 }, { "humanize", 10 }, { "strength", 100 } } },
            } });
        {   // Lyricore's whole vocal chain, with its factory presets
            std::vector<std::string> names;
            for (int i = 0; i < lyricore::presets::count(); ++i)
                names.push_back (std::string (lyricore::presets::get (i).category) + " - " + lyricore::presets::get (i).name);
            int clean = lyricore::presets::find ("Clean Start");
            k.push_back ({ "lyricore", "Lyricore vocal chain", "Vocal", false, {
                C ("preset", "Vocal preset", names, clean < 0 ? 0 : clean),
                P ("amount", "Amount", 0, 100, 100, " %"), P ("mix", "Dry / wet", 0, 100, 100, " %"),
                P ("input", "Input", -24, 24, 0, " dB"), P ("output", "Output", -24, 24, 0, " dB"),
                P ("morphAngle", "Morph angle", 0, 360, 0, " deg"), P ("morphDepth", "Morph depth", 0, 100, 0, " %"),
                T ("songKey", "Tune to the song's key", 1), T ("autoInput", "Auto input level", 0) } });
        }
        k.push_back ({ "lyricoreFull", "Lyricore (full suite)", "Vocal", false, {} });
        k.push_back ({ "masterSession", "Master Session (mastering suite)", "Mastering", false, {} });
        k.push_back ({ "plugin", "Your plug-in (VST3 / AUv3)", "Plugin", false, {} });   // offered by name, from the scan
        k.push_back ({ "voiceclean", "Voice cleaner", "Vocal", false, {
            P ("noise", "Noise reduction", 0, 100, 40, " %"), P ("sense", "Noise sensitivity", 0, 100, 50, " %"),
            P ("smooth", "Smoothness", 0, 100, 50, " %"),
            C ("hum", "Hum removal", { "Off", "50 Hz (Europe...)", "60 Hz (Americas...)" }, 0),
            P ("room", "Room noise", 0, 100, 0, " %"), P ("dereverb", "De-reverb", 0, 100, 0, " %"),
            P ("gateThresh", "Gate threshold", -80, -20, -60, " dB"), P ("gateRange", "Gate depth", 0, 40, 12, " dB") } });
        k.push_back ({ "rider", "Vocal rider", "Vocal", false, {
            P ("target", "Target level", -30, -6, -18, " dB"), P ("range", "Range", 0, 12, 6, " dB"),
            P ("speed", "Speed", 0, 100, 50, " %"), P ("sense", "Ignore below", 0, 100, 50, " %") } });
        k.push_back ({ "master", "Mastering", "Mastering", false, {
            C ("style", "Style", { "Balanced", "Warm", "Bright", "Punchy", "Open" }, 0),
            P ("intensity", "Intensity", 0, 100, 50, " %"), P ("loudness", "Loudness", 0, 12, 4, " dB"),
            P ("ceiling", "Ceiling", -3, 0, -1, " dB"), P ("width", "Width", 50, 150, 100, " %") } });
        k.push_back ({ "micmod", "Mic Mod (mic modelling)", "Vocal", false, {
            C ("source", "Your mic", { "Flat / unknown", "SM7B-type dynamic (flat)", "SM7B-type dynamic (presence on)", "SM58-type stage dynamic",
                                       "Budget condenser / USB mic", "Headset or laptop mic" }, 1),
            C ("target", "Sound like", { "Large condenser - bright studio", "Large condenser - warm tube", "Vintage condenser - airy",
                                         "Ribbon - smooth and dark", "Broadcast dynamic - radio voice", "Stage dynamic - tight",
                                         "Small condenser - detailed", "Telephone / lo-fi" }, 0),
            P ("amount", "Amount", 0, 100, 100, " %"), P ("proximity", "Proximity", -6, 6, 0, " dB"),
            P ("tube", "Tube warmth", 0, 100, 0, " %"),
            C ("lowcut", "Low cut", { "Off", "60 Hz", "80 Hz", "120 Hz" }, 1),
            P ("out", "Output", -12, 12, 0, " dB") } });
        k.push_back ({ "space", "Space maker (sidechain)", "Mix", false, {
            C ("source", "Make room for", { "(choose a track)" }, 0),   // the sidechain source: set from the effect's track list
            P ("amount", "Depth", 0, 18, 6, " dB"), P ("sense", "Sensitivity", 0, 100, 60, " %"),
            P ("attack", "Attack", 1, 100, 5, " ms", 10), P ("release", "Release", 20, 600, 150, " ms", 120),
            P ("low", "Lowest", 20, 1000, 80, " Hz", 200), P ("high", "Highest", 1000, 20000, 12000, " Hz", 5000),
            C ("mode", "Mode", { "Only where they clash", "Whole band (ducking)" }, 0) } });
        k.push_back ({ "lofi", "Lo-fi", "Character", false, {
            P ("bits", "Bits", 2, 16, 8, ""), P ("rate", "Sample rate", 1000, 48000, 11025, " Hz", 8000),
            P ("drive", "Drive", 0, 24, 0, " dB"), P ("mix", "Mix", 0, 100, 100, " %") } });
        return k;
    }();
    return kinds;
}

const FxKind* fxKind (const std::string& id)
{
    for (auto& k : fxKinds())
        if (k.id == id) return &k;
    return nullptr;
}

// flattened value layout: each param once, per-band ones six times
static std::atomic<int> gVersion { 0 };   // any change: the audio thread re-reads (cheap; changes are rare)
static std::atomic<int> gSongKey { 0 };
static std::atomic<bool> gSongMinor { false };
void setFxSongKey (int root, bool minor)
{
    if (gSongKey.exchange (((root % 12) + 12) % 12) != ((root % 12) + 12) % 12 || gSongMinor.exchange (minor) != minor) ++gVersion;
}

namespace {
    struct Layout
    {
        std::vector<std::string> ids;
        std::vector<double> defaults;
        std::map<std::string, int> index;
        explicit Layout (const FxKind& k)
        {
            for (auto& p : k.params)
            {
                if (p.perBand)
                    for (int b = 0; b < 6; ++b) add (bandParamId (b, p.id), p.def);
                else
                    add (p.id, p.def);
            }
        }
        void add (const std::string& id, double def) { index[id] = (int) ids.size(); ids.push_back (id); defaults.push_back (def); }
    };

    const Layout& layoutOf (const FxKind& k)
    {
        static std::map<std::string, std::unique_ptr<Layout>> cache;
        auto& l = cache[k.id];
        if (! l) l = std::make_unique<Layout> (k);
        return *l;
    }
}

// ============================================================================ the DSP

struct FxPlugin::Processor
{
    virtual ~Processor() = default;
    virtual void prepare (double sr) = 0;
    virtual void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>& bv, double bpm) = 0;
    virtual void process (float* L, float* R, int n) = 0;
    // effects that listen to another track (sidechain) get its audio too; the others just process
    virtual void processWithSidechain (float* L, float* R, const float*, const float*, int n) { process (L, R, n); }
    virtual double meter (int) const { return 0; }
    virtual int latency() const { return 0; }
    virtual double tail() const { return 0; }
    virtual juce::AudioProcessor* hosted() { return nullptr; }   // a whole hosted edition (its own screen)
};

namespace {

void crossoverFreqs (const std::function<double (const char*)>& v, int& bands, double* f)
{
    bands = juce::jlimit (1, 6, (int) std::round (v ("bands")));
    const char* ids[] = { "xo1", "xo2", "xo3", "xo4", "xo5" };
    for (int i = 0; i < 5; ++i) f[i] = v (ids[i]);
    std::sort (f, f + juce::jmax (0, bands - 1));
}

struct CompP : FxPlugin::Processor
{
    MultiComp c;
    void prepare (double sr) override { c.prepare (sr); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>& bv, double) override
    {
        int n; double f[5]; crossoverFreqs (v, n, f);
        c.setBands (n, f);
        for (int b = 0; b < 6; ++b)
            c.setBand (b, { bv (b, "threshold"), bv (b, "ratio"), bv (b, "knee"), bv (b, "attack"), bv (b, "release"), bv (b, "makeup"),
                            bv (b, "solo") > 0.5, bv (b, "bypass") > 0.5 });
        c.setMix (v ("mix") / 100);
        c.setOutputDb (v ("out"));
    }
    void process (float* L, float* R, int n) override { c.process (L, R, n); }
    double meter (int b) const override { return c.gainReductionDb (b); }
};

struct GateP : FxPlugin::Processor
{
    Gate6 g;
    void prepare (double sr) override { g.prepare (sr); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>& bv, double) override
    {
        int n; double f[5]; crossoverFreqs (v, n, f);
        g.setBands (n, f);
        for (int b = 0; b < 6; ++b)
            g.setBand (b, { bv (b, "threshold"), bv (b, "ratio"), bv (b, "range"), bv (b, "attack"), bv (b, "hold"), bv (b, "release"), 4,
                            bv (b, "solo") > 0.5, bv (b, "bypass") > 0.5 });
    }
    void process (float* L, float* R, int n) override { g.process (L, R, n); }
    double meter (int b) const override { return g.attenuationDb (b); }
};

struct DeEssP : FxPlugin::Processor
{
    DeEsser6 d;
    void prepare (double sr) override { d.prepare (sr); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>& bv, double) override
    {
        int n; double f[5]; crossoverFreqs (v, n, f);
        d.setBands (n, f);
        for (int b = 0; b < 6; ++b)
            d.setBand (b, { bv (b, "on") > 0.5, bv (b, "threshold"), bv (b, "maxReduction"), bv (b, "attack"), bv (b, "release") });
        d.setListen (v ("listen") > 0.5);
    }
    void process (float* L, float* R, int n) override { d.process (L, R, n); }
    double meter (int b) const override { return d.reductionDb (b); }
};

struct SatP : FxPlugin::Processor
{
    Saturate6 s;
    void prepare (double sr) override { s.prepare (sr); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>& bv, double) override
    {
        int n; double f[5]; crossoverFreqs (v, n, f);
        s.setBands (n, f);
        for (int b = 0; b < 6; ++b)
        {
            SatBand sb;
            sb.driveDb = bv (b, "drive"); sb.mix = bv (b, "mix") / 100; sb.outDb = bv (b, "out");
            sb.type = (SatType) juce::jlimit (0, 3, (int) std::round (bv (b, "type")));
            sb.solo = bv (b, "solo") > 0.5; sb.bypass = bv (b, "bypass") > 0.5;
            s.setBand (b, sb);
        }
        s.setAutoGain (v ("autoGain") > 0.5);
    }
    void process (float* L, float* R, int n) override { s.process (L, R, n); }
};

struct ImagerP : FxPlugin::Processor
{
    Imager6 im;
    void prepare (double sr) override { im.prepare (sr); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>& bv, double) override
    {
        int n; double f[5]; crossoverFreqs (v, n, f);
        im.setBands (n, f);
        for (int b = 0; b < 6; ++b)
            im.setBand (b, { bv (b, "width") / 100, bv (b, "pan") / 100, bv (b, "solo") > 0.5, bv (b, "bypass") > 0.5 });
    }
    void process (float* L, float* R, int n) override { if (L != R) im.process (L, R, n); }
};

struct TransP : FxPlugin::Processor
{
    Transient6 t;
    void prepare (double sr) override { t.prepare (sr); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>& bv, double) override
    {
        int n; double f[5]; crossoverFreqs (v, n, f);
        t.setBands (n, f);
        for (int b = 0; b < 6; ++b)
            t.setBand (b, { bv (b, "attackDb"), bv (b, "sustainDb"), bv (b, "speed"), bv (b, "solo") > 0.5, bv (b, "bypass") > 0.5 });
    }
    void process (float* L, float* R, int n) override { t.process (L, R, n); }
    double meter (int b) const override { return t.gainDb (b); }
};

struct LimitP : FxPlugin::Processor
{
    Limiter6 l;
    double sr = 48000;
    void prepare (double s) override { sr = s; l.prepare (s); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>& bv, double) override
    {
        int n; double f[5]; crossoverFreqs (v, n, f);
        l.setBands (n, f);
        for (int b = 0; b < 6; ++b)
            l.setBand (b, { bv (b, "threshold"), v ("release"), bv (b, "solo") > 0.5, bv (b, "bypass") > 0.5 });
        l.setInputGain (v ("input"));
        l.setCeiling (v ("ceiling"));
        l.setRelease (v ("release"));
    }
    void process (float* L, float* R, int n) override { l.process (L, R, n); }
    double meter (int b) const override { return l.bandReductionDb (b); }
    int latency() const override { return l.latency(); }
};

// the wet signal's low and high cut (time effects)
struct WetFilters
{
    Eq6 eq;
    void prepare (double sr) { eq.prepare (sr); }
    void set (double low, double high)
    {
        EqBand a; a.on = true; a.shape = Shape::LowCut; a.freq = low; a.slope = 12;
        EqBand b; b.on = true; b.shape = Shape::HighCut; b.freq = high; b.slope = 12;
        eq.setBand (0, a);
        eq.setBand (5, b);
    }
    void process (float* L, float* R, int n) { eq.process (L, R, n); }
};

// a stereo delay line with fractional reads
struct Line
{
    std::vector<float> b[2];
    int w = 0, size = 1;
    void prepare (int n) { size = n; for (auto& c : b) c.assign ((size_t) n, 0.0f); w = 0; }
    void push (float l, float r) { b[0][(size_t) w] = l; b[1][(size_t) w] = r; w = (w + 1) % size; }
    float read (int ch, double delaySamples) const
    {
        double p = w - 1 - delaySamples;
        while (p < 0) p += size;
        const int i0 = (int) p % size, i1 = (i0 + 1) % size;
        const float fr = (float) (p - std::floor (p));
        return b[ch][(size_t) i0] + fr * (b[ch][(size_t) i1] - b[ch][(size_t) i0]);
    }
};

struct ReverbP : FxPlugin::Processor
{
    juce::Reverb rv;
    Line pre;
    WetFilters wet;
    double sr = 48000, preMs = 20, mix = 0.25;
    std::vector<float> wl, wr;
    void prepare (double s) override { sr = s; rv.setSampleRate (s); rv.reset(); pre.prepare ((int) (0.25 * s) + 4); wet.prepare (s); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        juce::Reverb::Parameters p;
        const int type = (int) std::round (v ("type"));
        const double typeSize[] = { 0.45, 0.85, 0.7, 0.55 }, typeDamp[] = { 0.55, 0.35, 0.15, 0.25 };
        p.roomSize = (float) juce::jlimit (0.0, 1.0, typeSize[juce::jlimit (0, 3, type)] * (0.4 + 0.6 * v ("size") / 100) + 0.1);
        p.damping = (float) juce::jlimit (0.0, 1.0, 0.5 * typeDamp[juce::jlimit (0, 3, type)] + 0.5 * v ("damping") / 100);
        p.width = (float) (v ("width") / 100);
        p.wetLevel = 1; p.dryLevel = 0;
        rv.setParameters (p);
        preMs = v ("predelay");
        mix = v ("mix") / 100;
        wet.set (v ("lowcut"), v ("highcut"));
    }
    void process (float* L, float* R, int n) override
    {
        wl.resize ((size_t) n); wr.resize ((size_t) n);
        const double d = preMs * 0.001 * sr;
        for (int i = 0; i < n; ++i)
        {
            pre.push (L[i], R[i]);
            wl[(size_t) i] = pre.read (0, d);
            wr[(size_t) i] = pre.read (1, d);
        }
        rv.processStereo (wl.data(), wr.data(), n);
        wet.process (wl.data(), wr.data(), n);
        const float m = (float) mix;
        for (int i = 0; i < n; ++i)
        {
            L[i] = L[i] * (1 - m) + wl[(size_t) i] * m;
            if (R != L) R[i] = R[i] * (1 - m) + wr[(size_t) i] * m;
        }
    }
    double tail() const override { return 6; }
};

struct DelayP : FxPlugin::Processor
{
    Line line;
    WetFilters wet;
    double sr = 48000, delay = 0.35, fb = 0.35, mix = 0.25, phase = 0;
    bool ping = false, tape = false;
    float lpL = 0, lpR = 0;
    std::vector<float> wl, wr;
    void prepare (double s) override { sr = s; line.prepare ((int) (4.2 * s)); wet.prepare (s); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double bpm) override
    {
        const double beats[] = { 2, 1, 1.5, 2.0 / 3, 0.5, 0.75, 1.0 / 3, 0.25 };
        delay = v ("sync") > 0.5 ? 60.0 / juce::jmax (20.0, bpm) * beats[juce::jlimit (0, 7, (int) std::round (v ("note")))]
                                 : v ("time") * 0.001;
        delay = juce::jlimit (0.001, 4.0, delay);
        fb = v ("feedback") / 100; mix = v ("mix") / 100;
        ping = v ("pingpong") > 0.5; tape = v ("tape") > 0.5;
        wet.set (v ("lowcut"), v ("highcut"));
    }
    void process (float* L, float* R, int n) override
    {
        wl.resize ((size_t) n); wr.resize ((size_t) n);
        const float k = (float) std::exp (-2 * juce::MathConstants<double>::pi * 3500 / sr);   // tape: darker repeats
        for (int i = 0; i < n; ++i)
        {
            double d = delay * sr;
            if (tape) { phase += 0.35 / sr; d += std::sin (2 * juce::MathConstants<double>::pi * phase) * 0.0006 * sr; }
            float yl = line.read (0, d), yr = line.read (1, d);
            if (tape) { lpL = yl + k * (lpL - yl); lpR = yr + k * (lpR - yr); yl = std::tanh (lpL); yr = std::tanh (lpR); }
            wl[(size_t) i] = yl; wr[(size_t) i] = yr;
            const float inL = L[i], inR = R[i];
            if (ping) line.push (0.5f * (inL + inR) + (float) fb * yr, (float) fb * yl);   // repeats bounce left-right
            else line.push (inL + (float) fb * yl, inR + (float) fb * yr);
        }
        wet.process (wl.data(), wr.data(), n);
        const float m = (float) mix;
        for (int i = 0; i < n; ++i)
        {
            L[i] = L[i] * (1 - m) + wl[(size_t) i] * m;
            if (R != L) R[i] = R[i] * (1 - m) + wr[(size_t) i] * m;
        }
    }
    double tail() const override { return juce::jmin (12.0, delay * (fb > 0.01 ? std::log (0.001) / std::log (fb) : 1)); }
};

// chorus and flanger: modulated short delays
struct ModDelayP : FxPlugin::Processor
{
    explicit ModDelayP (bool f) : flanger (f) {}
    bool flanger;
    Line line;
    WetFilters wet;
    double sr = 48000, rate = 1, depth = 0.4, fb = 0, mix = 0.5, phase = 0;
    float lastL = 0, lastR = 0;
    std::vector<float> wl, wr;
    void prepare (double s) override { sr = s; line.prepare ((int) (0.05 * s)); wet.prepare (s); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        rate = v ("rate"); depth = v ("depth") / 100; mix = v ("mix") / 100;
        fb = flanger ? v ("feedback") / 100 : 0;
        wet.set (v ("lowcut"), v ("highcut"));
    }
    void process (float* L, float* R, int n) override
    {
        wl.resize ((size_t) n); wr.resize ((size_t) n);
        const double base = flanger ? 0.0025 : 0.012, swing = flanger ? 0.002 : 0.007;
        for (int i = 0; i < n; ++i)
        {
            phase += rate / sr;
            if (phase > 1) phase -= 1;
            const double a = std::sin (2 * juce::MathConstants<double>::pi * phase);
            const double b = std::sin (2 * juce::MathConstants<double>::pi * (phase + 0.25));   // right voice a quarter turn later
            const float yl = line.read (0, (base + swing * depth * a) * sr);
            const float yr = line.read (1, (base + swing * depth * b) * sr);
            line.push (L[i] + (float) fb * yl, R[i] + (float) fb * yr);
            wl[(size_t) i] = yl; wr[(size_t) i] = yr;
        }
        wet.process (wl.data(), wr.data(), n);
        const float m = (float) mix;
        for (int i = 0; i < n; ++i)
        {
            L[i] = L[i] * (1 - m * 0.5f) + wl[(size_t) i] * m;
            if (R != L) R[i] = R[i] * (1 - m * 0.5f) + wr[(size_t) i] * m;
        }
    }
};

struct PhaserP : FxPlugin::Processor
{
    double sr = 48000, rate = 0.4, depth = 0.7, fb = 0.3, mix = 0.5, phase = 0;
    int stages = 8;
    std::array<std::array<float, 12>, 2> z {};
    float last[2] {};
    void prepare (double s) override { sr = s; for (auto& c : z) c.fill (0); last[0] = last[1] = 0; }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        rate = v ("rate"); depth = v ("depth") / 100; fb = v ("feedback") / 100; mix = v ("mix") / 100;
        const int s[] = { 4, 8, 12 };
        stages = s[juce::jlimit (0, 2, (int) std::round (v ("stages")))];
    }
    void process (float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            phase += rate / sr;
            if (phase > 1) phase -= 1;
            for (int ch = 0; ch < (R != L ? 2 : 1); ++ch)
            {
                const double lfo = 0.5 + 0.5 * std::sin (2 * juce::MathConstants<double>::pi * (phase + ch * 0.25));
                const double f = 200 * std::pow (20.0, lfo * depth);   // 200 Hz .. 4 kHz sweep
                const double t = std::tan (juce::MathConstants<double>::pi * juce::jmin (f, sr * 0.45) / sr);
                const float a = (float) ((t - 1) / (t + 1));
                float* x = ch ? R : L;
                float y = x[i] + (float) fb * last[ch];
                for (int k = 0; k < stages; ++k)   // first-order all-passes
                {
                    const float o = a * y + z[(size_t) ch][(size_t) k];
                    z[(size_t) ch][(size_t) k] = y - a * o;
                    y = o;
                }
                last[ch] = y;
                x[i] = x[i] * (1 - (float) mix * 0.5f) + y * (float) mix * 0.5f;
            }
        }
    }
};

struct TremoloP : FxPlugin::Processor
{
    double sr = 48000, rate = 4, depth = 0.6, phase = 0;
    bool pan = false, square = false;
    void prepare (double s) override { sr = s; }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        pan = v ("mode") > 0.5; square = v ("shape") > 0.5; rate = v ("rate"); depth = v ("depth") / 100;
    }
    void process (float* L, float* R, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            phase += rate / sr;
            if (phase > 1) phase -= 1;
            double s = std::sin (2 * juce::MathConstants<double>::pi * phase);
            if (square) s = std::tanh (s * 6);   // softened square: no clicks
            if (pan && R != L)
            {
                const double p = 0.5 + 0.5 * s * depth;   // constant-power auto-pan
                const float gl = (float) std::cos (p * juce::MathConstants<double>::halfPi) * 1.4142f;
                const float gr = (float) std::sin (p * juce::MathConstants<double>::halfPi) * 1.4142f;
                L[i] *= gl; R[i] *= gr;
            }
            else
            {
                const float g = (float) (1 - depth * (0.5 + 0.5 * s));
                L[i] *= g;
                if (R != L) R[i] *= g;
            }
        }
    }
};

struct LofiP : FxPlugin::Processor
{
    double sr = 48000, bits = 8, rate = 11025, drive = 1, mix = 1, acc = 0;
    float held[2] {};
    void prepare (double s) override { sr = s; acc = 0; held[0] = held[1] = 0; }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        bits = v ("bits"); rate = v ("rate"); drive = juce::Decibels::decibelsToGain (v ("drive")); mix = v ("mix") / 100;
    }
    void process (float* L, float* R, int n) override
    {
        const double step = std::pow (2.0, bits - 1);
        for (int i = 0; i < n; ++i)
        {
            acc += rate / sr;
            if (acc >= 1)   // take a new sample at the reduced rate
            {
                acc -= std::floor (acc);
                held[0] = (float) (std::round (std::tanh (L[i] * drive) * step) / step);
                held[1] = (float) (std::round (std::tanh ((R != L ? R[i] : L[i]) * drive) * step) / step);
            }
            L[i] = L[i] * (1 - (float) mix) + held[0] * (float) mix;
            if (R != L) R[i] = R[i] * (1 - (float) mix) + held[1] * (float) mix;
        }
    }
};

// Mastering: a style's tone curve (shelves and a bell), gentle 3-band glue compression, width, then the limiter
// pushed by Loudness up to the ceiling. Intensity scales the tone curve and the compression together.
struct MasterP : FxPlugin::Processor
{
    Eq6 eq;
    MultiComp comp;
    Imager6 width;
    Limiter6 lim;
    void prepare (double sr) override { eq.prepare (sr); comp.prepare (sr); width.prepare (sr); lim.prepare (sr); }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        struct Style { double lowF, lowDb, midF, midDb, midQ, highF, highDb, ratio, attack; };
        static const Style styles[] = {
            { 100, 1.0, 1000, 0.0, 0.7, 9000, 1.5, 2.0, 30 },   // Balanced
            { 120, 2.5, 300, 1.0, 0.8, 8000, -1.0, 2.0, 40 },   // Warm
            { 90, 0.0, 3000, 1.0, 0.9, 7000, 3.0, 2.0, 25 },    // Bright
            { 70, 2.0, 2000, 1.5, 1.0, 10000, 1.0, 3.0, 45 },   // Punchy
            { 60, 0.5, 5000, 0.5, 0.7, 12000, 2.5, 1.6, 30 } }; // Open
        const auto& st = styles[juce::jlimit (0, 4, (int) v ("style"))];
        const double k = v ("intensity") / 100.0;
        EqBand lo; lo.on = true; lo.shape = Shape::LowShelf; lo.freq = st.lowF; lo.gainDb = st.lowDb * 2 * k;
        EqBand mid; mid.on = st.midDb != 0; mid.shape = Shape::Bell; mid.freq = st.midF; mid.gainDb = st.midDb * 2 * k; mid.q = st.midQ;
        EqBand hi; hi.on = true; hi.shape = Shape::HighShelf; hi.freq = st.highF; hi.gainDb = st.highDb * 2 * k;
        EqBand sub; sub.on = true; sub.shape = Shape::LowCut; sub.freq = 25; sub.slope = 24;   // nothing below hearing
        eq.setBand (0, sub); eq.setBand (1, lo); eq.setBand (2, mid); eq.setBand (3, hi);
        const double xo[2] = { 150, 3000 };
        comp.setBands (3, xo);
        for (int b = 0; b < 3; ++b)
            comp.setBand (b, { -14.0 - 10 * k, 1 + (st.ratio - 1) * (0.4 + 1.2 * k), 8, st.attack, 180, 2 * k, false, false });
        comp.setMix (1);
        comp.setOutputDb (0);
        const double one = 0;
        width.setBands (1, &one);
        width.setBand (0, { v ("width") / 100, 0, false, false });
        lim.setBands (1, &one);
        lim.setBand (0, { 0, 80, false, false });
        lim.setInputGain (v ("loudness"));
        lim.setCeiling (v ("ceiling"));
        lim.setRelease (80);
    }
    void process (float* L, float* R, int n) override
    {
        eq.process (L, R, n);
        comp.process (L, R, n);
        if (L != R) width.process (L, R, n);
        lim.process (L, R, n);
    }
    double meter (int) const override { return lim.bandReductionDb (0); }
    int latency() const override { return lim.latency(); }
};

// Mic Mod: the tone of one kind of microphone made into another. The curves are Roomtone's own approximations of
// how each kind of mic usually sounds (broad shelves and bells), not measurements of any particular model.
struct MicModP : FxPlugin::Processor
{
    Eq6 undo, to, extra;
    double drive = 0, outGain = 1;
    void prepare (double sr) override { undo.prepare (sr); to.prepare (sr); extra.prepare (sr); }
    struct B { Shape shape; double f, g, q; int slope; };
    static const std::vector<B>& sourceCurve (int i)
    {
        static const std::vector<B> c[] = {
            {},
            { { Shape::Bell, 6000, 2, 0.8, 12 }, { Shape::HighShelf, 12000, -3, 0.7, 12 }, { Shape::LowShelf, 80, -1.5, 0.7, 12 } },
            { { Shape::Bell, 5000, 5, 0.7, 12 }, { Shape::HighShelf, 12000, -3, 0.7, 12 }, { Shape::LowShelf, 80, -1.5, 0.7, 12 } },
            { { Shape::LowShelf, 120, -4, 0.7, 12 }, { Shape::Bell, 5000, 5, 0.9, 12 }, { Shape::HighShelf, 11000, -6, 0.7, 12 } },
            { { Shape::Bell, 8000, 3, 1.0, 12 }, { Shape::LowShelf, 100, -2, 0.7, 12 } },
            { { Shape::LowShelf, 200, -8, 0.7, 12 }, { Shape::Bell, 3000, 4, 1.0, 12 }, { Shape::HighShelf, 8000, -6, 0.7, 12 } } };
        return c[juce::jlimit (0, 5, i)];
    }
    static const std::vector<B>& targetCurve (int i)
    {
        static const std::vector<B> c[] = {
            { { Shape::LowShelf, 100, -1, 0.7, 12 }, { Shape::Bell, 3000, 1.5, 0.7, 12 }, { Shape::HighShelf, 10000, 4, 0.7, 12 } },
            { { Shape::LowShelf, 150, 2, 0.7, 12 }, { Shape::Bell, 400, 1, 0.7, 12 }, { Shape::Bell, 7000, 2.5, 0.6, 12 }, { Shape::HighShelf, 15000, 1, 0.7, 12 } },
            { { Shape::Bell, 5000, 2, 0.8, 12 }, { Shape::HighShelf, 12000, 5, 0.7, 12 }, { Shape::LowShelf, 120, 0.5, 0.7, 12 } },
            { { Shape::LowShelf, 150, 2.5, 0.7, 12 }, { Shape::HighShelf, 6000, -6, 0.6, 12 }, { Shape::Bell, 1000, 0.5, 0.7, 12 } },
            { { Shape::LowShelf, 100, 2, 0.7, 12 }, { Shape::Bell, 2500, 1.5, 0.8, 12 }, { Shape::HighShelf, 12000, -2, 0.7, 12 } },
            { { Shape::LowShelf, 120, -4, 0.7, 12 }, { Shape::Bell, 5000, 5, 0.9, 12 }, { Shape::HighShelf, 11000, -6, 0.7, 12 } },
            { { Shape::LowShelf, 150, -2, 0.7, 12 }, { Shape::HighShelf, 9000, 3, 0.7, 12 }, { Shape::Bell, 12000, 2, 0.9, 12 } },
            { { Shape::LowCut, 400, 0, 0.7, 24 }, { Shape::HighCut, 3400, 0, 0.7, 24 }, { Shape::Bell, 1500, 4, 1.0, 12 } } };
        return c[juce::jlimit (0, 7, i)];
    }
    static void load (Eq6& eq, const std::vector<B>& curve, double scale)
    {
        for (int i = 0; i < 6; ++i)
        {
            EqBand b;
            if (i < (int) curve.size())
            {
                const auto& c = curve[(size_t) i];
                const bool cut = c.shape == Shape::LowCut || c.shape == Shape::HighCut;
                b.on = cut ? scale > 0.5 : std::abs (c.g * scale) > 0.01;
                b.shape = c.shape; b.freq = c.f; b.gainDb = c.g * scale; b.q = c.q; b.slope = c.slope;
            }
            eq.setBand (i, b);
        }
    }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        const double k = v ("amount") / 100;
        load (undo, sourceCurve ((int) v ("source")), -k);   // take the mic's own colour out
        load (to, targetCurve ((int) v ("target")), k);       // and put the other mic's in
        EqBand prox; prox.on = std::abs (v ("proximity")) > 0.01; prox.shape = Shape::LowShelf; prox.freq = 180; prox.gainDb = v ("proximity");
        static const double cuts[] = { 0, 60, 80, 120 };
        const int lc = juce::jlimit (0, 3, (int) v ("lowcut"));
        EqBand low; low.on = lc > 0; low.shape = Shape::LowCut; low.freq = cuts[lc]; low.slope = 18;
        extra.setBand (0, prox);
        extra.setBand (1, low);
        drive = v ("tube") / 100;
        outGain = juce::Decibels::decibelsToGain (v ("out"));
    }
    void process (float* L, float* R, int n) override
    {
        undo.process (L, R, n);
        to.process (L, R, n);
        extra.process (L, R, n);
        if (drive > 0.001)
        {   // a tube stage: soft, asymmetric (even harmonics), level kept about the same
            const float d = (float) (1 + 6 * drive), comp = 1.0f / std::tanh (d * 0.5f) * 0.5f;
            for (float* ch : { L, R })
            {
                if (ch == R && R == L) break;
                for (int i = 0; i < n; ++i)
                {
                    const float x = ch[i];
                    const float y = std::tanh (d * (x + 0.15f * x * x)) * comp;
                    ch[i] = (float) (x + drive * (y - x));
                }
            }
        }
        if (std::abs (outGain - 1) > 1e-6)
            for (int i = 0; i < n; ++i) { L[i] *= (float) outGain; if (R != L) R[i] *= (float) outGain; }
    }
};

// Space maker: makes room in this track for another (the sidechain source), only in the frequencies where the other
// track is playing right now - a vocal cuts a hole in the guitars around its own notes, a kick in the bass's lows.
struct SpaceP : FxPlugin::Processor
{
    static constexpr int kBands = 16;
    struct Bq
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {};
        void peaking (double sr, double f, double q, double db)
        {
            const double A = std::pow (10.0, db / 40), w = 2 * juce::MathConstants<double>::pi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
            const double a0 = 1 + al / A;
            b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = -2 * c / a0; a2 = (1 - al / A) / a0;
        }
        void bandpass (double sr, double f, double q)
        {
            const double w = 2 * juce::MathConstants<double>::pi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
            b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
        }
        inline float run (int ch, float x)
        {
            const double y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return (float) y;
        }
    };
    double sr = 48000, depth = 6, thr = -36, att = 0.005, rel = 0.15, lo = 80, hi = 12000;
    bool whole = false;
    Bq det[kBands], cut[kBands];
    double env[kBands] {}, gain[kBands] {}, freq[kBands] {};
    double deepest = 0;
    int counter = 0;
    void prepare (double s) override { sr = s; for (auto& e : env) e = 0; for (auto& g : gain) g = 0; layout(); }
    void layout()
    {
        for (int b = 0; b < kBands; ++b)
        {
            freq[b] = lo * std::pow (hi / lo, (b + 0.5) / kBands);
            det[b].bandpass (sr, freq[b], 2.5);
            cut[b].peaking (sr, freq[b], 2.0, gain[b]);
        }
    }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        depth = v ("amount");
        thr = -60 + 50 * (1 - v ("sense") / 100);   // more sensitive = reacts to quieter sounds
        att = v ("attack") / 1000; rel = v ("release") / 1000;
        const double nlo = v ("low"), nhi = juce::jmax (nlo * 2, v ("high"));
        whole = v ("mode") > 0.5;
        if (nlo != lo || nhi != hi) { lo = nlo; hi = juce::jmin (nhi, sr * 0.45); layout(); }
    }
    void process (float*, float*, int) override {}   // without a source there is nothing to make room for
    void processWithSidechain (float* L, float* R, const float* sL, const float* sR, int n) override
    {
        const double ka = std::exp (-1.0 / (att * sr)), kr = std::exp (-1.0 / (rel * sr));
        for (int i = 0; i < n; ++i)
        {
            const float s = 0.5f * (sL[i] + (sR ? sR[i] : sL[i]));
            double total = 0;
            for (int b = 0; b < kBands; ++b)
            {
                const double x = std::abs (det[b].run (0, s));
                env[b] = x > env[b] ? ka * env[b] + (1 - ka) * x : kr * env[b] + (1 - kr) * x;
                total = juce::jmax (total, env[b]);
            }
            if (++counter >= 32)
            {   // per band: how far the source is above the threshold sets the cut there (up to Depth)
                counter = 0;
                deepest = 0;
                const double totalDb = 20 * std::log10 (total + 1e-9);
                for (int b = 0; b < kBands; ++b)
                {
                    const double db = whole ? totalDb : 20 * std::log10 (env[b] + 1e-9);
                    const double g = -depth * juce::jlimit (0.0, 1.0, (db - thr) / 12);
                    if (std::abs (g - gain[b]) > 0.05) { gain[b] = g; cut[b].peaking (sr, freq[b], 2.0, g * 0.55); }   // neighbouring bands overlap: together they reach about Depth
                    deepest = juce::jmin (deepest, gain[b]);
                }
            }
            float l = L[i], r = R != L ? R[i] : l;
            for (int b = 0; b < kBands; ++b)
                if (gain[b] < -0.05) { l = cut[b].run (0, l); r = cut[b].run (1, r); }
            L[i] = l;
            if (R != L) R[i] = r;
        }
    }
    double meter (int) const override { return deepest; }
};

// Lyricore's full vocal chain (EQs, de-esser, compressors, saturation, pitch, cleanup, delay, reverb, morph wheel),
// set by one of its presets. Its delay changes with the preset, so it's padded to the most any preset needs:
// the delay Roomtone compensates stays the same.
struct LyricoreP : FxPlugin::Processor
{
    lyricore::engine::Engine eng;
    double sr = 48000;
    int applied = -1, maxLatency = 0;
    std::vector<float> pad[2];
    int padW = 0, padLen = 1;
    void prepare (double rate) override
    {
        sr = rate;
        eng.prepare (sr, 4096);
        // the most any preset delays the sound
        std::vector<float> l (256, 0.0f), r (256, 0.0f);
        float* io[2] = { l.data(), r.data() };
        maxLatency = 0;
        for (int i = 0; i < lyricore::presets::count(); ++i)
        {
            lyricore::presets::apply (eng.params(), i);
            eng.params().set (lyricore::params::Mode, 1);
            eng.process (io, 2, 256);
            eng.process (io, 2, 256);
            maxLatency = juce::jmax (maxLatency, eng.latencySamples());
        }
        maxLatency += 64;
        eng.reset();
        applied = -1;
        padLen = maxLatency + 4096 + 8;
        for (auto& b : pad) b.assign ((size_t) padLen, 0.0f);
        padW = 0;
    }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double bpm) override
    {
        using namespace lyricore::params;
        auto& ps = eng.params();
        const int pr = juce::jlimit (0, lyricore::presets::count() - 1, (int) v ("preset"));
        if (pr != applied) { lyricore::presets::apply (ps, pr); applied = pr; }
        ps.set (Mode, 1);   // full quality
        ps.set (Amount, (float) v ("amount"));
        ps.set (Mix, (float) v ("mix"));
        ps.set (InputGain, (float) v ("input"));
        ps.set (OutputGain, (float) v ("output"));
        ps.set (AutoInput, v ("autoInput") > 0.5 ? 1.0f : 0.0f);
        const double depth = v ("morphDepth");
        if (depth > 0.01)
        {
            ps.set (MorphEnable, 1);
            ps.set (MorphAngle, (float) v ("morphAngle"));
            ps.set (MorphDepth, (float) depth);
        }
        if (v ("songKey") > 0.5)
        {
            ps.set (PitchKey, (float) gSongKey.load());
            ps.set (PitchScale, gSongMinor.load() ? 2.0f : 1.0f);
        }
        eng.setTempo (bpm);
    }
    void process (float* L, float* R, int n) override
    {
        float mono[4096];
        for (int i = 0; i < n; i += 4096)
        {
            const int m = juce::jmin (4096, n - i);
            if (L == R) std::copy (L + i, L + i + m, mono);
            float* io[2] = { L + i, L == R ? mono : R + i };
            eng.process (io, 2, m);
            // pad the delay up to the fixed one
            const int extra = juce::jlimit (0, padLen - 4097, maxLatency - eng.latencySamples());
            for (int k = 0; k < m; ++k)
            {
                pad[0][(size_t) padW] = io[0][k];
                pad[1][(size_t) padW] = io[1][k];
                const int rd = (padW - extra + padLen) % padLen;
                io[0][k] = pad[0][(size_t) rd];
                io[1][k] = pad[1][(size_t) rd];
                padW = (padW + 1) % padLen;
            }
        }
    }
    int latency() const override { return maxLatency; }
    double tail() const override { return 6.0; }
    double meter (int) const override { return eng.pitchCorrectionCents(); }
};

// Lyricore's whole desktop edition on the track: its own screen (every module, presets, the Morph Wheel)
struct HostedP : FxPlugin::Processor
{
    std::unique_ptr<juce::AudioProcessor> p;
    HostedPlayHead head;
    juce::MidiBuffer midi;
    double sr = 48000;
    int block = 4096;
    bool ready = false;
    std::vector<float> mono;
    explicit HostedP (juce::AudioProcessor* made) : p (made) { p->setPlayHead (&head); }
    void prepare (double rate) override
    {
        sr = rate;
        if (ready) p->releaseResources();
        p->setPlayConfigDetails (2, 2, sr, block);
        p->prepareToPlay (sr, block);
        mono.assign ((size_t) block, 0.0f);
        ready = true;
    }
    void update (const std::function<double (const char*)>&, const std::function<double (int, const char*)>&, double bpm) override { head.bpm = bpm; }
    void process (float* L, float* R, int n) override
    {
        if (! ready) return;
        for (int i = 0; i < n; i += block)
        {
            const int m = juce::jmin (block, n - i);
            float* chans[2] = { L + i, R != L ? R + i : nullptr };
            if (! chans[1]) { std::copy (L + i, L + i + m, mono.begin()); chans[1] = mono.data(); }
            juce::AudioBuffer<float> view (chans, 2, m);
            midi.clear();
            p->processBlock (view, midi);
            if (R == L) for (int k = 0; k < m; ++k) L[i + k] = 0.5f * (L[i + k] + chans[1][k]);
        }
    }
    int latency() const override { return p->getLatencySamples(); }
    double tail() const override { return p->getTailLengthSeconds(); }
    juce::AudioProcessor* hosted() override { return p.get(); }
};

// One of your own plug-ins (VST3 / AU / AUv3). It opens in the background; until then (or if it isn't installed on
// this computer) the sound passes through unchanged, and its saved settings are kept for when it's back.
struct ExternalP : FxPlugin::Processor
{
    std::unique_ptr<juce::AudioPluginInstance> p;
    juce::CriticalSection lock;
    HostedPlayHead head;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf;
    double sr = 0;
    static constexpr int block = 2048;

    void set (std::unique_ptr<juce::AudioPluginInstance> np)
    {
        if (np) np->setPlayHead (&head);
        std::unique_ptr<juce::AudioPluginInstance> old;
        {
            const juce::ScopedLock sl (lock);
            old = std::move (p);
            p = std::move (np);
            if (p && sr > 0) prepareLocked();
        }
        if (old) old->releaseResources();
    }
    void prepareLocked()
    {
        p->enableAllBuses();
        auto layout = p->getBusesLayout();
        if (layout.inputBuses.size() > 0) layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        if (layout.outputBuses.size() > 0) layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        p->setBusesLayout (layout);   // keeps its own if it can't do stereo
        p->setRateAndBufferSizeDetails (sr, block);
        p->prepareToPlay (sr, block);
        buf.setSize (juce::jmax (2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), block);
    }
    void prepare (double rate) override
    {
        const juce::ScopedLock sl (lock);
        sr = rate;
        if (p) { p->releaseResources(); prepareLocked(); }
    }
    void update (const std::function<double (const char*)>&, const std::function<double (int, const char*)>&, double bpm) override { head.bpm = bpm; }
    void process (float* L, float* R, int n) override
    {
        const juce::ScopedTryLock sl (lock);
        if (! sl.isLocked() || ! p) return;   // opening or missing: unchanged
        const int outs = p->getTotalNumOutputChannels();
        if (outs == 0) return;
        for (int i = 0; i < n; i += block)
        {
            const int m = juce::jmin (block, n - i);
            buf.clear (0, m);
            buf.copyFrom (0, 0, L + i, m);
            buf.copyFrom (1, 0, R + i, m);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), m);
            midi.clear();
            p->processBlock (view, midi);
            for (int c = 0; c < juce::jmin (2, view.getNumChannels()); ++c)   // a plug-in that puts out NaN/inf must not silence the track
            {
                auto* d = view.getWritePointer (c);
                for (int k = 0; k < m; ++k) if (! std::isfinite (d[k])) { view.copyFrom (0, 0, L + i, m); view.copyFrom (1, 0, R + i, m); c = 2; break; }
            }
            std::copy (view.getReadPointer (0), view.getReadPointer (0) + m, L + i);
            if (R != L) std::copy (view.getReadPointer (outs > 1 ? 1 : 0), view.getReadPointer (outs > 1 ? 1 : 0) + m, R + i);
        }
    }
    int latency() const override { const juce::ScopedLock sl (lock); return p ? p->getLatencySamples() : 0; }
    double tail() const override { const juce::ScopedLock sl (lock); return p ? juce::jmin (30.0, p->getTailLengthSeconds()) : 0.0; }
    juce::AudioProcessor* hosted() override { return p.get(); }
};

static void lyricoreDefaults (lyricore::engine::ParamCache& c, double sr)
{
    for (int i = 0; i < lyricore::params::kNumParams; ++i) c.v[i] = lyricore::params::kParams[i].defaultValue;
    c.sampleRate = sr;
}

// Voice cleaner: Lyricore's cleanup (spectral noise reduction, room noise, de-reverb, hum notches, gate).
// The spectral stage always runs, so its latency (about 21 ms) stays the same whatever the settings.
struct VoiceCleanP : FxPlugin::Processor
{
    lyricore::modules::Cleanup m;
    lyricore::engine::ParamCache c;
    double sr = 48000;
    bool ready = false;
    int hum = -1;
    void prepare (double rate) override { sr = rate; m.prepare ({ sr, lyricore::engine::kControlBlock }); ready = false; }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        using namespace lyricore::params;
        lyricoreDefaults (c, sr);
        c.v[NrEnable] = 1;
        c.v[NrAmount] = (float) v ("noise");
        c.v[NrSensitivity] = (float) v ("sense");
        c.v[NrArtifact] = (float) v ("smooth");
        c.v[NrHum] = (float) v ("hum");
        c.v[NrHumAmount] = 80;
        c.v[NrRoom] = (float) v ("room");
        c.v[DrvEnable] = 1;
        c.v[DrvAmount] = (float) v ("dereverb");
        c.v[NrGateThresh] = (float) v ("gateThresh");
        c.v[NrGateRange] = (float) v ("gateRange");
        if (! ready) { m.applyDiscrete (c); m.update (c); m.selectConfig (c); ready = true; hum = (int) v ("hum"); }
        if ((int) v ("hum") != hum) { m.applyDiscrete (c); hum = (int) v ("hum"); }
        m.update (c);
    }
    void process (float* L, float* R, int n) override
    {
        if (! ready) return;
        for (int i = 0; i < n; i += lyricore::engine::kControlBlock)
        {
            const int k = juce::jmin (lyricore::engine::kControlBlock, n - i);
            if (L == R) { std::copy (L + i, L + i + k, mono); m.process (L + i, mono, k); }
            else m.process (L + i, R + i, k);
        }
    }
    int latency() const override { return m.maxLatency(); }
    double meter (int) const override { return m.gateGainDb(); }
    float mono[lyricore::engine::kControlBlock] {};
};

// Vocal rider: Lyricore's automatic level riding (like a fader moved by hand through the take).
struct RiderP : FxPlugin::Processor
{
    lyricore::modules::VocalRider m;
    lyricore::engine::ParamCache c;
    double sr = 48000;
    bool ready = false;
    void prepare (double rate) override { sr = rate; m.prepare ({ sr, lyricore::engine::kControlBlock }); ready = false; }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        using namespace lyricore::params;
        lyricoreDefaults (c, sr);
        c.v[RiderEnable] = 1;
        c.v[RiderMode] = 0;
        c.v[RiderTarget] = (float) v ("target");
        c.v[RiderRange] = (float) v ("range");
        c.v[RiderSpeed] = (float) v ("speed");
        c.v[RiderSensitivity] = (float) v ("sense");
        if (! ready) { m.applyDiscrete (c); ready = true; }
        m.update (c);
    }
    void process (float* L, float* R, int n) override
    {
        if (! ready) return;
        for (int i = 0; i < n; i += lyricore::engine::kControlBlock)
        {
            const int k = juce::jmin (lyricore::engine::kControlBlock, n - i);
            if (L == R) { std::copy (L + i, L + i + k, mono); m.process (L + i, mono, k); }
            else m.process (L + i, R + i, k);
        }
    }
    double meter (int) const override { return m.gainDb(); }
    float mono[lyricore::engine::kControlBlock] {};
};

// AutoPitch: Lyricore's pitch corrector (pitch detection + PSOLA, formant keeping). Follows the song's key unless set.
struct AutoPitchP : FxPlugin::Processor
{
    classictune::Corrector ct;   // Natural / Classic
    int sound = 0, voiceRange = -1;
    std::vector<float> padL, padR;   // both ways get the same delay, so switching keeps tracks in time
    int padPos = 0, padLen = 0;
    lyricore::modules::PitchCorrector pc;
    lyricore::engine::ParamCache cache;
    double sr = 48000;
    void fill (const std::function<double (const char*)>& v)
    {
        using namespace lyricore::params;
        for (int i = 0; i < kNumParams; ++i) cache.v[i] = kParams[i].defaultValue;
        cache.pitchEngage = 1.f;
        cache.sampleRate = sr;
        auto set = [&] (ParamId p, double x) { cache.v[p] = (float) x; };
        const int key = (int) v ("key"), scale = (int) v ("scale");
        set (PitchEnable, 1);
        set (PitchKey, key == 0 ? gSongKey.load() : key - 1);
        static const int scales[] = { 0, 1, 2, 5, 6, 7 };   // Lyricore's list: Chromatic, Major, Minor, .., Maj Pent, Min Pent, Blues
        set (PitchScale, scale == 0 ? (gSongMinor.load() ? 2 : 1) : scales[juce::jlimit (0, 5, scale - 1)]);
        set (PitchMode, v ("style"));
        set (PitchSpeed, v ("speed"));
        set (PitchHumanize, v ("humanize"));
        set (PitchStrength, v ("strength"));
        set (PitchTranspose, std::round (v ("transpose")));
        set (PitchFormantKeep, 1);
        const double f = v ("formant");
        set (FmtEnable, std::abs (f) > 0.01 ? 1 : 0);
        set (FmtShift, f);
        static const float lo[] = { 50, 70, 150 }, hi[] = { 500, 1000, 1600 };
        const int vr = juce::jlimit (0, 2, (int) v ("voice"));
        set (PitchRangeLow, lo[vr]);
        set (PitchRangeHigh, hi[vr]);
        // Natural / Classic
        sound = juce::jlimit (0, 2, (int) std::round (v ("sound")));
        if (vr != voiceRange) { voiceRange = vr; ct.prepare (sr, lo[vr], hi[vr]); }
        ct.sound = sound == 2 ? classictune::Corrector::classic : classictune::Corrector::natural;
        const bool robotic = v ("style") > 0.5;
        ct.speedMs = robotic ? 0 : v ("speed");
        ct.humanize = robotic ? 0 : v ("humanize") / 100.0;
        ct.strength = v ("strength") / 100.0;
        ct.transpose = std::round (v ("transpose"));
        static const unsigned short masks[] = {
            0xfff,                                                       // chromatic
            (1 << 0) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 11),   // major
            (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 10),   // minor
            (1 << 0) | (1 << 2) | (1 << 4) | (1 << 7) | (1 << 9),        // major pentatonic
            (1 << 0) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 10),       // minor pentatonic
            (1 << 0) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 7) | (1 << 10) };   // blues
        const int mi = scale == 0 ? (gSongMinor.load() ? 2 : 1) : scale - 1;
        ct.setScale (key == 0 ? gSongKey.load() : key - 1, masks[juce::jlimit (0, 5, mi)]);
    }
    void prepare (double rate) override
    {
        sr = rate;
        pc.prepare ({ sr, lyricore::engine::kControlBlock });
        ct.prepare (sr, 70, 1000);
        voiceRange = -1;
        padLen = std::abs (pc.maxLatency() - ct.latency());
        padL.assign ((size_t) padLen + 1, 0.f); padR.assign ((size_t) padLen + 1, 0.f); padPos = 0;
        prepared = false;
    }
    void pad (float* L, float* R, int n)   // the shorter way waits for the longer one
    {
        if (padLen == 0) return;
        for (int i = 0; i < n; ++i)
        {
            std::swap (L[i], padL[(size_t) padPos]);
            if (R != L) std::swap (R[i], padR[(size_t) padPos]);
            padPos = (padPos + 1) % padLen;
        }
    }
    void update (const std::function<double (const char*)>& v, const std::function<double (int, const char*)>&, double) override
    {
        fill (v);
        if (! prepared) { pc.update (cache); pc.selectConfig (cache); prepared = true; }
        pc.update (cache);
    }
    void process (float* L, float* R, int n) override
    {
        if (! prepared) return;
        if (sound != 0)
        {
            ct.process (L, R == L ? nullptr : R, n);
            if (ct.latency() < pc.maxLatency()) pad (L, R, n);
            return;
        }
        for (int i = 0; i < n; i += lyricore::engine::kControlBlock)
        {
            const int m = juce::jmin (lyricore::engine::kControlBlock, n - i);
            if (L == R) { std::copy (L + i, L + i + m, mono); pc.process (L + i, mono, m); }
            else pc.process (L + i, R + i, m);
        }
        if (pc.maxLatency() < ct.latency()) pad (L, R, n);
    }
    int latency() const override { return juce::jmax (pc.maxLatency(), ct.latency()); }
    double meter (int) const override { return sound != 0 ? ct.correctionCents() : pc.correctionCents(); }
    bool prepared = false;
    float mono[lyricore::engine::kControlBlock] {};
};

std::unique_ptr<FxPlugin::Processor> makeProcessor (const std::string& id)
{
    if (id == "autopitch") return std::make_unique<AutoPitchP>();
    if (id == "lyricore") return std::make_unique<LyricoreP>();
    if (id == "lyricoreFull") return std::make_unique<HostedP> (makeFullLyricore());
    if (id == "masterSession") return std::make_unique<HostedP> (makeMasterSession());
    if (id == "plugin") return std::make_unique<ExternalP>();
    if (id == "micmod") return std::make_unique<MicModP>();
    if (id == "space") return std::make_unique<SpaceP>();
    if (id == "master") return std::make_unique<MasterP>();
    if (id == "voiceclean") return std::make_unique<VoiceCleanP>();
    if (id == "rider") return std::make_unique<RiderP>();
    if (id == "comp6") return std::make_unique<CompP>();
    if (id == "gate6") return std::make_unique<GateP>();
    if (id == "deess6") return std::make_unique<DeEssP>();
    if (id == "sat6") return std::make_unique<SatP>();
    if (id == "imager6") return std::make_unique<ImagerP>();
    if (id == "trans6") return std::make_unique<TransP>();
    if (id == "limit6") return std::make_unique<LimitP>();
    if (id == "reverb") return std::make_unique<ReverbP>();
    if (id == "delay") return std::make_unique<DelayP>();
    if (id == "chorus") return std::make_unique<ModDelayP> (false);
    if (id == "flanger") return std::make_unique<ModDelayP> (true);
    if (id == "phaser") return std::make_unique<PhaserP>();
    if (id == "tremolo") return std::make_unique<TremoloP>();
    if (id == "lofi") return std::make_unique<LofiP>();
    return std::make_unique<CompP>();
}

} // namespace

// ============================================================================ the plug-in

const char* FxPlugin::xmlTypeName = "roomtoneFx";
static const juce::Identifier kKindId ("fxKind");

FxPlugin::FxPlugin (te::PluginCreationInfo info) : Plugin (info)
{
    kindPtr = fxKind (state[kKindId].toString().toStdString());
    if (! kindPtr) { kindPtr = &fxKinds()[0]; state.setProperty (kKindId, juce::String (kindPtr->id), nullptr); }
    auto& lay = layoutOf (*kindPtr);
    values = std::vector<std::atomic<double>> (lay.ids.size());
    proc = makeProcessor (kindPtr->id);
    if (kindPtr->id == "plugin") openUserPlugin();
    if (auto* h = proc->hosted())
    {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (state["hostedState"].toString()) && mb.getSize() > 0)
            h->setStateInformation (mb.getData(), (int) mb.getSize());
        for (auto& hp : makeHostedParams (*this, *h)) addAutomatableParameter (hp);   // its knobs can be automated
    }
    readState();
    state.addListener (&watch);
    if (clipId() != 0) { gateTimer.o = this; gateTimer.startTimer (150); }
}

void FxPlugin::openUserPlugin()
{
    auto* ext = static_cast<ExternalP*> (proc.get());
    juce::PluginDescription d;
    if (auto xml = juce::XmlDocument::parse (state["pluginDesc"].toString())) d.loadFromXml (*xml);
    if (auto known = userplugins::find (d.createIdentifierString())) d = *known;   // its current version and path
    if (d.name.isEmpty()) { missing = "a plug-in"; return; }
    missing = d.name + " (opening)";
    userplugins::open (d, sr, 512, [this, ext, d, alive = std::weak_ptr<int> (alive_)] (std::unique_ptr<juce::AudioPluginInstance> inst, juce::String err) {
        if (alive.expired()) return;
        if (! inst) { missing = d.name; DBG ("Couldn't open " + d.name + ": " + err); return; }
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (state["hostedState"].toString()) && mb.getSize() > 0)
            inst->setStateInformation (mb.getData(), (int) mb.getSize());
        ext->set (std::move (inst));
        if (auto* h = ext->hosted()) for (auto& hp : makeHostedParams (*this, *h)) addAutomatableParameter (hp);   // its knobs can be automated
        missing.clear();
        edit.restartPlayback();   // its latency is known now
    });
}

FxPlugin::~FxPlugin()
{
    gateTimer.stopTimer();
    alive_.reset();
    removeHostedParams (*this);
    state.removeListener (&watch);
    notifyListenersOfDeletion();
}

juce::String FxPlugin::getName() const
{
    if (kindPtr && kindPtr->id == "plugin")
        return state["pluginName"].toString() + (missing.isNotEmpty() && ! missing.endsWith ("(opening)") ? " (not installed here)" : "");
    return kindPtr ? juce::String (kindPtr->name) : "Effect";
}


void FxPlugin::readState()
{
    auto& lay = layoutOf (*kindPtr);
    for (size_t i = 0; i < lay.ids.size(); ++i)
    {
        auto v = state.getProperty (juce::Identifier (lay.ids[i]));
        values[i].store (v.isVoid() ? lay.defaults[i] : (double) v, std::memory_order_relaxed);
    }
    ++gVersion;
}

double FxPlugin::param (const std::string& id) const
{
    auto& lay = layoutOf (*kindPtr);
    auto it = lay.index.find (id);
    return it == lay.index.end() ? 0.0 : values[(size_t) it->second].load (std::memory_order_relaxed);
}

void FxPlugin::setParam (const std::string& id, double v, juce::UndoManager* um)
{
    auto& lay = layoutOf (*kindPtr);
    if (lay.index.count (id))
        state.setProperty (juce::Identifier (id), v, um);
}

double FxPlugin::meterDb (int band) const { return proc ? proc->meter (band) : 0.0; }

void FxPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sr = info.sampleRate;
    if (! (proc && (proc->hosted() || kindPtr->id == "plugin")))   // a hosted edition keeps its sound (and its open screen) across restarts
        proc = makeProcessor (kindPtr->id);
    proc->prepare (sr);
    dry.setSize (2, juce::jmax (512, info.blockSizeSamples), false, false, true);
    if (clipId() != 0) syncClipRange();
    ++gVersion;
}

void FxPlugin::reset()
{
    if (proc) proc->prepare (sr);
    ++gVersion;
}

juce::AudioProcessor* FxPlugin::hostedProcessor() { return proc ? proc->hosted() : nullptr; }

void FxPlugin::flushPluginStateToValueTree()
{
    Plugin::flushPluginStateToValueTree();
    if (auto* h = hostedProcessor())
    {
        juce::MemoryBlock mb;
        h->getStateInformation (mb);
        state.setProperty ("hostedState", mb.toBase64Encoding(), nullptr);
    }
}

void FxPlugin::getChannelNames (juce::StringArray* ins, juce::StringArray* outs)
{
    Plugin::getChannelNames (ins, outs);
    if (ins && kindPtr && kindPtr->id == "space")
    {
        ins->add ("Sidechain L");
        ins->add ("Sidechain R");
    }
}

uint64_t FxPlugin::clipId() const
{
    return state.hasProperty ("roomtoneClip") ? (uint64_t) state["roomtoneClip"].toString().getLargeIntValue() : 0;
}

void FxPlugin::syncClipRange()
{
    const auto id = clipId();
    if (id == 0) { gateTimer.stopTimer(); return; }
    auto* mine = dynamic_cast<te::AudioTrack*> (getOwnerTrack());
    double a = -1, b = -1;
    if (mine)
        for (auto* c : mine->getClips())
            if (c->itemID.getRawID() == id)
            {
                a = c->getPosition().getStart().inSeconds();
                b = c->getPosition().getEnd().inSeconds();
            }
    gateStart = a; gateEnd = b;
    if (! gateTimer.isTimerRunning()) { gateTimer.o = this; gateTimer.startTimer (150); }
}

double FxPlugin::getLatencySeconds() { return proc ? proc->latency() / sr : 0.0; }
double FxPlugin::getTailLength() const { return proc ? proc->tail() : 0.0; }

void FxPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0 || ! proc)
        return;
    const int ver = gVersion.load (std::memory_order_relaxed);
    if (ver != seenVersion)
    {
        auto& lay = layoutOf (*kindPtr);
        auto v = [&] (const char* id) { auto it = lay.index.find (id); return it == lay.index.end() ? 0.0 : values[(size_t) it->second].load (std::memory_order_relaxed); };
        auto bv = [&] (int b, const char* id) { auto it = lay.index.find (bandParamId (b, id)); return it == lay.index.end() ? 0.0 : values[(size_t) it->second].load (std::memory_order_relaxed); };
        const double bpm = edit.tempoSequence.getTempos()[0]->getBpm();
        proc->update (v, bv, bpm);
        seenVersion = ver;
    }
    auto& buf = *fc.destBuffer;
    float* L = buf.getWritePointer (0, fc.bufferStartSample);
    float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1, fc.bufferStartSample) : L;
    const int n = fc.bufferNumSamples;
    const bool gated = state.hasProperty ("roomtoneClip");
    if (gated)
    {
        // only this clip's stretch of the track goes in: g = 1 inside it (3 ms fades at the edges), 0 outside;
        // out = dry * (1 - g) + effect (in * g), so after the clip the effect's tail (a reverb, an echo) still rings
        const double s0 = gateStart.load(), s1 = gateEnd.load();
        const double t0 = fc.editTime.getStart().inSeconds(), t1 = fc.editTime.getEnd().inSeconds();
        const bool hostedPlug = isUserPlugin() || proc->latency() > 0;   // your plug-ins keep running every block (fed silence outside the clip), as on a track
        if (! hostedPlug && (s0 < 0 || t1 < s0 - 0.01 || t0 > s1 + juce::jmin (30.0, getTailLength()) + 0.05))
            return;   // nowhere near the clip: untouched
        const double ramp = 0.003, dt = n > 0 ? (t1 - t0) / n : 0.0;
        if (dry.getNumSamples() < n) dry.setSize (2, n, false, false, true);
        float* dL = dry.getWritePointer (0);
        float* dR = dry.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const double t = t0 + i * dt;
            const float g = s0 < 0 ? 0.0f : (float) juce::jlimit (0.0, 1.0, juce::jmin ((t - s0) / ramp + 1.0, (s1 - t) / ramp));
            dL[i] = L[i] * (1.0f - g); dR[i] = R[i] * (1.0f - g);
            L[i] *= g; if (R != L) R[i] *= g;
        }
        if (kindPtr->id == "space" && buf.getNumChannels() > 2)
            proc->processWithSidechain (L, R, buf.getReadPointer (2, fc.bufferStartSample),
                                        buf.getNumChannels() > 3 ? buf.getReadPointer (3, fc.bufferStartSample) : nullptr, n);
        else
            proc->process (L, R, n);
        const int lat = juce::jlimit (0, 1 << 18, proc->latency());
        if (lat > 0)   // the effect's output comes out lat samples late: the untouched part waits as long
        {
            if ((int) dryDelayL.size() != lat) { dryDelayL.assign ((size_t) lat, 0.0f); dryDelayR.assign ((size_t) lat, 0.0f); dryDelayPos = 0; }
            for (int i = 0; i < n; ++i)
            {
                std::swap (dL[i], dryDelayL[(size_t) dryDelayPos]);
                std::swap (dR[i], dryDelayR[(size_t) dryDelayPos]);
                if (++dryDelayPos >= lat) dryDelayPos = 0;
            }
        }
        for (int i = 0; i < n; ++i) { L[i] += dL[i]; if (R != L) R[i] += dR[i]; }
        return;
    }
    if (kindPtr->id == "space" && buf.getNumChannels() > 2)
        proc->processWithSidechain (L, R, buf.getReadPointer (2, fc.bufferStartSample),
                                    buf.getNumChannels() > 3 ? buf.getReadPointer (3, fc.bufferStartSample) : nullptr, fc.bufferNumSamples);
    else
        proc->process (L, R, fc.bufferNumSamples);
}

} // namespace roomtone
