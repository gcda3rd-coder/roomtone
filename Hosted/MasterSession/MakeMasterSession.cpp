// Master Session (GC Master Session, MIT) built into Roomtone: the same DSP engine and the same six-page screen as the
// VST3 / MPC versions, wrapped as a JUCE processor so it runs on every platform Roomtone does (Windows, Mac, iPad)
// with nothing to install. The engine is driven through the MPC framework's internal entry points, as the VST3
// wrapper does; the screen is the platform-independent editor (ms_editor.h) drawn into a JUCE image.
#if defined(_WIN32) && ! defined(NOMINMAX)
 #define NOMINMAX
#endif
#define MS_NO_VST2_ENTRY 1
#define MS_NO_REF_FOLDER 1
#include "src/MasterSession.cpp"
#include "src/ms_editor.h"

#ifndef MS_STB_WRITE_IMPL_DONE
 #define MS_STB_WRITE_IMPL_DONE
 #define STB_IMAGE_WRITE_IMPLEMENTATION
 #define STB_IMAGE_WRITE_STATIC
 #if defined(__GNUC__) || defined(__clang__)
  #pragma GCC diagnostic push
  #pragma GCC diagnostic ignored "-Wunused-function"
  #pragma GCC diagnostic ignored "-Wmissing-field-initializers"
 #endif
 #include "third_party/stb_image_write.h"
 #if defined(__GNUC__) || defined(__clang__)
  #pragma GCC diagnostic pop
 #endif
#endif

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>

namespace roomtone {
namespace {

juce::File presetFolder()
{
    auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Master Session").getChildFile ("Presets");
    d.createDirectory();
    return d;
}
juce::File releaseFolder()
{
    auto d = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Master Session");
    d.createDirectory();
    return d;
}
std::string stamp() { return juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S").toStdString(); }

struct EqCache
{
    ms::EqSection sec[ms::kEqSlots];
    bool on = true;
    void refresh (::MasterSession* e) { const ms::EqSettings s = e->eqSettingsNow(); on = s.on; ms::buildSections (s, sec); }
};

class MsProcessor;

// one engine parameter, seen by Roomtone (automation lanes, undo-free knob moves)
class MsParam : public juce::AudioProcessorParameterWithID
{
public:
    MsParam (::MasterSession& e, int i)
        : juce::AudioProcessorParameterWithID (juce::ParameterID ("p" + juce::String (i), 1), juce::String (e.param (i).name)), eng (e), index (i) {}
    float getValue() const override { return eng.getNormalised (index); }
    void setValue (float v) override
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        if (v != eng.getNormalised (index)) eng.setNormalised (index, v);
    }
    float getDefaultValue() const override { const auto& p = eng.param (index); return p.toNormalised (p.def); }
    juce::String getText (float v, int) const override
    {
        const auto& p = eng.param (index);
        const float plain = p.toPlain (v);
        std::string s;
        if (! eng.formatValue (index, plain, s)) s = p.display (plain);
        if (! p.unit.empty() && p.kind != mpc::Param::Kind::Choice && p.kind != mpc::Param::Kind::Bool && s != "-inf" && s != "Off")
            s += (p.unit == "%" || p.unit == ":1") ? p.unit : " " + p.unit;
        return juce::String (s);
    }
    float getValueForText (const juce::String& t) const override { return eng.param (index).toNormalised ((float) t.getDoubleValue()); }
    int getNumSteps() const override
    {
        const auto& p = eng.param (index);
        switch (p.kind)
        {
            case mpc::Param::Kind::Bool: return 2;
            case mpc::Param::Kind::Choice: return juce::jmax (2, (int) p.choices.size());
            case mpc::Param::Kind::Int: return juce::jmax (2, (int) std::lround (p.max - p.min) + 1);
            default: return juce::AudioProcessor::getDefaultNumParameterSteps();
        }
    }
    bool isDiscrete() const override { return eng.param (index).kind != mpc::Param::Kind::Float; }
    bool isAutomatable() const override
    {
        const bool preset = index >= kFirstPreset && index < kFirstPreset + kNumPresetParams;
        return eng.param (index).automatable && ! ::MasterSession::isDisplayOnly (index) && index != kHelp && index != kSplash && ! preset;
    }
    bool isMetaParameter() const override { return false; }
private:
    ::MasterSession& eng;
    const int index;
};

class MsEditor;

class MsProcessor : public juce::AudioProcessor
{
public:
    MsProcessor() : juce::AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
        engine.setUserPresetFolder (presetFolder().getFullPathName().toStdString());
        for (int i = 0; i < engine.numParams(); ++i)
        {
            auto* p = new MsParam (engine, i);
            params.push_back (p);
            addParameter (p);
        }
    }
    ~MsProcessor() override = default;

    ::MasterSession& eng() { return engine; }
    void touched (int i, int what)   // the screen moved a knob: 0 begin, 1 value, 2 end
    {
        if (i < 0 || i >= (int) params.size()) return;
        if (what == 0) params[(size_t) i]->beginChangeGesture();
        else if (what == 1) params[(size_t) i]->sendValueChangedMessageToListeners (engine.getNormalised (i));
        else params[(size_t) i]->endChangeGesture();
    }

    const juce::String getName() const override { return "Master Session"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return juce::jmax (1, engine.numPrograms()); }
    int getCurrentProgram() override { return engine.currentProgram(); }
    void setCurrentProgram (int i) override { if (i != engine.currentProgram()) engine.setProgram (i); }
    const juce::String getProgramName (int i) override { return engine.programName (i); }
    void changeProgramName (int, const juce::String&) override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
        return (out == juce::AudioChannelSet::stereo() && (in == out || in == juce::AudioChannelSet::mono()))
            || (out == juce::AudioChannelSet::mono() && in == out);
    }

    void prepareToPlay (double sr, int block) override
    {
        engine.internalSetSampleRate (sr);
        engine.internalSetBlockSize (juce::jmax (64, block));
        for (auto& s : scratch) s.assign ((size_t) juce::jmax (64, block), 0.0f);
        engine.internalResume();
        setLatencySamples (engine.latencyNow());
    }
    void releaseResources() override { engine.internalSuspend(); }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals nd;
        const int n = buf.getNumSamples(), ch = buf.getNumChannels();
        if (n <= 0 || ch < 1 || scratch[0].empty()) return;
        const int cap = (int) scratch[0].size();
        for (int pos = 0; pos < n; pos += cap)
        {
            const int m = juce::jmin (cap, n - pos);
            float* L = buf.getWritePointer (0, pos);
            float* R = ch > 1 ? buf.getWritePointer (1, pos) : nullptr;
            std::copy (L, L + m, scratch[0].data());
            std::copy (R ? R : L, (R ? R : L) + m, scratch[1].data());
            float* ins[2] = { scratch[0].data(), scratch[1].data() };
            if (R) { float* outs[2] = { L, R }; engine.internalProcess (ins, outs, m); }
            else
            {
                float* outs[2] = { scratch[2].data(), scratch[3].data() };
                engine.internalProcess (ins, outs, m);
                for (int k = 0; k < m; ++k) L[k] = 0.5f * (scratch[2][(size_t) k] + scratch[3][(size_t) k]);
            }
        }
        if (engine.latencyNow() != getLatencySamples()) latencyDirty = true;
    }
    bool latencyDirty = false;

    void getStateInformation (juce::MemoryBlock& out) override
    {
        const std::vector<uint8_t>& chunk = engine.internalSaveState();
        juce::MemoryOutputStream s (out, false);
        s.write ("MSRT0001", 8);
        s.writeInt ((int) chunk.size());
        if (! chunk.empty()) s.write (chunk.data(), chunk.size());
        const auto refs = engine.refPaths();
        s.writeInt ((int) refs.size());
        for (auto& r : refs) s.writeString (juce::String::fromUTF8 (r.c_str()));
    }
    void setStateInformation (const void* data, int size) override
    {
        juce::MemoryInputStream s (data, (size_t) size, false);
        char magic[8] = {};
        if (s.read (magic, 8) != 8 || std::memcmp (magic, "MSRT0001", 8) != 0) return;
        const int n = s.readInt();
        if (n < 0 || n > (64 << 20)) return;
        std::vector<uint8_t> chunk ((size_t) n);
        if (n > 0 && s.read (chunk.data(), n) != n) return;
        if (! engine.internalLoadState (chunk.data(), chunk.size())) return;
        const int nr = s.readInt();
        std::vector<std::string> refs;
        for (int i = 0; i < nr && i < 64 && ! s.isExhausted(); ++i) refs.push_back (s.readString().toStdString());
        if (! refs.empty()) engine.refSetPaths (refs);
        updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
    }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

private:
    ::MasterSession engine;
    std::vector<MsParam*> params;
    std::vector<float> scratch[4];
};

// ------------------------------------------------------------------------------------------------ the screen
class MsEditor : public juce::AudioProcessorEditor, private juce::Timer, public juce::FileDragAndDropTarget
{
public:
    explicit MsEditor (MsProcessor& p) : juce::AudioProcessorEditor (p), proc (p)
    {
        ::MasterSession* e = &proc.eng();
        eq.refresh (e);
        msg::Host h;
        h.numParams = [e] { return e->numParams(); };
        h.getNorm = [e] (int i) { return (double) e->getNormalised (i); };
        h.getPlain = [e] (int i) { return e->get (i); };
        h.toNorm = [e] (int i, double v) { return (double) e->param (i).toNormalised ((float) v); };
        h.toPlain = [e] (int i, double v) { return (double) e->param (i).toPlain ((float) v); };
        h.text = [this] (int i, double v) { return proc.getParameters()[i]->getText ((float) v, 64).toStdString(); };
        h.name = [e] (int i) { return e->param (i).name; };
        h.numChoices = [e] (int i) { const mpc::Param& q = e->param (i);
            return q.kind == mpc::Param::Kind::Choice ? (int) q.choices.size() : q.kind == mpc::Param::Kind::Bool ? 2 : 0; };
        h.choice = [e] (int i, int c) { const mpc::Param& q = e->param (i);
            if (q.kind == mpc::Param::Kind::Bool) return std::string (c ? "On" : "Off");
            return c >= 0 && c < (int) q.choices.size() ? q.choices[(size_t) c] : std::string(); };
        h.defaultNorm = [e] (int i) { return (double) e->param (i).toNormalised (e->param (i).def); };
        h.begin = [this] (int i) { proc.touched (i, 0); };
        h.perform = [this, e] (int i, double v) { e->setNormalised (i, (float) juce::jlimit (0.0, 1.0, v)); proc.touched (i, 1); };
        h.end = [this] (int i) { proc.touched (i, 2); };
        h.hiSpectrum = [e] { return e->hiResSpectrum(); };
        h.glueIn = [e] { return e->glueInDb.load(); };
        h.eqMagDb = [this] (int bit, double hz) { return eq.on ? 20.0 * std::log10 (std::max (1e-6, ms::eqAnalogMag (eq.sec, bit, hz))) : 0.0; };
        h.bandMagDb = [this] (int b, double hz) {
            const ms::EqSection& s = eq.sec[8 + b];
            return s.active ? 10.0 * std::log10 (std::max (1e-12, s.proto.mag2 (ms::kTwoPi * hz))) : 0.0; };
        h.numPrograms = [e] { return e->numPrograms(); };
        h.programName = [e] (int i) { return std::string (e->programName (i)); };
        h.currentProgram = [e] { return e->currentProgram(); };
        h.setProgram = [e] (int i) { e->setProgram (i); };
        h.getZoom = [this] { return zoom; };
        h.setZoom = [this] (float z) { setZoom (z); };
        h.autoSummary = [e] { return e->autoSummary(); };
        h.refState = [e] (int s) { return e->refInfo (s).state; };
        h.refName = [e] (int s) { return e->refInfo (s).name; };
        h.refLine = [e] (int s) {
            const auto r = e->refInfo (s);
            if (r.state == 3) return "Can't load: " + r.err;
            if (r.state != 2) return std::string();
            char b[200];
            std::snprintf (b, sizeof b, "%.1f LUFS   PLR %.1f   LRA %.1f   %.0f s%s%s", r.st.lufsI, r.st.plr, r.st.lra, r.st.seconds,
                           r.tk.bpm > 0 ? ("   " + std::to_string ((int) std::lround (r.tk.bpm)) + " BPM").c_str() : "",
                           r.tk.key > 0 ? (std::string ("   ") + ms::keyName (r.tk.key)).c_str() : "");
            return std::string (b); };
        h.refHi = [e] (int s, float* out) {
            const auto r = e->refInfo (s);
            if (r.state != 2 || ! r.st.valid) return false;
            std::memcpy (out, r.st.hiDb, sizeof r.st.hiDb);
            return true; };
        h.refStat = [e] (int s, int row) {
            const auto r = e->refInfo (s);
            if (r.state != 2) return std::string ("--");
            char b[64];
            switch (row)
            {
                case 0: std::snprintf (b, sizeof b, "%.1f LUFS", r.st.lufsI); break;
                case 1: std::snprintf (b, sizeof b, "%.1f dB", r.st.plr); break;
                case 2: std::snprintf (b, sizeof b, "%.1f LU", r.st.lra); break;
                case 3: std::snprintf (b, sizeof b, "%.1f dBTP", r.st.tpDb); break;
                case 4: if (r.tk.bpm > 0) std::snprintf (b, sizeof b, "%.1f", r.tk.bpm); else std::snprintf (b, sizeof b, "--"); break;
                default: return r.tk.key > 0 ? std::string (ms::keyName (r.tk.key)) + " (" + ms::camelot (r.tk.key) + ")" : std::string ("--");
            }
            return std::string (b); };
        h.refClear = [e] (int s) { e->refClear (s); };
        h.refLoadFiles = [e] (const std::vector<std::string>& files, int slot) { loadRefs (e, files, slot); };
        h.refBrowse = [this, e] (int slot) {
            chooser = std::make_unique<juce::FileChooser> ("Reference tracks", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                           "*.wav;*.aif;*.aiff;*.mp3;*.flac");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                [e, slot] (const juce::FileChooser& fc) {
                    std::vector<std::string> files;
                    for (auto& f : fc.getResults()) files.push_back (f.getFullPathName().toStdString());
                    if (! files.empty()) loadRefs (e, files, slot);
                }); };
        h.userPresets = [] {
            std::vector<std::string> out;
            for (auto& f : presetFolder().findChildFiles (juce::File::findFiles, false, "*.mspreset")) out.push_back (f.getFullPathName().toStdString());
            std::sort (out.begin(), out.end());
            return out; };
        h.loadPreset = [e] (const std::string& path) { e->loadPresetFile (path); };
        h.savePresetAs = [this, e] {
            chooser = std::make_unique<juce::FileChooser> ("Save preset", presetFolder().getChildFile ("My preset.mspreset"), "*.mspreset");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                [e] (const juce::FileChooser& fc) {
                    auto f = fc.getResult();
                    if (f == juce::File()) return;
                    f = f.withFileExtension ("mspreset");
                    e->savePresetFile (f.getFullPathName().toStdString(), f.getFileNameWithoutExtension().toStdString());
                }); };
        h.openPresetFolder = [] { presetFolder().startAsProcess(); };
        h.recStatus = [e] { return e->recStatus(); };
        h.recSeconds = [e] { return e->recSeconds(); };
        h.recStop = [e] { e->recStop(); };
        h.recStart = [e] { e->recStart (releaseFolder().getChildFile ("Master " + juce::String (stamp()) + ".wav").getFullPathName().toStdString()); };
        h.recFile = [e] { return e->recFile(); };
        h.recError = [e] { return e->recError(); };
        h.openRecordings = [e] {
            const juce::File f (juce::String::fromUTF8 (e->recFile().c_str()));
            if (e->recFile().size() && f.existsAsFile()) f.revealToUser(); else releaseFolder().startAsProcess(); };
        h.openUrl = [] (const std::string& u) { juce::URL (juce::String (u)).launchInDefaultBrowser(); };
        h.copyText = [] (const std::string& t) { juce::SystemClipboard::copyTextToClipboard (juce::String::fromUTF8 (t.c_str())); };
        h.songBands = [e] (double* bands, double& bright) {
            const ms::AudioStats st = e->lastAnalysis();
            if (! st.valid) return false;
            double hi = 0, tot = 0;
            for (int b = 0; b < 31; ++b)
            {
                const double f = ms::bandCentre (b);
                bands[b] = st.bandDb[b] + 4.5 * std::log2 (f / 1000.0);
                const double pw = std::pow (10.0, st.bandDb[b] / 10.0);
                tot += pw; if (f >= 4000) hi += pw;
            }
            bright = tot > 0 ? std::min (1.0, std::max (0.0, 0.5 + std::log10 (std::max (1e-9, hi / tot)) / 4.0 + 0.5)) : 0.5;
            return true; };
        h.saveCover = [this] (const msg::CoverInfo& ci) { saveCover (ci); };
        h.coverState = [this] { return coverState.load(); };
        h.coverFile = [this] { std::lock_guard<std::mutex> lk (coverMutex); return coverFile; };
        editor = std::make_unique<msg::Editor> (std::move (h));
        zoom = (float) juce::jlimit (0.75, 2.0, settings().getDoubleValue ("zoom", 1.0));
        setOpaque (true);
        setWantsKeyboardFocus (false);
        applySize();
        startTimerHz (30);
    }
    ~MsEditor() override
    {
        stopTimer();
        if (coverThread.joinable()) coverThread.join();
    }

    void paint (juce::Graphics& g) override
    {
        const float scale = (float) (g.getInternalContext().getPhysicalPixelScaleFactor() * zoom);
        if (surf.W != (int) std::lround (msg::Editor::W * scale) || std::fabs (surf.s - scale) > 1e-3f)
            surf.resize (msg::Editor::W, msg::Editor::H, scale);
        editor->draw (surf);
        if (img.getWidth() != surf.W || img.getHeight() != surf.H) img = juce::Image (juce::Image::ARGB, surf.W, surf.H, false);
        {
            juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < surf.H; ++y)
            {
                auto* dst = reinterpret_cast<uint32_t*> (bd.getLinePointer (y));
                const uint32_t* src = surf.px.data() + (size_t) y * (size_t) surf.W;
                for (int x = 0; x < surf.W; ++x) dst[x] = src[x] | 0xff000000u;   // the editor draws 0x..RRGGBB, opaque
            }
        }
        g.drawImage (img, getLocalBounds().toFloat());
    }

    void mouseDown (const juce::MouseEvent& m) override
    {
        if (m.mods.isPopupMenu()) return;
        editor->mouseDown (X (m), Y (m), m.getNumberOfClicks() >= 2, m.mods.isShiftDown(), false);
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& m) override { editor->mouseDrag (X (m), Y (m)); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { editor->mouseUp(); repaint(); }
    void mouseMove (const juce::MouseEvent& m) override { editor->mouseMove (X (m), Y (m)); }
    void mouseExit (const juce::MouseEvent&) override { editor->mouseLeave(); }
    void mouseWheelMove (const juce::MouseEvent& m, const juce::MouseWheelDetails& w) override
    {
        editor->wheel (X (m), Y (m), w.deltaY * 5.0f);
        repaint();
    }
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int x, int y) override
    {
        std::vector<std::string> v;
        for (auto& f : files) v.push_back (f.toStdString());
        editor->dropFiles (v, (float) x / zoom, (float) y / zoom);
        repaint();
    }

private:
    static void loadRefs (::MasterSession* e, const std::vector<std::string>& files, int slot)
    {
        int sl = slot;
        for (const auto& f : files)
        {
            if (sl >= ::MasterSession::numRefSlots()) break;
            if (! ms::isAudioFileName (f)) continue;
            e->refLoad (sl++, f);
        }
        e->set (kRefSlot, (float) (slot + 1));
    }
    float X (const juce::MouseEvent& m) const { return m.position.x / zoom; }
    float Y (const juce::MouseEvent& m) const { return m.position.y / zoom; }
    static juce::PropertiesFile& settings()
    {
        static juce::PropertiesFile f ([] { juce::PropertiesFile::Options o; o.applicationName = "Master Session in Roomtone";
                                               o.filenameSuffix = ".settings"; o.folderName = "Roomtone"; return o; }());
        return f;
    }
    void setZoom (float z)
    {
        zoom = juce::jlimit (0.75f, 2.0f, z);
        settings().setValue ("zoom", (double) zoom);
        applySize();
    }
    void applySize()
    {
        float z = zoom;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())   // fit the screen
            z = juce::jmin (z, (float) (d->userArea.getWidth() * 0.96 / msg::Editor::W), (float) (d->userArea.getHeight() * 0.88 / msg::Editor::H));
        zoom = juce::jmax (0.5f, z);
        setSize ((int) std::lround (msg::Editor::W * zoom), (int) std::lround (msg::Editor::H * zoom));
        repaint();
    }
    void timerCallback() override
    {
        eq.refresh (&proc.eng());
        editor->tick();
        const int gen = proc.eng().autoGeneration();
        if (gen != lastGen) { lastGen = gen; proc.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withParameterInfoChanged (true)); }
        if (proc.latencyDirty)
        {
            proc.latencyDirty = false;
            proc.setLatencySamples (proc.eng().latencyNow());
        }
        repaint();
    }
    void saveCover (const msg::CoverInfo& ci)
    {
        if (coverState.load() == 1) return;
        if (coverThread.joinable()) coverThread.join();
        coverState.store (1);
        const juce::File dir = releaseFolder();
        coverThread = std::thread ([this, ci, dir] {
            msg::Surface s;
            s.resize (1000, 1000, 3.0f);
            msg::drawCover (s, ci);
            std::vector<uint8_t> rgb ((size_t) s.W * s.H * 3);
            for (size_t i = 0; i < (size_t) s.W * s.H; ++i)
            { const uint32_t v = s.px[i]; rgb[i * 3] = (uint8_t) (v >> 16); rgb[i * 3 + 1] = (uint8_t) (v >> 8); rgb[i * 3 + 2] = (uint8_t) v; }
            juce::String base = ci.title.empty() ? juce::String ("Cover") : juce::String::fromUTF8 (ci.title.c_str());
            base = juce::File::createLegalFileName (base) + " cover " + juce::String (stamp());
            auto sink = [] (void* ctx, void* data, int size) { ((std::string*) ctx)->append ((const char*) data, (size_t) size); };
            std::string png, jpg;
            stbi_write_png_compression_level = 6;
            const auto pf = dir.getChildFile (base + ".png"), jf = dir.getChildFile (base + ".jpg");
            const bool a = stbi_write_png_to_func (sink, &png, s.W, s.H, 3, rgb.data(), s.W * 3) && pf.replaceWithData (png.data(), png.size());
            const bool b = stbi_write_jpg_to_func (sink, &jpg, s.W, s.H, 3, rgb.data(), 92) && jf.replaceWithData (jpg.data(), jpg.size());
            { std::lock_guard<std::mutex> lk (coverMutex); coverFile = jf.getFullPathName().toStdString(); }
            coverState.store (a && b ? 2 : 3);
        });
    }

    MsProcessor& proc;
    std::unique_ptr<msg::Editor> editor;
    msg::Surface surf;
    juce::Image img;
    EqCache eq;
    float zoom = 1.0f;
    int lastGen = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    std::thread coverThread;
    std::atomic<int> coverState { 0 };
    std::mutex coverMutex;
    std::string coverFile;
};

juce::AudioProcessorEditor* MsProcessor::createEditor() { return new MsEditor (*this); }

} // namespace

juce::AudioProcessor* makeMasterSession() { return new MsProcessor(); }

} // namespace roomtone
