// Master Session - VST3 editor (platform independent part).
//
// Same six pages as the MPC version, in mastering order: ANALYZE, EQ, TONE, DYNAMICS, COLOR, FINISH.
// Displays: interactive 6-band EQ graph over the live spectrum (drag a node = frequency + gain, wheel = Q,
// double-click = reset; HP / LP nodes drag frequency, wheel = slope), glue compressor transfer curve with the
// live level dot and a scrollable threshold, gain-reduction histories, multiband crossover display with
// draggable split points and per-band reduction, spectrum, meters and readouts.
// Mouse-over shows a short description of anything under the pointer in the help line (Tips switch).
// A 1.8 s animated loading page shows the first time the window opens.
#pragma once

#include "ms_render.h"
#include "ms_descriptions.h"
#include "ms_cover.h"
#include "ms_words.h"
#include <functional>
#include <chrono>

namespace msg {

// ---- colours ------------------------------------------------------------------------------------------
static const Col kBg(0xff0a0f1c), kPanel(0xff121a2c), kPanel2(0xff18223a), kEdge(0xff2a3756), kRule(0xff2c3a5c);
// "Midnight Cyan": deep navy panels, electric-cyan accent, white values, cool light-grey labels, violet spectrum
static const Col kText(0xffffffff), kDim(0xffc9d6ea), kFaint(0xff8a9bb8), kGold(0xff2ee6ff), kGoldHi(0xffa8f4ff);
static const Col kGreen(0xff56c878), kRed(0xffe85440), kBlue(0xff8f7bff);
static const Col kBand[6] = {Col(0xffff6b6b), Col(0xffffc640), Col(0xffb7d35a), Col(0xffff8fd0), Col(0xff5a9ae8), Col(0xffb47ae8)};

// What the editor needs from the plugin (implemented by the VST3 wrapper; a fake in the offscreen tests).
struct Host
{
    std::function<int()> numParams;
    std::function<double(int)> getNorm;
    std::function<float(int)> getPlain;                // engine plain value
    std::function<double(int, double)> toNorm;         // plain -> normalised
    std::function<double(int, double)> toPlain;
    std::function<std::string(int, double)> text;      // display text for a normalised value (with unit)
    std::function<std::string(int)> name;
    std::function<int(int)> numChoices;                // 0 for continuous
    std::function<std::string(int, int)> choice;
    std::function<double(int)> defaultNorm;
    std::function<void(int)> begin;
    std::function<void(int, double)> perform;
    std::function<void(int)> end;
    std::function<const float*()> hiSpectrum;          // 256 points, 20 Hz .. 20 kHz
    std::function<float()> glueIn;                     // glue detector level, dB
    std::function<double(int, double)> eqMagDb;        // (channel bit, Hz) -> current EQ response, dB
    std::function<double(int, double)> bandMagDb;      // (band 0..5, Hz) -> one band's response, dB
    std::function<int()> numPrograms;
    std::function<std::string(int)> programName;
    std::function<int()> currentProgram;
    std::function<void(int)> setProgram;
    std::function<float()> getZoom;                    // window size (1 = 1160 x 760)
    std::function<void(float)> setZoom;
    // ---- 1.3 ----
    std::function<std::string()> autoSummary;
    std::function<int(int)> refState;                  // 0 empty 1 loading 2 ready 3 error
    std::function<std::string(int)> refName, refLine;  // name, one-line stats (or the error)
    std::function<bool(int, float*)> refHi;            // 256-point curve of a slot (untilted)
    std::function<std::string(int, int)> refStat;      // slot, row (0 LUFS 1 PLR 2 LRA 3 TP 4 BPM 5 Key)
    std::function<void(int)> refBrowse, refClear;
    std::function<void(const std::vector<std::string>&, int)> refLoadFiles;
    std::function<std::vector<std::string>()> userPresets;
    std::function<void(const std::string&)> loadPreset;
    std::function<void()> savePresetAs, openPresetFolder;
    std::function<int()> recStatus;
    std::function<double()> recSeconds;
    std::function<void()> recStart, recStop, openRecordings;
    std::function<std::string()> recFile, recError;
    std::function<void(const std::string&)> openUrl, copyText;
    std::function<bool(double*, double&)> songBands;   // 31 bands (4.5 dB/oct tilt) and brightness of the song
    std::function<void(const CoverInfo&)> saveCover;
    std::function<int()> coverState;                   // 0 idle 1 saving 2 saved 3 error
    std::function<std::string()> coverFile;
};

enum Kind { BUTTON, DRAGBOX, AUTOBTN, REFROW, REFGRAPH, REFTABLE, PROGBTN, TEXTDYN, COVERVIEW, RECBTN, ABSEG, ZOOM, KNOB, SKNOB, TOGGLE, SEG, COMBO, FADER, PAGETAB, LOCALTAB, VALUE, READOUT, METER_LVL, METER_GR, METER_GRH, CORR,
            EQGRAPH, GLUECURVE, HISTORY, MBGRAPH, SPECGRAPH, PANEL, TEXT, PROGRAM };

struct Widget
{
    Kind k; float x, y, w, h; int p = -1;   // parameter
    int page = -1;                          // -1 = every page
    int sel = -1, selVal = 0;               // visible only while local selector `sel` == selVal
    std::string label; Col col = kGold; int extra = 0; int p2 = -1;
    bool bipolar = false;
    std::function<void()> action;            // BUTTON
    std::function<std::string()> dyn;        // TEXTDYN / BUTTON label
    std::string tip, prefix;                 // mouse-over text; COMBO prefix
    float size = 12;                         // TEXTDYN font size
    bool bold = false;
};

class Editor
{
public:
    static constexpr int W = 1160, H = 760;
    explicit Editor(Host h) : host(std::move(h))
    {
        for (int i = 0; i < host.numParams(); ++i) idx[host.name(i)] = i;
        build();
        start = clock::now();
    }

    // ---- drawing --------------------------------------------------------------------------------------
    void draw(Surface& g)
    {
        g.textScale = 1.22f;     // all interface text ~22% larger than the layout's nominal sizes
        g.resetClip();
        g.fillRect(0, 0, W, H, kBg);
        // header
        g.vGradient(0, 0, W, 56, Col(0xff101829), kBg);
        g.text("MASTER", 20, 28, 24, kText, Font::Bold);
        g.text("SESSION", 20 + g.textWidth("MASTER ", 24, Font::Bold), 28, 24, kGold, Font::Light);
        hover_ = hoverText();
        g.fillRound(10, 96, W - 20, 28, 5, Col(0xff0f1729));      // tip bar background, under its switches
        for (auto& w : widgets) if (visible(w)) drawWidget(g, w);
        drawHelp(g);
        if (popup.open) drawPopup(g);
        if (splashAlpha() > 0) drawSplash(g);
    }

    // ---- input ----------------------------------------------------------------------------------------
    void mouseDown(float x, float y, bool dbl, bool shift, bool right)
    {
        (void)right;
        if (splashAlpha() > 0) { splashSkip = true; return; }
        if (popup.open) { popupClick(x, y); return; }
        Widget* w = hit(x, y);
        if (!w) return;
        drag = {}; drag.w = w; drag.x0 = x; drag.y0 = y; drag.shift = shift;
        switch (w->k)
        {
            case KNOB: case SKNOB: case FADER:
                if (dbl) { edit(w->p, host.defaultNorm(w->p)); drag.w = nullptr; return; }
                drag.v0 = host.getNorm(w->p); host.begin(w->p); drag.active = true; break;
            case TOGGLE: edit(w->p, host.getNorm(w->p) >= 0.5 ? 0.0 : 1.0); drag.w = nullptr; break;
            case SEG: {
                const int n = std::max(2, host.numChoices(w->p) ? host.numChoices(w->p) : 2);
                const int i = std::min(n - 1, (int)((x - w->x) / (w->w / n)));
                edit(w->p, (double)i / (n - 1)); drag.w = nullptr; break; }
            case COMBO: case PROGRAM: case ZOOM: openPopup(*w); drag.w = nullptr; break;
            case BUTTON: if (w->action) w->action(); drag.w = nullptr; break;
            case PROGBTN: host.setProgram(w->extra); presetLabel_ = host.programName(w->extra); drag.w = nullptr; break;
            case AUTOBTN: { const int a = P("Auto Master"); edit(a, host.getNorm(a) >= 0.5 ? 0.0 : 1.0); drag.w = nullptr; break; }
            case RECBTN: { const int st = host.recStatus ? host.recStatus() : 0;
                           if (st == 1 || st == 2) { if (host.recStop) host.recStop(); } else if (host.recStart) host.recStart();
                           drag.w = nullptr; break; }
            case ABSEG: edit(w->p, x < w->x + w->w / 2 ? 0.0 : 1.0); drag.w = nullptr; break;
            case REFROW: refRowClick(*w, x); drag.w = nullptr; break;
            case DRAGBOX:
                if (dbl) { edit(w->p, host.defaultNorm(w->p)); drag.w = nullptr; return; }
                drag.v0 = host.getNorm(w->p); host.begin(w->p); drag.active = true; break;
            case PAGETAB: page = w->extra; popup.open = false; drag.w = nullptr; break;
            case LOCALTAB: locals[w->sel] = w->selVal; drag.w = nullptr; break;
            case EQGRAPH: eqMouseDown(*w, x, y, dbl); break;
            case GLUECURVE: { const int t = idx["Glue Thresh"]; if (dbl) { edit(t, host.defaultNorm(t)); drag.w = nullptr; break; }
                              drag.v0 = host.getNorm(t); host.begin(t); drag.active = true; drag.p = t; break; }
            case MBGRAPH: mbMouseDown(*w, x); break;
            default: drag.w = nullptr; break;
        }
    }
    void mouseDrag(float x, float y)
    {
        mx = x; my = y;
        if (!drag.w || !drag.active) return;
        Widget& w = *drag.w;
        const float fine = drag.shift ? 0.1f : 1.0f;
        switch (w.k)
        {
            case KNOB: case SKNOB: case DRAGBOX: perform(w.p, drag.v0 + (drag.y0 - y) / 220.0f * fine); break;
            case FADER: perform(w.p, drag.v0 + (x - drag.x0) / w.w * fine); break;
            case EQGRAPH: eqDrag(w, x, y); break;
            case GLUECURVE: {   // horizontal drag moves the threshold along the input axis (-60..0 dB)
                const int t = drag.p; const double plain = host.toPlain(t, drag.v0) + (x - drag.x0) / w.w * 60.0 * fine;
                perform(t, host.toNorm(t, plain)); break; }
            case MBGRAPH: { const double f = xToHz(w, x); perform(drag.p, host.toNorm(drag.p, f)); break; }
            default: break;
        }
    }
    void mouseUp()
    {
        if (drag.w && drag.active)
        {
            if (drag.p >= 0) host.end(drag.p);
            if (drag.p2 >= 0) host.end(drag.p2);
            if (drag.p < 0 && drag.w->p >= 0) host.end(drag.w->p);
        }
        drag = {}; dragBand = -1;
    }
    void mouseMove(float x, float y) { mx = x; my = y; }
    void mouseLeave() { mx = my = -1; }
    void wheel(float x, float y, float dy)
    {
        if (popup.open) return;
        Widget* w = hit(x, y);
        if (!w) return;
        const float st = dy > 0 ? 1.0f : -1.0f;
        if (w->k == EQGRAPH) { eqWheel(*w, x, y, st); return; }
        if (w->p < 0) return;
        const int n = host.numChoices(w->p);
        double v = host.getNorm(w->p);
        v += n > 1 ? st / (n - 1) : st * 0.02;
        if (w->k == KNOB || w->k == SKNOB || w->k == FADER || w->k == COMBO || w->k == SEG || w->k == DRAGBOX) { host.begin(w->p); perform(w->p, v); host.end(w->p); }
    }
    // called ~30 times a second
    void tick()
    {
        ++frame;
        // gain-reduction histories (5 s)
        for (auto& h : hist) { h.second[histPos % kHist] = host.getPlain(h.first); }
        ++histPos;
    }
    bool wantsAnimation() const { return true; }

    int page = 6;                 // opens on AUTO
    bool showSplash = true;
    float zoomForTest() const { return host.getZoom ? host.getZoom() : 1.f; }

private:
    using clock = std::chrono::steady_clock;
    static constexpr int kHist = 150;

    // ---- layout ---------------------------------------------------------------------------------------
    int P(const char* n) { auto it = idx.find(n); return it == idx.end() ? -1 : it->second; }
    Widget& add(Kind k, float x, float y, float w, float h, const char* param, int pg, const char* label = "")
    {
        Widget wd; wd.k = k; wd.x = x; wd.y = y; wd.w = w; wd.h = h; wd.p = param ? P(param) : -1; wd.page = pg; wd.label = label ? label : "";
        widgets.push_back(wd); return widgets.back();
    }
    void panel(float x, float y, float w, float h, const char* title, int pg) { add(PANEL, x, y, w, h, nullptr, pg, title); }
    Widget& knob(const char* p, float x, float y, int pg, const char* label, bool bip = false)
    { Widget& w = add(KNOB, x, y, 76, 96, p, pg, label); w.bipolar = bip; return w; }
    Widget& sknob(const char* p, float x, float y, int pg, const char* label, bool bip = false)
    { Widget& w = add(SKNOB, x, y, 50, 72, p, pg, label); w.bipolar = bip; return w; }
    void readout(const char* p, float x, float y, float w, int pg, float size = 20) { Widget& r = add(READOUT, x, y, w, 44, p, pg); r.extra = (int)size; }

    void build()
    {
        // header: the nine pages in working order (page ids: 0-5 the original six, 6 AUTO, 7 REF, 8 RELEASE)
        const int order[9] = {6, 0, 7, 1, 2, 3, 4, 5, 8};
        const char* pnames[9] = {"ANALYZE", "EQ", "TONE", "DYNAMICS", "COLOR", "FINISH", "AUTO", "REF", "RELEASE"};
        for (int i = 0; i < 9; ++i)
        {
            Widget& t = add(PAGETAB, 200 + i * 105, 12, 101, 32, nullptr, -1, pnames[order[i]]);
            t.extra = order[i]; t.selVal = i + 1;
        }
        // toolbar
        {
            Widget& pm = add(BUTTON, 10, 58, 290, 30, nullptr, -1, "");
            pm.extra = 1;                                           // drawn as a menu
            pm.dyn = [this] { return "PRESET: " + presetLabel_; };
            pm.action = [this] { openPresetMenu(); };
            pm.tip = "Presets: 22 full-chain genre masters, plus every preset you saved. Your own settings are never lost until you load one.";
            Widget& sv = add(BUTTON, 306, 58, 96, 30, nullptr, -1, "SAVE AS...");
            sv.action = [this] { if (host.savePresetAs) host.savePresetAs(); };
            sv.tip = "Save the current settings as your own preset (name it in the dialog).";
            Widget& dl = add(COMBO, 410, 58, 200, 30, "Delivery", -1, "");
            dl.prefix = "FINISH: ";
            add(ABSEG, 620, 58, 220, 30, "Ref Listen", -1, "").tip =
                "A/B: hear your master or the reference track (load one on the REF page). The meters always read the master.";
            Widget& in = add(DRAGBOX, 850, 58, 145, 30, "Input", -1, "IN"); in.bipolar = true;
            add(DRAGBOX, 1003, 58, 147, 30, "Output", -1, "OUT");
        }
        add(TOGGLE, 1086, 99, 52, 22, "Tips", -1, "TIPS").extra = 1;
        add(ZOOM, 930, 98, 96, 24, nullptr, -1, "SIZE");

        // meter strip (all pages)
        const float SX = 1012, TOPY = 132;
        panel(SX, TOPY, 138, 614, "METERS", -1);
        const char* ro[4] = {"LUFS S", "LUFS I", "TP Max", "To Target"};
        for (int i = 0; i < 4; ++i) readout(ro[i], SX + 12, TOPY + 30 + i * 52, 118, -1, 18);
        add(METER_LVL, SX + 14, TOPY + 250, 16, 330, "Out L", -1, "L").p2 = P("Out L RMS");
        add(METER_LVL, SX + 36, TOPY + 250, 16, 330, "Out R", -1, "R").p2 = P("Out R RMS");
        add(METER_GR, SX + 98, TOPY + 250, 16, 330, "Lim GR", -1, "GR");

        const float X0 = 10, CW = 994;
        // ---- 0 ANALYZE --------------------------------------------------------------------------------
        panel(X0, TOPY, 640, 614, "SPECTRUM", 0);
        add(SEG, X0 + 12, TOPY + 54, 210, 26, "Ana Speed", 0, "SPEED");
        add(SEG, X0 + 240, TOPY + 54, 260, 26, "Ana Tilt", 0, "TILT");
        add(SPECGRAPH, X0 + 12, TOPY + 96, 616, 504, nullptr, 0);
        panel(X0 + 650, TOPY, CW - 650, 614, "LISTENING", 0);
        const float RX = X0 + 664;
        add(SEG, RX, TOPY + 52, 320, 28, "Compare", 0, "COMPARE");
        add(SEG, RX, TOPY + 112, 320, 28, "Monitor", 0, "MONITOR");
        add(COMBO, RX, TOPY + 172, 150, 28, "Target", 0, "TARGET");
        add(TOGGLE, RX + 200, TOPY + 172, 52, 24, "Meter Reset", 0, "RESET");
        add(SEG, RX, TOPY + 232, 200, 28, "Quality", 0, "QUALITY");
        const char* r2[6] = {"LUFS M", "LRA", "PLR", "PSR", "Correlation", "TP Max"};
        for (int i = 0; i < 6; ++i) readout(r2[i], RX + (i % 2) * 160, TOPY + 300 + (i / 2) * 62, 150, 0, 22);
        add(CORR, RX, TOPY + 500, 310, 16, "Correlation", 0, "CORRELATION");

        // ---- 1 EQ -------------------------------------------------------------------------------------
        panel(X0, TOPY, CW, 614, "EQUALIZER", 1);
        add(TOGGLE, X0 + 150, TOPY + 6, 44, 20, "EQ", 1, "").extra = 2;
        add(SEG, X0 + 210, TOPY + 4, 170, 24, "EQ Phase", 1, "");
        add(COMBO, X0 + CW - 200, TOPY + 4, 188, 24, "EQ Preset", 1, "");
        add(EQGRAPH, X0 + 12, TOPY + 34, CW - 24, 380, nullptr, 1);
        for (int b = 0; b < 6; ++b)
        {
            const float bx = X0 + 12 + b * 162, by = TOPY + 424;
            char f[16], gn[16], q[16], ms[16];
            std::snprintf(f, sizeof f, "B%d Freq", b + 1); std::snprintf(gn, sizeof gn, "B%d Gain", b + 1);
            std::snprintf(q, sizeof q, "B%d Q", b + 1); std::snprintf(ms, sizeof ms, "B%d M/S", b + 1);
            Widget& t = add(TEXT, bx, by, 150, 18, nullptr, 1); t.label = "BAND " + std::to_string(b + 1); t.col = kBand[b]; t.extra = 1;
            sknob(strdupKeep(f), bx, by + 22, 1, "FREQ").col = kBand[b];
            sknob(strdupKeep(gn), bx + 50, by + 22, 1, "GAIN", true).col = kBand[b];
            sknob(strdupKeep(q), bx + 100, by + 22, 1, "Q").col = kBand[b];
            add(SEG, bx, by + 104, 150, 22, strdupKeep(ms), 1, "");
        }
        add(TEXT, X0 + 12, TOPY + 590, 900, 16, nullptr, 1).label =
            "Drag a point: frequency + gain.  Wheel: width (Q).  Double-click: reset.  HP / LP points: drag, wheel = slope.";

        // ---- 2 TONE -----------------------------------------------------------------------------------
        panel(X0, TOPY, 420, 376, "FILTERS", 2);
        add(COMBO, X0 + 16, TOPY + 52, 120, 28, "HP Slope", 2, "HIGH-PASS");
        knob("HP Freq", X0 + 150, TOPY + 34, 2, "FREQ");
        add(SEG, X0 + 16, TOPY + 150, 220, 26, "HP M/S", 2, "CHANNEL");
        add(COMBO, X0 + 16, TOPY + 232, 120, 28, "LP Slope", 2, "LOW-PASS");
        knob("LP Freq", X0 + 150, TOPY + 214, 2, "FREQ");
        add(SEG, X0 + 16, TOPY + 330, 220, 26, "LP M/S", 2, "CHANNEL");
        panel(X0 + 430, TOPY, CW - 430, 376, "TONAL BALANCE", 2);
        panel(X0, TOPY + 386, CW, 228, "RESULT", 2);
        add(COMBO, X0 + CW - 200, TOPY + 4, 188, 24, "Tone Preset", 2, "");
        const float TX = X0 + 450;
        knob("Bass", TX, TOPY + 34, 2, "BASS", true); knob("Bass Freq", TX, TOPY + 140, 2, "BASS FREQ");
        knob("Tilt", TX + 130, TOPY + 34, 2, "TILT", true); knob("Tilt Pivot", TX + 130, TOPY + 140, 2, "PIVOT");
        knob("Air", TX + 260, TOPY + 34, 2, "AIR", true); knob("Air Freq", TX + 260, TOPY + 140, 2, "AIR FREQ");
        add(SEG, TX + 390, TOPY + 60, 150, 26, "Tonal M/S", 2, "CHANNEL");
        Widget& mini = add(EQGRAPH, X0 + 12, TOPY + 422, CW - 24, 180, nullptr, 2); mini.extra = 1;   // view only
        // ---- 3 DYNAMICS -------------------------------------------------------------------------------
        panel(X0, TOPY, 488, 614, "GLUE COMPRESSOR", 3);
        add(COMBO, X0 + 290, TOPY + 4, 188, 24, "Glue Preset", 3, "");
        add(TOGGLE, X0 + 16, TOPY + 52, 52, 24, "Glue", 3, "GLUE");
        knob("Glue Thresh", X0 + 90, TOPY + 34, 3, "THRESH"); knob("Glue Makeup", X0 + 180, TOPY + 34, 3, "MAKEUP");
        Widget& gm = add(FADER, X0 + 280, TOPY + 66, 190, 22, "Glue Mix", 3, "MIX"); (void)gm;
        add(COMBO, X0 + 16, TOPY + 158, 104, 26, "Glue Ratio", 3, "RATIO");
        add(COMBO, X0 + 132, TOPY + 158, 104, 26, "Glue Attack", 3, "ATTACK");
        add(COMBO, X0 + 248, TOPY + 158, 104, 26, "Glue Rel", 3, "RELEASE");
        add(COMBO, X0 + 364, TOPY + 158, 104, 26, "Glue SC HPF", 3, "SC HPF");
        add(GLUECURVE, X0 + 16, TOPY + 210, 200, 200, nullptr, 3);
        { Widget& h = add(HISTORY, X0 + 232, TOPY + 210, 240, 200, "Glue GR", 3, "GAIN REDUCTION"); hist[h.p].assign(kHist, 0.f); }
        add(TEXT, X0 + 16, TOPY + 430, 460, 16, nullptr, 3).label = "Drag the curve left/right to move the threshold.";
        add(METER_GRH, X0 + 16, TOPY + 470, 456, 14, "Glue GR", 3, "GLUE GR");

        const float MX = X0 + 498, MW = CW - 498;
        panel(MX, TOPY, MW, 614, "MULTIBAND", 3);
        add(COMBO, MX + MW - 200, TOPY + 4, 188, 24, "MB Preset", 3, "");
        add(TOGGLE, MX + 16, TOPY + 52, 52, 24, "Multiband", 3, "MULTIBAND");
        add(MBGRAPH, MX + 16, TOPY + 92, MW - 32, 200, nullptr, 3);
        const char* bnames[4] = {"LOW", "LO-MID", "HI-MID", "HIGH"};
        const char* bp[4] = {"Low", "LM", "HM", "High"};
        for (int b = 0; b < 4; ++b) { Widget& t = add(LOCALTAB, MX + 16 + b * 92, TOPY + 304, 88, 26, nullptr, 3, bnames[b]); t.sel = 0; t.selVal = b; }
        for (int b = 0; b < 4; ++b)
        {
            char th[24], ra[24], ga[24];
            std::snprintf(th, sizeof th, "%s Thresh", bp[b]); std::snprintf(ra, sizeof ra, "%s Ratio", bp[b]); std::snprintf(ga, sizeof ga, "%s Gain", bp[b]);
            Widget& a = knob(strdupKeep(th), MX + 16, TOPY + 344, 3, "THRESH"); a.sel = 0; a.selVal = b;
            Widget& c = knob(strdupKeep(ra), MX + 106, TOPY + 344, 3, "RATIO"); c.sel = 0; c.selVal = b;
            Widget& d = knob(strdupKeep(ga), MX + 196, TOPY + 344, 3, "GAIN", true); d.sel = 0; d.selVal = b;
        }
        knob("MB Attack", MX + 300, TOPY + 344, 3, "ATTACK"); knob("MB Release", MX + 390, TOPY + 344, 3, "RELEASE");
        for (int b = 0; b < 4; ++b)
        {
            const char* gr[4] = {"Low GR", "LM GR", "HM GR", "High GR"};
            add(METER_GRH, MX + 16, TOPY + 470 + b * 34, MW - 32, 12, gr[b], 3, bnames[b]);
        }

        // ---- 4 COLOR ----------------------------------------------------------------------------------
        const float CWID = 600;
        panel(X0, TOPY, CWID, 614, "COLOR", 4);
        add(COMBO, X0 + CWID - 200, TOPY + 4, 188, 24, "Color Preset", 4, "");
        struct Sec { const char* title; const char* on; const char* mode; const char* k1; const char* k2; const char* k3; };
        const Sec secs[4] = {{"ANALOG", "Analog", "Model", "An Drive", "An Color", nullptr},
                             {"SATURATION", "Saturate", "Sat Type", "Sat Drive", nullptr, "Sat Mix"},
                             {"EXCITER", nullptr, "Exc Color", "Excite", "Excite Freq", nullptr},
                             {"CLIPPER", "Clipper", "Clip Mode", "Clip Drive", "Clip Ceil", nullptr}};
        for (int i = 0; i < 4; ++i)
        {
            const float sx = X0 + 12 + (i % 2) * 292, sy = TOPY + 36 + (i / 2) * 290;
            Widget& t = add(TEXT, sx, sy, 270, 18, nullptr, 4); t.label = secs[i].title; t.col = kGoldHi; t.extra = 1;
            if (secs[i].on) add(TOGGLE, sx + 220, sy, 52, 22, secs[i].on, 4, "");
            add(SEG, sx, sy + 36, 270, 26, secs[i].mode, 4, "");
            knob(secs[i].k1, sx, sy + 84, 4, nullptr);
            if (secs[i].k2) knob(secs[i].k2, sx + 96, sy + 84, 4, nullptr);
            if (secs[i].k3) add(FADER, sx + 100, sy + 130, 170, 22, secs[i].k3, 4, "MIX");
        }
        const float IX = X0 + CWID + 10, IW = CW - CWID - 10;
        panel(IX, TOPY, IW, 614, "STEREO IMAGE", 4);
        add(COMBO, IX + IW - 200, TOPY + 4, 188, 24, "Img Preset", 4, "");
        add(TOGGLE, IX + 16, TOPY + 52, 52, 24, "Imager", 4, "IMAGER");
        add(TOGGLE, IX + 110, TOPY + 52, 52, 24, "Phase Safe", 4, "PHASE SAFE");
        add(COMBO, IX + 230, TOPY + 52, 130, 26, "Mono Bass", 4, "MONO BASS");
        knob("Width Low", IX + 16, TOPY + 110, 4, "LOW"); knob("Width Mid", IX + 136, TOPY + 110, 4, "MID");
        knob("Width High", IX + 256, TOPY + 110, 4, "HIGH");
        knob("Img X1", IX + 76, TOPY + 220, 4, "X LOW"); knob("Img X2", IX + 196, TOPY + 220, 4, "X HIGH");
        add(CORR, IX + 16, TOPY + 380, IW - 32, 18, "Correlation", 4, "CORRELATION");
        readout("Correlation", IX + 16, TOPY + 420, 200, 4, 28);

        // ---- 5 FINISH ---------------------------------------------------------------------------------
        panel(X0, TOPY, 600, 614, "TRUE-PEAK LIMITER", 5);
        add(COMBO, X0 + 400, TOPY + 4, 188, 24, "Lim Preset", 5, "");
        add(TOGGLE, X0 + 16, TOPY + 52, 52, 24, "Limiter", 5, "LIMITER");
        knob("Lim Gain", X0 + 100, TOPY + 34, 5, "GAIN"); knob("Ceiling", X0 + 190, TOPY + 34, 5, "CEILING");
        knob("Lim Release", X0 + 280, TOPY + 34, 5, "RELEASE"); knob("Lim Link", X0 + 370, TOPY + 34, 5, "LINK");
        add(TOGGLE, X0 + 480, TOPY + 52, 52, 24, "True Peak", 5, "TRUE PEAK");
        add(SEG, X0 + 16, TOPY + 160, 400, 28, "Lim Style", 5, "ALGORITHM");
        { Widget& h = add(HISTORY, X0 + 16, TOPY + 220, 568, 250, "Lim GR", 5, "LIMITER GAIN REDUCTION"); hist[h.p].assign(kHist, 0.f); }
        add(METER_GRH, X0 + 16, TOPY + 500, 568, 14, "Lim GR", 5, "LIMITER");
        add(METER_GRH, X0 + 16, TOPY + 540, 568, 14, "Clip GR", 5, "CLIPPER");
        panel(X0 + 610, TOPY, CW - 610, 614, "FINAL CHECK", 5);
        const char* fc[6] = {"LUFS I", "To Target", "TP Max", "LRA", "PLR", "PSR"};
        for (int i = 0; i < 6; ++i) readout(fc[i], X0 + 630 + (i % 2) * 180, TOPY + 44 + (i / 2) * 76, 170, 5, 26);
        add(TEXT, X0 + 630, TOPY + 290, 340, 16, nullptr, 5).label = "Aim for your target with a few dB of PLR left.";
        add(COMBO, X0 + 630, TOPY + 340, 150, 28, "Target", 5, "TARGET");
        add(SEG, X0 + 630, TOPY + 400, 340, 28, "Compare", 5, "COMPARE");
        buildAutoRefRelease(X0, CW, TOPY);
    }
    // parameter names built with snprintf need stable storage only for the lookup; P() copies into the widget
    const char* strdupKeep(const char* s) { names.emplace_back(s); return names.back().c_str(); }

    bool visible(const Widget& w) const
    {
        if (w.page >= 0 && w.page != page) return false;
        if (w.sel >= 0 && locals[w.sel] != w.selVal) return false;
        return true;
    }
    Widget* hit(float x, float y)
    {
        for (auto it = widgets.rbegin(); it != widgets.rend(); ++it)
        {
            Widget& w = *it;
            if (!visible(w) || w.k == PANEL || w.k == TEXT) continue;
            if (x >= w.x && x < w.x + w.w && y >= w.y && y < w.y + w.h) return &w;
        }
        return nullptr;
    }
    void edit(int p, double v) { if (p < 0) return; host.begin(p); perform(p, v); host.end(p); }
    void perform(int p, double v) { if (p >= 0) host.perform(p, std::min(1.0, std::max(0.0, v))); }

    // ---- widgets ----------------------------------------------------------------------------------------
    void caption(Surface& g, const Widget& w, float cx, float y, Align a = Center)
    {
        std::string t = w.label.empty() && w.p >= 0 ? host.name(w.p) : w.label;
        for (auto& ch : t) ch = (char)std::toupper((unsigned char)ch);
        g.text(t, cx, y, 11, kDim, Font::SemiBold, a);
    }
    void drawKnob(Surface& g, const Widget& w, bool small)
    {
        const bool hdr = w.extra == 1;            // header knobs: compact, caption on top, value below
        const float r = hdr ? 12.f : small ? 15.f : 24.f, cx = w.x + w.w / 2, cy = w.y + (hdr ? 24.f : small ? 32.f : 44.f);
        if (!hdr) caption(g, w, cx, w.y + 8);
        const double v = host.getNorm(w.p);
        const float a0 = -2.36f, a1 = 2.36f, av = a0 + (a1 - a0) * (float)v;
        g.arc(cx, cy, r, small ? 3.f : 4.f, a0, a1, kEdge);
        if (w.bipolar) g.arc(cx, cy, r, small ? 3.f : 4.f, std::min(0.f, av), std::max(0.f, av), w.col);
        else g.arc(cx, cy, r, small ? 3.f : 4.f, a0, av, w.col);
        g.fillCircle(cx, cy, r - (small ? 5.f : 7.f), Col(0xff202c48));
        g.ring(cx, cy, r - (small ? 5.f : 7.f), 1.0f, Col(0xff3a4a70));
        const float pr = r - (small ? 8.f : 11.f);
        g.line(cx + std::sin(av) * pr * 0.3f, cy - std::cos(av) * pr * 0.3f, cx + std::sin(av) * pr, cy - std::cos(av) * pr, 2.f, kText);
        const std::string val = host.text(w.p, v);
        if (hdr) { g.text(w.label, w.x + w.w / 2, w.y + 6, 9, kDim, Font::SemiBold, Center); g.text(val, cx, w.y + w.h - 3, 10, kText, Font::Regular, Center, w.w + 16); }
        else g.text(val, cx, cy + r + 11, small ? 11.f : 12.f, kText, Font::Regular, Center, w.w + 14);
    }
    void drawWidget(Surface& g, Widget& w)
    {
        switch (w.k)
        {
            case PANEL:
                g.fillRound(w.x, w.y, w.w, w.h, 6, kPanel);
                if (!w.label.empty()) { g.text(w.label, w.x + 12, w.y + 16, 12, kGold, Font::SemiBold); g.fillRect(w.x + 12, w.y + 29, w.w - 24, 1, kRule); }
                break;
            case TEXT: g.text(w.label, w.x, w.y + w.h / 2, 11, w.extra ? w.col : kDim, w.extra ? Font::SemiBold : Font::Regular); break;
            case KNOB: drawKnob(g, w, false); break;
            case SKNOB: drawKnob(g, w, true); break;
            case TOGGLE: {
                const bool on = host.getNorm(w.p) >= 0.5;
                if (w.extra == 1) g.text(w.label, w.x - 6, w.y + w.h / 2, 11, kDim, Font::SemiBold, Right);
                else if (!w.label.empty()) g.text(w.label, w.x, w.y - 10, 11, kDim, Font::SemiBold);
                g.fillRound(w.x, w.y, w.w, w.h, w.h / 2, on ? kGold : Col(0xff24314f));
                g.fillCircle(on ? w.x + w.w - w.h / 2 : w.x + w.h / 2, w.y + w.h / 2, w.h / 2 - 3, on ? Col(0xff03202b) : kDim);
                break; }
            case SEG: {
                const int n = std::max(2, host.numChoices(w.p));
                const int cur = (int)std::lround(host.getNorm(w.p) * (n - 1));
                if (!w.label.empty()) g.text(w.label, w.x, w.y - 10, 11, kDim, Font::SemiBold);
                g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff1d2944));
                const float sw = w.w / n;
                for (int i = 0; i < n; ++i)
                {
                    if (i == cur) g.fillRound(w.x + i * sw + 1, w.y + 1, sw - 2, w.h - 2, 3, kGold.alpha(0.9f));
                    g.text(host.choice(w.p, i), w.x + i * sw + sw / 2, w.y + w.h / 2, 11, i == cur ? Col(0xff03202b) : kText,
                           i == cur ? Font::SemiBold : Font::Regular, Center, sw - 4);
                }
                break; }
            case ZOOM: {
                char t[16]; std::snprintf(t, sizeof t, "SIZE %d%%", (int)std::lround((host.getZoom ? host.getZoom() : 1.f) * 100));
                g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff1d2944));
                g.strokeRound(w.x, w.y, w.w, w.h, 4, 1, kEdge);
                g.text(t, w.x + w.w / 2 - 6, w.y + w.h / 2, 11, kText, Font::SemiBold, Center, w.w - 18);
                const float ax = w.x + w.w - 10, ay = w.y + w.h / 2;
                g.line(ax - 3, ay - 2, ax, ay + 1, 1.5f, kDim); g.line(ax, ay + 1, ax + 3, ay - 2, 1.5f, kDim);
                break; }
            case COMBO: case PROGRAM: {
                if (!w.label.empty() && w.k == COMBO) g.text(w.label, w.x, w.y - 10, 11, kDim, Font::SemiBold);
                const bool isPreset = w.p >= 0 && host.name(w.p).find("Preset") != std::string::npos;
                g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff1d2944));
                g.strokeRound(w.x, w.y, w.w, w.h, 4, 1, isPreset ? kGold.alpha(0.5f) : kEdge);
                std::string v = w.k == PROGRAM ? host.programName(host.currentProgram()) : host.text(w.p, host.getNorm(w.p));
                if (isPreset) v = "PRESET: " + v;
                v = w.prefix + v;
                g.text(v, w.x + 8, w.y + w.h / 2, 11, kText, Font::Regular, Left, w.w - 26);
                const float ax = w.x + w.w - 13, ay = w.y + w.h / 2;
                g.line(ax - 4, ay - 2, ax, ay + 2, 1.5f, kDim); g.line(ax, ay + 2, ax + 4, ay - 2, 1.5f, kDim);
                break; }
            case FADER: {
                const double v = host.getNorm(w.p);
                g.text(w.label.empty() ? host.name(w.p) : w.label, w.x, w.y - 10, 11, kDim, Font::SemiBold);
                g.text(host.text(w.p, v), w.x + w.w, w.y - 10, 11, kText, Font::Regular, Right);
                g.fillRound(w.x, w.y + w.h / 2 - 3, w.w, 6, 3, Col(0xff24314f));
                g.fillRound(w.x, w.y + w.h / 2 - 3, (float)(w.w * v), 6, 3, kGold);
                g.fillCircle(w.x + (float)(w.w * v), w.y + w.h / 2, 7, kText);
                break; }
            case BUTTON: {
                const bool hv = mx >= w.x && mx < w.x + w.w && my >= w.y && my < w.y + w.h;
                const std::string t = w.dyn ? w.dyn() : w.label;
                g.fillRound(w.x, w.y, w.w, w.h, 4, hv ? Col(0xff24314f) : Col(0xff1d2944));
                g.strokeRound(w.x, w.y, w.w, w.h, 4, 1, w.extra == 1 ? kGold.alpha(0.6f) : (w.extra == 2 ? kGold : kEdge));
                if (w.extra == 1)
                {
                    g.text(t, w.x + 10, w.y + w.h / 2, 12, kText, Font::SemiBold, Left, w.w - 34);
                    const float ax = w.x + w.w - 14, ay = w.y + w.h / 2;
                    g.line(ax - 4, ay - 2, ax, ay + 2, 1.5f, kDim); g.line(ax, ay + 2, ax + 4, ay - 2, 1.5f, kDim);
                }
                else g.text(t, w.x + w.w / 2, w.y + w.h / 2, 11, w.extra == 2 ? kGold : kText, Font::SemiBold, Center, w.w - 8);
                break; }
            case DRAGBOX: {
                const double v = host.getNorm(w.p);
                g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff1d2944));
                const double z = w.bipolar ? 0.5 : 0.0;
                const float x0 = w.x + 2 + (float)(std::min(z, v) * (w.w - 4)), x1 = w.x + 2 + (float)(std::max(z, v) * (w.w - 4));
                g.fillRect(x0, w.y + w.h - 4, std::max(1.5f, x1 - x0), 2, kGold);
                g.text(w.label, w.x + 8, w.y + w.h / 2 - 1, 10, kDim, Font::SemiBold);
                g.text(host.text(w.p, v), w.x + w.w - 8, w.y + w.h / 2 - 1, 12, kText, Font::SemiBold, Right, w.w - 40);
                break; }
            case ABSEG: {
                const bool ref = host.getNorm(w.p) >= 0.5;
                g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff1d2944));
                const float hw = w.w / 2;
                g.fillRound(w.x + (ref ? hw : 0) + 1, w.y + 1, hw - 2, w.h - 2, 3, ref ? Col(0xffff8fd0) : kGold.alpha(0.9f));
                g.text("MASTER", w.x + hw / 2, w.y + w.h / 2, 11, ref ? kText : Col(0xff03202b), Font::SemiBold, Center);
                g.text("REFERENCE", w.x + hw * 1.5f, w.y + w.h / 2, 11, ref ? Col(0xff2a0a1e) : kText, Font::SemiBold, Center);
                break; }
            case PROGBTN: {
                const bool cur = host.currentProgram() == w.extra;
                const bool hv = mx >= w.x && mx < w.x + w.w && my >= w.y && my < w.y + w.h;
                g.fillRound(w.x, w.y, w.w, w.h, 3, cur ? kGold.alpha(0.85f) : hv ? Col(0xff24314f) : Col(0xff18223a));
                g.text(host.programName(w.extra), w.x + 8, w.y + w.h / 2, 11, cur ? Col(0xff03202b) : kText, Font::SemiBold, Left, w.w - 12);
                break; }
            case TEXTDYN: drawTextBlock(g, w.x, w.y, w.w, w.h, w.dyn ? w.dyn() : w.label, w.size, w.col == kGold ? kText : w.col, w.bold); break;
            case AUTOBTN: drawAutoButton(g, w); break;
            case RECBTN: drawRecButton(g, w); break;
            case REFROW: drawRefRow(g, w); break;
            case REFGRAPH: drawRefGraph(g, w); break;
            case REFTABLE: drawRefTable(g, w); break;
            case COVERVIEW: drawCoverView(g, w); break;
            case PAGETAB: {
                const bool on = page == w.extra;
                if (on) g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff10304a));
                g.text(w.label, w.x + w.w / 2, w.y + w.h / 2, 12, on ? kGold : kDim, Font::SemiBold, Center);
                if (on) g.fillRect(w.x + 8, w.y + w.h - 2, w.w - 16, 2, kGold);
                char n[4]; std::snprintf(n, sizeof n, "%d", w.selVal);
                g.text(n, w.x + 7, w.y + 8, 9, on ? kGold : kFaint, Font::Bold);
                break; }
            case LOCALTAB: {
                const bool on = locals[w.sel] == w.selVal;
                g.fillRound(w.x, w.y, w.w, w.h, 4, on ? kGold.alpha(0.9f) : Col(0xff1d2944));
                g.text(w.label, w.x + w.w / 2, w.y + w.h / 2, 11, on ? Col(0xff03202b) : kText, Font::SemiBold, Center);
                break; }
            case READOUT: {
                g.text(toUpper(host.name(w.p)), w.x, w.y + 8, 10, kDim, Font::SemiBold);
                g.text(host.text(w.p, host.getNorm(w.p)), w.x, w.y + 30, (float)w.extra, kText, Font::SemiBold, Left, w.w);
                break; }
            case METER_LVL: {
                drawVMeter(g, w, host.getPlain(w.p), w.p2 >= 0 ? host.getPlain(w.p2) : -100.f, -60, 6, false);
                g.text(w.label, w.x + w.w / 2, w.y + w.h + 10, 10, kDim, Font::SemiBold, Center); break; }
            case METER_GR: {
                drawVMeter(g, w, host.getPlain(w.p), -100, 0, 20, true);
                g.text(w.label, w.x + w.w / 2, w.y + w.h + 10, 10, kDim, Font::SemiBold, Center); break; }
            case METER_GRH: {
                const float v = std::min(1.f, std::max(0.f, host.getPlain(w.p) / 20.f));
                g.text(w.label, w.x, w.y - 8, 10, kDim, Font::SemiBold);
                g.text(host.text(w.p, host.getNorm(w.p)), w.x + w.w, w.y - 8, 10, kGold, Font::SemiBold, Right);
                g.fillRound(w.x, w.y, w.w, w.h, 3, Col(0xff1d2944));
                if (v > 0) g.fillRound(w.x, w.y, std::max(w.h, w.w * v), w.h, 3, kGold);
                break; }
            case CORR: {
                const float c = host.getPlain(w.p);
                g.text(w.label, w.x, w.y - 10, 11, kDim, Font::SemiBold);
                g.fillRound(w.x, w.y, w.w, w.h, 3, Col(0xff1d2944));
                const float cx = w.x + w.w / 2, px = cx + c * w.w / 2;
                g.fillRect(std::min(cx, px), w.y + 2, std::fabs(px - cx), w.h - 4, c < 0 ? kRed : kGreen);
                g.fillRect(cx - 0.5f, w.y - 3, 1, w.h + 6, kDim);
                g.text("-1", w.x, w.y + w.h + 10, 10, kFaint); g.text("+1", w.x + w.w, w.y + w.h + 10, 10, kFaint, Font::Regular, Right);
                break; }
            case SPECGRAPH: drawSpectrum(g, w); break;
            case EQGRAPH: drawEq(g, w); break;
            case GLUECURVE: drawGlue(g, w); break;
            case HISTORY: drawHistory(g, w); break;
            case MBGRAPH: drawMb(g, w); break;
            default: break;
        }
    }
    static std::string toUpper(std::string s) { for (auto& c : s) c = (char)std::toupper((unsigned char)c); return s; }

    void drawVMeter(Surface& g, const Widget& w, float pk, float rms, float lo, float hi, bool gr)
    {
        g.fillRound(w.x, w.y, w.w, w.h, 3, Col(0xff1a2540));
        if (gr)
        {
            const float t = std::min(1.f, std::max(0.f, pk / hi));
            if (t > 0) g.fillRound(w.x, w.y, w.w, w.h * t, 3, kGold);
            return;
        }
        auto ypos = [&](float db) { return w.y + w.h * (1 - (std::min(hi, std::max(lo, db)) - lo) / (hi - lo)); };
        const int segs = (int)(w.h / 4);
        const float yp = ypos(pk), yr = ypos(rms);
        for (int i = 0; i < segs; ++i)
        {
            const float sy = w.y + w.h - (i + 1) * 4.f;
            const float t = (float)i / segs;
            const Col c = t > 0.9f ? kRed : Col::mix(kGreen, Col(0xffffc640), std::min(1.f, t / 0.85f));
            if (sy >= yr) g.fillRect(w.x + 1, sy + 1, w.w - 2, 2.6f, c);
            else if (sy >= yp) g.fillRect(w.x + 1, sy + 1, w.w - 2, 2.6f, c.alpha(0.45f));
        }
    }

    // ---- graphs -----------------------------------------------------------------------------------------
    static float hzToX(const Widget& w, double hz) { return w.x + (float)(std::log(hz / 20.0) / std::log(1000.0)) * w.w; }
    static double xToHz(const Widget& w, float x) { return 20.0 * std::pow(1000.0, std::min(1.0, std::max(0.0, (double)(x - w.x) / w.w))); }
    void grid(Surface& g, const Widget& w, float dbRange, bool labels)
    {
        g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff0b1222));
        const double fl[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
        const char* fs[] = {"50", "100", "200", "500", "1k", "2k", "5k", "10k"};
        for (int i = 0; i < 8; ++i) { const float x = hzToX(w, fl[i]); g.fillRect(x, w.y, 1, w.h, Col(0xff1a2540)); if (labels) g.text(fs[i], x + 3, w.y + w.h - 8, 9, kFaint); }
        if (dbRange > 0)
            for (int d = -(int)dbRange + 6; d < (int)dbRange; d += 6)
            {
                const float y = w.y + w.h / 2 - d / dbRange * (w.h / 2);
                g.fillRect(w.x, y, w.w, 1, d == 0 ? Col(0xff34446a) : Col(0xff142036));
                if (labels && d != 0) { char t[8]; std::snprintf(t, sizeof t, "%+d", d); g.text(t, w.x + w.w - 4, y - 7, 9, kFaint, Font::Regular, Right); }
            }
    }
    void spectrumFill(Surface& g, const Widget& w, Col c, float lo = -90.f, float hi = 0.f)
    {
        const float* s = host.hiSpectrum();
        if (!s) return;
        std::vector<float> xs(256), ys(256);
        for (int i = 0; i < 256; ++i)
        {
            xs[i] = w.x + w.w * i / 255.f;
            const float t = (std::min(hi, std::max(lo, s[i])) - lo) / (hi - lo);
            ys[i] = w.y + w.h * (1 - t);
        }
        g.clip(w.x, w.y, w.w, w.h);
        g.fillToBaseline(xs, ys, w.y + w.h, c.alpha(0.16f));
        g.polyline(xs, ys, 1.0f, c.alpha(0.55f));
        g.resetClip();
    }
    void drawSpectrum(Surface& g, const Widget& w)
    {
        grid(g, w, 0, true);
        for (int d = 0; d >= -84; d -= 12)
        {
            const float y = w.y + w.h * (1 - (d + 90) / 90.f);
            g.fillRect(w.x, y, w.w, 1, Col(0xff142036));
            char t[8]; std::snprintf(t, sizeof t, "%d", d); g.text(t, w.x + w.w - 4, y + 7, 9, kFaint, Font::Regular, Right);
        }
        // 1/3-octave bars from the engine's band meters, the fine line from the high-resolution analyser
        const int s0 = P("Spec 20");
        for (int b = 0; b < 31 && s0 >= 0; ++b)
        {
            const double f = 1000.0 * std::pow(2.0, (b - 17) / 3.0);
            const float x0 = hzToX(w, f * std::pow(2.0, -1.0 / 6)), x1 = hzToX(w, f * std::pow(2.0, 1.0 / 6));
            const float t = std::min(1.f, std::max(0.f, (host.getPlain(s0 + b) + 90) / 90.f));
            g.fillRect(x0 + 1, w.y + w.h * (1 - t), std::max(1.f, x1 - x0 - 2), w.h * t, kBlue.alpha(0.22f));
        }
        spectrumFill(g, w, kGold);
    }

    // EQ graph ------------------------------------------------------------------------------------------
    struct Node { int band; double hz, db; int pf, pg, pq; };     // band 0..5, 6 = HP, 7 = LP
    std::vector<Node> nodes()
    {
        std::vector<Node> n;
        for (int b = 0; b < 6; ++b)
        {
            char f[16], gn[16], q[16];
            std::snprintf(f, sizeof f, "B%d Freq", b + 1); std::snprintf(gn, sizeof gn, "B%d Gain", b + 1); std::snprintf(q, sizeof q, "B%d Q", b + 1);
            n.push_back({b, host.getPlain(P(f)), host.getPlain(P(gn)), P(f), P(gn), P(q)});
        }
        n.push_back({6, host.getPlain(P("HP Freq")), 0, P("HP Freq"), -1, P("HP Slope")});
        n.push_back({7, host.getPlain(P("LP Freq")), 0, P("LP Freq"), -1, P("LP Slope")});
        return n;
    }
    static constexpr float kEqRange = 20.f;
    float dbToY(const Widget& w, double db) const { return w.y + w.h / 2 - (float)(db / kEqRange) * (w.h / 2); }
    double yToDb(const Widget& w, float y) const { return (w.y + w.h / 2 - y) / (w.h / 2) * kEqRange; }
    void nodePos(const Widget& w, const Node& n, float& x, float& y)
    {
        x = hzToX(w, n.hz);
        y = n.band < 6 ? dbToY(w, n.db) : dbToY(w, host.eqMagDb(1, n.hz));
    }
    void drawEq(Surface& g, const Widget& w)
    {
        grid(g, w, kEqRange, true);
        spectrumFill(g, w, kBlue, -84.f, 6.f);
        const int N = 320;
        std::vector<float> xs(N), ym(N), ys(N);
        bool side = false;
        for (int b = 0; b < 6; ++b) { char ms[16]; std::snprintf(ms, sizeof ms, "B%d M/S", b + 1); if (host.getPlain(P(ms)) > 0.5f) side = true; }
        if (host.getPlain(P("HP M/S")) > 0.5f || host.getPlain(P("LP M/S")) > 0.5f || host.getPlain(P("Tonal M/S")) > 0.5f) side = true;
        for (int i = 0; i < N; ++i)
        {
            const double hz = 20.0 * std::pow(1000.0, (double)i / (N - 1));
            xs[i] = w.x + w.w * i / (N - 1.f);
            ym[i] = dbToY(w, std::max(-kEqRange * 1.2, std::min(kEqRange * 1.2, host.eqMagDb(1, hz))));
            if (side) ys[i] = dbToY(w, std::max(-kEqRange * 1.2, std::min(kEqRange * 1.2, host.eqMagDb(2, hz))));
        }
        g.clip(w.x, w.y, w.w, w.h);
        const bool viewOnly = w.extra == 1;
        auto nds = nodes();
        // each active band's own shape, faint, in its colour
        if (!viewOnly)
            for (int b = 0; b < 6; ++b)
            {
                if (std::fabs(nds[(size_t)b].db) < 0.05) continue;
                std::vector<float> by(N);
                for (int i = 0; i < N; ++i) by[(size_t)i] = dbToY(w, host.bandMagDb(b, 20.0 * std::pow(1000.0, (double)i / (N - 1))));
                g.fillToBaseline(xs, by, dbToY(w, 0), kBand[b].alpha(b == hoverBand || b == dragBand ? 0.32f : 0.16f));
            }
        g.fillToBaseline(xs, ym, dbToY(w, 0), kGold.alpha(0.12f));
        if (side) g.polyline(xs, ys, 1.6f, kBlue);
        g.polyline(xs, ym, 2.2f, kGoldHi);
        g.resetClip();
        if (side) { g.text("MID", w.x + 10, w.y + 12, 10, kGoldHi, Font::SemiBold); g.text("SIDE", w.x + 42, w.y + 12, 10, kBlue, Font::SemiBold); }
        if (viewOnly) return;
        // nodes
        for (const Node& n : nds)
        {
            float x, y; nodePos(w, n, x, y);
            const Col c = n.band < 6 ? kBand[n.band] : kText;
            bool active = n.band < 6 ? std::fabs(n.db) > 0.05 : host.getPlain(n.pq) > 0.5f;
            const bool hl = n.band == hoverBand || n.band == dragBand;
            if (hl) g.fillCircle(x, y, 13, c.alpha(0.25f));
            if (active) g.fillCircle(x, y, 7, c); else g.ring(x, y, 6, 2, c.alpha(0.8f));
            const char* lab[8] = {"1", "2", "3", "4", "5", "6", "HP", "LP"};
            g.text(lab[n.band], x, y - 16, 10, c, Font::Bold, Center);
            if (hl)
            {
                char t[64];
                if (n.band < 6) std::snprintf(t, sizeof t, "%s  %+.1f dB  Q %.2f", fmtHz(n.hz).c_str(), n.db, host.getPlain(n.pq));
                else std::snprintf(t, sizeof t, "%s  %s", fmtHz(n.hz).c_str(), host.text(n.pq, host.getNorm(n.pq)).c_str());
                const float tw = g.textWidth(t, 11, Font::SemiBold) + 14;
                const float bx = std::min(w.x + w.w - tw - 4, std::max(w.x + 4, x - tw / 2)), byy = y + 16 > w.y + w.h - 26 ? y - 44 : y + 14;
                g.fillRound(bx, byy, tw, 22, 4, Col(0xee0a0f1c));
                g.text(t, bx + 7, byy + 11, 11, kText, Font::SemiBold);
            }
        }
    }
    static std::string fmtHz(double hz) { char t[16]; if (hz >= 1000) std::snprintf(t, sizeof t, "%.2f kHz", hz / 1000); else std::snprintf(t, sizeof t, "%.0f Hz", hz); return t; }
    int nodeAt(const Widget& w, float x, float y)
    {
        auto nds = nodes(); int best = -1; float bd = 12.f;
        for (const Node& n : nds) { float nx, ny; nodePos(w, n, nx, ny); const float d = std::hypot(nx - x, ny - y); if (d < bd) { bd = d; best = n.band; } }
        return best;
    }
    void eqMouseDown(Widget& w, float x, float y, bool dbl)
    {
        if (w.extra == 1) { drag.w = nullptr; return; }
        const int b = nodeAt(w, x, y);
        if (b < 0)
        {
            // double-click on empty graph: bring the nearest unused band to that spot
            if (dbl)
                for (const Node& n : nodes())
                    if (n.band < 6 && std::fabs(n.db) < 0.05)
                    {
                        edit(n.pf, host.toNorm(n.pf, xToHz(w, x)));
                        edit(n.pg, host.toNorm(n.pg, std::max(-18.0, std::min(18.0, yToDb(w, y)))));
                        break;
                    }
            drag.w = nullptr; return;
        }
        auto nds = nodes(); const Node n = nds[(size_t)b];
        if (dbl)
        {
            if (b < 6) edit(n.pg, host.defaultNorm(n.pg));
            else edit(n.pq, host.getPlain(n.pq) > 0.5f ? 0.0 : host.toNorm(n.pq, 3));
            drag.w = nullptr; return;
        }
        if (b >= 6 && host.getPlain(n.pq) < 0.5f) edit(n.pq, host.toNorm(n.pq, 3));   // grabbing an off HP/LP turns it on (24 dB)
        dragBand = b; drag.active = true; drag.p = n.pf; host.begin(n.pf);
        if (n.pg >= 0) { drag.p2 = n.pg; host.begin(n.pg); }
    }
    void eqDrag(Widget& w, float x, float y)
    {
        if (dragBand < 0) return;
        const float fx = drag.shift ? drag.x0 + (x - drag.x0) * 0.1f : x, fy = drag.shift ? drag.y0 + (y - drag.y0) * 0.1f : y;
        perform(drag.p, host.toNorm(drag.p, xToHz(w, fx)));
        if (drag.p2 >= 0) perform(drag.p2, host.toNorm(drag.p2, std::max(-18.0, std::min(18.0, yToDb(w, fy)))));
    }
    void eqWheel(Widget& w, float x, float y, float st)
    {
        if (w.extra == 1) return;
        const int b = nodeAt(w, x, y);
        if (b < 0) return;
        const Node n = nodes()[(size_t)b];
        if (b < 6) { const double q = host.getPlain(n.pq) * (st > 0 ? 1.15 : 1 / 1.15); edit(n.pq, host.toNorm(n.pq, q)); }
        else { const int c = host.numChoices(n.pq); const int cur = (int)std::lround(host.getNorm(n.pq) * (c - 1)); edit(n.pq, (double)std::max(1, std::min(c - 1, cur + (int)st)) / (c - 1)); }
    }

    // glue transfer curve ---------------------------------------------------------------------------
    void drawGlue(Surface& g, const Widget& w)
    {
        g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff0b1222));
        const float lo = -60.f;
        auto px = [&](float db) { return w.x + (db - lo) / -lo * w.w; };
        auto py = [&](float db) { return w.y + w.h - (db - lo) / -lo * w.h; };
        for (int d = -48; d < 0; d += 12) { g.fillRect(px((float)d), w.y, 1, w.h, Col(0xff17223a)); g.fillRect(w.x, py((float)d), w.w, 1, Col(0xff17223a)); }
        g.line(px(lo), py(lo), px(0), py(0), 1, Col(0xff34446a));
        const float T = host.getPlain(P("Glue Thresh"));
        static const float ratios[5] = {1.5f, 2.f, 3.f, 4.f, 10.f};
        const float R = ratios[std::max(0, std::min(4, (int)std::lround(host.getPlain(P("Glue Ratio")))))];
        const float Wk = 6.f;
        auto curve = [&](float x) { const float o = x - T; if (2 * o < -Wk) return x; if (2 * o > Wk) return T + o / R;
                                    const float t = o + Wk / 2; return x + (1 / R - 1) * t * t / (2 * Wk); };
        std::vector<float> xs, ys;
        for (int i = 0; i <= 120; ++i) { const float x = lo - lo * i / 120.f; xs.push_back(px(x)); ys.push_back(py(curve(x))); }
        const bool on = host.getPlain(P("Glue")) > 0.5f;
        g.polyline(xs, ys, 2.2f, on ? kGoldHi : kDim);
        g.line(px(T), w.y + 4, px(T), w.y + w.h - 4, 1, kGold.alpha(0.5f));
        g.text("THR " + host.text(P("Glue Thresh"), host.getNorm(P("Glue Thresh"))), w.x + 6, w.y + 12, 10, kGold, Font::SemiBold);
        g.text("IN", w.x + w.w - 6, w.y + w.h - 8, 9, kFaint, Font::Regular, Right);
        if (on)
        {
            const float in = std::max(lo, std::min(0.f, host.glueIn()));
            const float out = in - host.getPlain(P("Glue GR"));
            if (in > lo + 1) g.fillCircle(px(in), py(std::max(lo, out)), 5, kText);
        }
    }
    void drawHistory(Surface& g, const Widget& w)
    {
        g.fillRound(w.x, w.y, w.w, w.h, 4, Col(0xff0b1222));
        g.text(w.label, w.x + 8, w.y + 12, 10, kDim, Font::SemiBold);
        const float range = 12.f;
        for (int d = 3; d < range; d += 3) { const float y = w.y + 24 + (w.h - 30) * d / range; g.fillRect(w.x, y, w.w, 1, Col(0xff17223a));
            char t[8]; std::snprintf(t, sizeof t, "-%d", d); g.text(t, w.x + w.w - 4, y - 6, 9, kFaint, Font::Regular, Right); }
        auto it = hist.find(w.p);
        if (it == hist.end()) return;
        std::vector<float> xs(kHist), ys(kHist);
        for (int i = 0; i < kHist; ++i)
        {
            const float v = it->second[(size_t)((histPos + i) % kHist)];
            xs[(size_t)i] = w.x + w.w * i / (kHist - 1.f);
            ys[(size_t)i] = w.y + 24 + (w.h - 30) * std::min(1.f, v / range);
        }
        g.clip(w.x, w.y, w.w, w.h);
        g.fillToBaseline(xs, ys, w.y + 24, kGold.alpha(0.25f));
        g.polyline(xs, ys, 1.8f, kGold);
        g.resetClip();
    }
    // multiband display -------------------------------------------------------------------------------
    void drawMb(Surface& g, const Widget& w)
    {
        grid(g, w, 0, true);
        spectrumFill(g, w, kBlue, -84.f, 6.f);
        const int xp[3] = {P("MB X1"), P("MB X2"), P("MB X3")};
        const int grp[4] = {P("Low GR"), P("LM GR"), P("HM GR"), P("High GR")};
        float edges[5] = {w.x, 0, 0, 0, w.x + w.w};
        for (int i = 0; i < 3; ++i) edges[i + 1] = hzToX(w, host.getPlain(xp[i]));
        const char* nm[4] = {"LOW", "LO-MID", "HI-MID", "HIGH"};
        for (int b = 0; b < 4; ++b)
        {
            const float gr = std::min(1.f, host.getPlain(grp[b]) / 12.f);
            const bool sel = locals[0] == b;
            if (sel) g.fillRect(edges[b], w.y, edges[b + 1] - edges[b], w.h, kGold.alpha(0.06f));
            if (gr > 0) g.fillRect(edges[b] + 2, w.y, edges[b + 1] - edges[b] - 4, (w.h - 20) * gr, kGold.alpha(0.55f));
            g.text(nm[b], (edges[b] + edges[b + 1]) / 2, w.y + w.h - 26, 10, sel ? kGold : kDim, Font::SemiBold, Center);
        }
        for (int i = 0; i < 3; ++i)
        {
            const bool hl = hoverX == i || drag.p == xp[i];
            g.fillRect(edges[i + 1] - 1, w.y, 2, w.h, hl ? kGoldHi : kText.alpha(0.6f));
            g.fillCircle(edges[i + 1], w.y + 10, hl ? 6.f : 4.5f, hl ? kGoldHi : kText);
            if (hl) g.text(fmtHz(host.getPlain(xp[i])), edges[i + 1] + 8, w.y + 12, 10, kText, Font::SemiBold);
        }
    }
    int crossoverAt(const Widget& w, float x)
    {
        const int xp[3] = {P("MB X1"), P("MB X2"), P("MB X3")};
        int best = -1; float bd = 8;
        for (int i = 0; i < 3; ++i) { const float d = std::fabs(hzToX(w, host.getPlain(xp[i])) - x); if (d < bd) { bd = d; best = i; } }
        return best;
    }
    void mbMouseDown(Widget& w, float x)
    {
        const int i = crossoverAt(w, x);
        if (i < 0)
        {   // click inside a band selects it
            const int xp[3] = {P("MB X1"), P("MB X2"), P("MB X3")};
            int b = 0; for (int k = 0; k < 3; ++k) if (x > hzToX(w, host.getPlain(xp[k]))) b = k + 1;
            locals[0] = b; drag.w = nullptr; return;
        }
        const char* n[3] = {"MB X1", "MB X2", "MB X3"};
        drag.p = P(n[i]); drag.active = true; host.begin(drag.p);
    }

    static int ms_clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

    // ---- 1.3 pages ----------------------------------------------------------------------------------------
    std::string presetLabel_ = "Choose...";
    uint32_t titleSeed_ = 1, descSeed_ = 1, coverSeed_ = 1;
    int coverStyle_ = 0;
    bool coverTitle_ = true;
    Surface coverSurf_;
    std::string coverKey_;
    std::string songTitle_, songDesc_, songKey_;
    int dropSlotHover_ = -1;

    Widget& button(float x, float y, float w, float h, int pg, const std::string& label, std::function<void()> act, const std::string& tip = "")
    {
        Widget& b = add(BUTTON, x, y, w, h, nullptr, pg, "");
        b.label = label; b.action = std::move(act); b.tip = tip;
        return b;
    }
    Widget& textDyn(float x, float y, float w, float h, int pg, std::function<std::string()> f, float size, bool bold = false, Col c = kGold)
    {
        Widget& t = add(TEXTDYN, x, y, w, h, nullptr, pg, "");
        t.dyn = std::move(f); t.size = size; t.bold = bold; t.col = c;
        return t;
    }

    void buildAutoRefRelease(float X0, float CW, float TOPY)
    {
        (void)CW;
        // ================= AUTO (page 6) =================
        panel(X0, TOPY, 560, 614, "AUTO MASTER", 6);
        add(AUTOBTN, X0 + 30, TOPY + 48, 220, 220, nullptr, 6, "").tip =
            "Press, then play your song from the top: after 15 s it sets the whole chain and hits your loudness target. Press again to cancel.";
        add(COMBO, X0 + 290, TOPY + 66, 250, 30, "Auto Style", 6, "STYLE");
        add(COMBO, X0 + 290, TOPY + 126, 250, 30, "Delivery", 6, "FINISH FOR");
        add(COMBO, X0 + 290, TOPY + 186, 130, 30, "Target", 6, "OR TARGET").tip =
            "Loudness target used when FINISH FOR is set to Use Target.";
        add(FADER, X0 + 290, TOPY + 252, 250, 22, "Auto Amount", 6, "AMOUNT");
        button(X0 + 30, TOPY + 292, 105, 30, 6, "UNDO", [this] { edit(P("Auto Undo"), 1.0); },
               "Puts every setting back to how it was before the last Auto Master.");
        button(X0 + 145, TOPY + 292, 150, 30, 6, "DETECT BPM / KEY", [this] { edit(P("Detect BPM/Key"), 1.0); },
               "Play 15 s of the song to detect its tempo and key. Changes nothing.");
        textDyn(X0 + 310, TOPY + 292, 240, 30, 6, [this] { return host.text(P("Auto Status"), host.getNorm(P("Auto Status"))); }, 13, true);
        readout("BPM", X0 + 30, TOPY + 342, 120, 6, 24);
        readout("Key", X0 + 170, TOPY + 342, 260, 6, 24);
        add(TEXT, X0 + 30, TOPY + 410, 300, 16, nullptr, 6).label = "WHAT IT DID";
        textDyn(X0 + 30, TOPY + 428, 510, 176, 6, [this] {
            const std::string s = host.autoSummary ? host.autoSummary() : std::string();
            return s.empty() ? std::string("Nothing yet. Pick a style and where you'll release, press the big button, then play the song. "
                                           "Everything it sets stays editable on the other pages, and UNDO takes you back.") : s; }, 12);

        panel(X0 + 570, TOPY, 424, 300, "QUICK TWEAKS", 6);
        const char* qp[8] = {"Lim Gain", "Ceiling", "Glue Thresh", "Tilt", "Bass", "Air", "Width Mid", "An Drive"};
        const char* ql[8] = {"LOUDNESS", "CEILING", "GLUE", "TILT", "BASS", "AIR", "WIDTH", "WARMTH"};
        for (int i = 0; i < 8; ++i)
        {
            Widget& k = knob(qp[i], X0 + 588 + (i % 4) * 100, TOPY + 40 + (i / 4) * 126, 6, ql[i], i == 3 || i == 4 || i == 5);
            (void)k;
        }
        panel(X0 + 570, TOPY + 310, 424, 304, "FULL-CHAIN PRESETS", 6);
        const int np = std::min(22, host.numPrograms());
        for (int i = 0; i < np; ++i)
        {
            Widget& b = add(PROGBTN, X0 + 584 + (i / 11) * 200, TOPY + 344 + (i % 11) * 24, 194, 22, nullptr, 6, "");
            b.extra = i;
            b.tip = "Load the full-chain preset " + host.programName(i) + " (every module). Fine-tune it, then SAVE AS to keep your version.";
        }

        // ================= REF (page 7) =================
        panel(X0, TOPY, 560, 614, "REFERENCE TRACKS", 7);
        for (int i = 0; i < 8; ++i) { Widget& r = add(REFROW, X0 + 14, TOPY + 40 + i * 66, 532, 60, nullptr, 7, ""); r.extra = i; }
        add(TEXT, X0 + 14, TOPY + 584, 520, 16, nullptr, 7).label = "Drop WAV, AIFF, MP3 or FLAC files anywhere on this window, or press LOAD.";
        panel(X0 + 570, TOPY, 424, 614, "COMPARE", 7);
        add(ABSEG, X0 + 590, TOPY + 50, 384, 34, "Ref Listen", 7, "LISTEN TO").tip =
            "A/B: hear your master or the selected reference. The reference follows your monitor setting (mono / side).";
        add(TOGGLE, X0 + 590, TOPY + 116, 52, 24, "Ref Match", 7, "MATCH LOUDNESS");
        readout("Ref Gain", X0 + 790, TOPY + 98, 180, 7, 20);
        add(FADER, X0 + 590, TOPY + 176, 384, 22, "Ref Start", 7, "START AT");
        add(REFGRAPH, X0 + 590, TOPY + 216, 384, 210, nullptr, 7, "").tip =
            "Long-term spectrum: your master now (cyan) against the whole reference (pink), at matched loudness.";
        add(REFTABLE, X0 + 590, TOPY + 440, 384, 160, nullptr, 7, "");

        // ================= RELEASE (page 8) =================
        panel(X0, TOPY, 490, 250, "1   RECORD THE MASTER", 8);
        add(RECBTN, X0 + 24, TOPY + 52, 120, 120, nullptr, 8, "").tip =
            "Press, then play the song from the start in your DAW. It records the finished master and stops by itself after 4 s of silence.";
        textDyn(X0 + 164, TOPY + 52, 312, 120, 8, [this] { return recText(); }, 12);
        button(X0 + 164, TOPY + 184, 150, 30, 8, "OPEN FOLDER", [this] { if (host.openRecordings) host.openRecordings(); },
               "Show your recordings and cover art in Explorer / Finder.");
        add(TEXT, X0 + 24, TOPY + 228, 460, 16, nullptr, 8).label = "24-bit WAV at the session rate: ready for distributors.";

        panel(X0, TOPY + 260, 490, 354, "2   COVER ART  (3000 x 3000)", 8);
        add(COVERVIEW, X0 + 20, TOPY + 300, 250, 250, nullptr, 8, "").tip =
            "Cover art drawn from the song: colours from its key, rhythm from its tempo, shapes from its sound. Not an AI image.";
        Widget& st = button(X0 + 290, TOPY + 300, 180, 30, 8, "", [this] { coverStyle_ = (coverStyle_ + 1) & 3; }, "Change the design style.");
        st.dyn = [this] { return std::string("STYLE: ") + kCoverStyles[coverStyle_]; };
        button(X0 + 290, TOPY + 340, 180, 30, 8, "NEW DESIGN", [this] { ++coverSeed_; }, "Another variation in the same style.");
        Widget& tt = button(X0 + 290, TOPY + 380, 180, 30, 8, "", [this] { coverTitle_ = !coverTitle_; }, "Print the title on the cover or not.");
        tt.dyn = [this] { return std::string("TITLE ON COVER: ") + (coverTitle_ ? "ON" : "OFF"); };
        Widget& sc = button(X0 + 290, TOPY + 420, 180, 30, 8, "SAVE COVER", [this] { if (host.saveCover) host.saveCover(coverInfo()); },
                            "Save the cover as 3000 x 3000 PNG and JPG next to your recordings.");
        sc.extra = 2;
        textDyn(X0 + 290, TOPY + 460, 190, 90, 8, [this] {
            const int c = host.coverState ? host.coverState() : 0;
            if (c == 1) return std::string("Saving...");
            if (c == 2) return "Saved: " + baseName(host.coverFile ? host.coverFile() : std::string());
            if (c == 3) return std::string("Could not save the cover.");
            return std::string("Saved next to your recordings.");
        }, 11);
        add(TEXT, X0 + 20, TOPY + 584, 460, 16, nullptr, 8).label = "Sized for Spotify, Apple Music and distributors (3000 x 3000).";

        panel(X0 + 500, TOPY, 494, 330, "3   TITLE & DESCRIPTION", 8);
        textDyn(X0 + 520, TOPY + 40, 454, 40, 8, [this] { refreshWords(); return songTitle_; }, 20, true, kGoldHi);
        button(X0 + 520, TOPY + 86, 140, 28, 8, "NEW TITLE", [this] { ++titleSeed_; songKey_.clear(); }, "Suggest another title.");
        button(X0 + 668, TOPY + 86, 140, 28, 8, "COPY TITLE", [this] { refreshWords(); if (host.copyText) host.copyText(songTitle_); },
               "Copy the title, then paste it into your upload form.");
        textDyn(X0 + 520, TOPY + 124, 454, 160, 8, [this] {
            refreshWords();
            const size_t k = songDesc_.find("\n\n");                 // the title is shown above: preview the rest
            return k == std::string::npos ? songDesc_ : songDesc_.substr(k + 2); }, 11);
        button(X0 + 520, TOPY + 290, 140, 28, 8, "NEW TEXT", [this] { ++descSeed_; songKey_.clear(); }, "Suggest another description.");
        button(X0 + 668, TOPY + 290, 180, 28, 8, "COPY DESCRIPTION", [this] { refreshWords(); if (host.copyText) host.copyText(songDesc_); },
               "Copy the description with hashtags for YouTube, TikTok, SoundCloud or Instagram.");

        panel(X0 + 500, TOPY + 340, 494, 274, "4   UPLOAD & RELEASE", 8);
        static const char* sites[10][3] = {
            {"YOUTUBE STUDIO", "https://studio.youtube.com", "Opens YouTube Studio. YouTube needs a video: put your cover and WAV in any video app."},
            {"TIKTOK", "https://www.tiktok.com/upload", "Opens TikTok upload (a video). For a TikTok sound, release through a distributor."},
            {"INSTAGRAM", "https://www.instagram.com", "Opens Instagram for Reels (a video)."},
            {"SOUNDCLOUD", "https://soundcloud.com/upload", "Opens SoundCloud upload: it takes your WAV and cover directly."},
            {"BANDCAMP", "https://bandcamp.com", "Opens Bandcamp: sell your WAV and cover directly."},
            {"DISTROKID", "https://distrokid.com", "Distributor: sends your song to Spotify, Apple Music, Amazon, TikTok, YouTube Music..."},
            {"TUNECORE", "https://www.tunecore.com", "Distributor: Spotify, Apple Music, Amazon, TikTok and more."},
            {"CD BABY", "https://cdbaby.com", "Distributor: Spotify, Apple Music, Amazon, TikTok and more."},
            {"SPOTIFY FOR ARTISTS", "https://artists.spotify.com", "Your Spotify artist profile (releases arrive through a distributor)."},
            {"APPLE MUSIC FOR ARTISTS", "https://artists.apple.com", "Your Apple Music artist profile (releases arrive through a distributor)."}};
        for (int i = 0; i < 10; ++i)
        {
            const std::string url = sites[i][1];
            button(X0 + 516 + (i % 2) * 234, TOPY + 376 + (i / 2) * 36, 226, 30, 8, sites[i][0],
                   [this, url] { if (host.openUrl) host.openUrl(url); }, sites[i][2]);
        }
        add(TEXT, X0 + 516, TOPY + 566, 470, 16, nullptr, 8).label = "Opens the site in your browser: sign in there and add the WAV and cover.";
        add(TEXT, X0 + 516, TOPY + 588, 470, 16, nullptr, 8).label = "Spotify, Apple Music and Amazon only take music through a distributor.";
    }

    static std::string baseName(const std::string& p) { const size_t k = p.find_last_of("/\\"); return k == std::string::npos ? p : p.substr(k + 1); }

    std::string recText()
    {
        const int st = host.recStatus ? host.recStatus() : 0;
        const double sec = host.recSeconds ? host.recSeconds() : 0;
        char b[96]; std::snprintf(b, sizeof b, "%d:%02d", (int)sec / 60, (int)sec % 60);
        switch (st)
        {
            case 1: return "Armed. Now press play in your DAW from the start of the song.";
            case 2: return std::string("Recording  ") + b + "\nIt stops by itself after 4 s of silence, or press the button.";
            case 3: return "Finishing...";
            case 4: return std::string("Saved (") + b + "):\n" + baseName(host.recFile ? host.recFile() : std::string());
            case 5: return "Problem: " + (host.recError ? host.recError() : std::string());
            default: return "Press the button, then play the song from the start. It records exactly what you hear from the master.";
        }
    }

    // text with word wrap and \n
    void drawTextBlock(Surface& g, float x, float y, float w, float h, const std::string& txt, float size, Col c, bool bold)
    {
        const Font f = bold ? Font::SemiBold : Font::Regular;
        const float lh = g.ts(size) * 1.35f;
        float yy = y + lh * 0.5f;
        size_t pos = 0;
        while (pos <= txt.size() && yy < y + h)
        {
            size_t e = txt.find('\n', pos); if (e == std::string::npos) e = txt.size();
            std::string para = txt.substr(pos, e - pos);
            pos = e + 1;
            if (para.empty()) { yy += lh * 0.6f; continue; }
            while (!para.empty() && yy < y + h)
            {
                size_t cut = para.size();
                if (g.textWidth(para, size, f) > w)
                {
                    size_t sp = 0, last = 0;
                    while ((sp = para.find(' ', last + 1)) != std::string::npos && g.textWidth(para.substr(0, sp), size, f) <= w) last = sp;
                    cut = last > 0 ? last : para.size();
                }
                g.text(para.substr(0, cut), x, yy, size, c, f, Left, w);
                para = cut < para.size() ? para.substr(cut + 1) : std::string();
                yy += lh;
            }
            if (e == txt.size()) break;
        }
    }

    void drawAutoButton(Surface& g, const Widget& w)
    {
        const float cx = w.x + w.w / 2, cy = w.y + w.h / 2, R = w.w / 2 - 6;
        const int st = (int)std::lround(host.getPlain(P("Auto Status")));
        const bool on = host.getNorm(P("Auto Master")) >= 0.5;
        const bool hv = std::hypot(mx - cx, my - cy) < R;
        const double t = frame / 30.0;
        // glow
        for (int i = 0; i < 6; ++i) g.ring(cx, cy, R + 2 + i * 2.f, 2, kGold.alpha((on ? 0.12f : 0.05f) * (6 - i) / 6.f));
        g.fillCircle(cx, cy, R, hv ? Col(0xff1a2a48) : Col(0xff142038));
        g.ring(cx, cy, R, 3, Col(0xff2a3756));
        std::string l1 = "AUTO", l2 = "MASTER", l3 = "press, then play";
        if (on && st >= 1 && st <= 100)
        {
            const float pr = st <= 1 ? 0.0f : st / 100.0f;
            g.arc(cx, cy, R, 6, 0.0f, 6.2831853f * std::max(0.01f, pr), kGold);
            const float pulse = 0.5f + 0.5f * (float)std::sin(t * 4.0);
            g.fillCircle(cx, cy, R * 0.18f + pulse * 6, kGold.alpha(0.25f + 0.35f * pulse));
            l1 = "LISTENING"; l2 = st <= 1 ? "play the song" : std::to_string(st) + "%"; l3 = "press to cancel";
        }
        else if (on && st == 101)
        {
            const float a0 = (float)std::fmod(t * 5.0, 6.2831853);
            g.arc(cx, cy, R, 6, a0, a0 + 1.6f, kGold);
            l1 = "WORKING"; l2 = "test-mastering"; l3 = "a few seconds";
        }
        else if (st == 102) { g.arc(cx, cy, R, 4, 0, 6.2831853f, kGold.alpha(0.6f)); l3 = "done: press to redo"; }
        g.text(l1, cx, cy - 22, 24, kText, Font::Bold, Center);
        g.text(l2, cx, cy + 10, 18, kGold, Font::SemiBold, Center);
        g.text(l3, cx, cy + 44, 11, kDim, Font::Regular, Center);
    }

    void drawRecButton(Surface& g, const Widget& w)
    {
        const float cx = w.x + w.w / 2, cy = w.y + w.h / 2, R = w.w / 2 - 4;
        const int st = host.recStatus ? host.recStatus() : 0;
        const bool live = st == 1 || st == 2;
        const float pulse = 0.5f + 0.5f * (float)std::sin(frame / 30.0 * 5.0);
        g.fillCircle(cx, cy, R, Col(0xff142038));
        g.ring(cx, cy, R, 3, live ? Col(0xffe85440).alpha(0.5f + 0.5f * pulse) : Col(0xff2a3756));
        if (live) g.fillRound(cx - 18, cy - 18, 36, 36, 4, Col(0xffe85440));
        else g.fillCircle(cx, cy, 26, Col(0xffe85440));
        g.text(live ? "STOP" : "REC", cx, cy + R - 16, 11, kDim, Font::SemiBold, Center);
    }

    void refRowClick(const Widget& w, float x)
    {
        const int slot = w.extra;
        if (x > w.x + w.w - 34) { if (host.refClear) host.refClear(slot); return; }
        if (x > w.x + w.w - 112) { if (host.refBrowse) host.refBrowse(slot); return; }
        if (host.refState && host.refState(slot) != 0) edit(P("Ref Track"), host.toNorm(P("Ref Track"), slot + 1));
        else if (host.refBrowse) host.refBrowse(slot);
    }
    void drawRefRow(Surface& g, const Widget& w)
    {
        const int slot = w.extra;
        const int st = host.refState ? host.refState(slot) : 0;
        const bool sel = (int)std::lround(host.getPlain(P("Ref Track"))) == slot + 1;
        const bool hv = mx >= w.x && mx < w.x + w.w && my >= w.y && my < w.y + w.h;
        g.fillRound(w.x, w.y, w.w, w.h, 5, sel ? Col(0xff10304a) : hv || dropSlotHover_ == slot ? Col(0xff1a2540) : Col(0xff141c30));
        if (sel) g.strokeRound(w.x, w.y, w.w, w.h, 5, 1.5f, kGold);
        g.fillCircle(w.x + 26, w.y + w.h / 2, 15, sel ? kGold : Col(0xff24314f));
        g.text(std::to_string(slot + 1), w.x + 26, w.y + w.h / 2, 13, sel ? Col(0xff03202b) : kText, Font::Bold, Center);
        const std::string name = host.refName ? host.refName(slot) : std::string();
        if (st == 0) g.text("Empty: press LOAD or drop a file here", w.x + 54, w.y + w.h / 2, 12, kFaint);
        else
        {
            g.text(name, w.x + 54, w.y + 20, 14, kText, Font::SemiBold, Left, w.w - 180);
            const std::string line = st == 1 ? std::string("Loading and analysing...") : (host.refLine ? host.refLine(slot) : std::string());
            g.text(line, w.x + 54, w.y + 42, 11, st == 3 ? Col(0xffe85440) : kDim, Font::Regular, Left, w.w - 180);
        }
        g.fillRound(w.x + w.w - 108, w.y + 15, 70, 30, 4, Col(0xff24314f));
        g.text("LOAD", w.x + w.w - 73, w.y + 30, 11, kText, Font::SemiBold, Center);
        if (st != 0) g.text("x", w.x + w.w - 18, w.y + 29, 16, kDim, Font::SemiBold, Center);
    }

    void drawRefGraph(Surface& g, const Widget& w)
    {
        grid(g, w, 0, true);
        const int sel = (int)std::lround(host.getPlain(P("Ref Track"))) - 1;
        const float* live = host.hiSpectrum ? host.hiSpectrum() : nullptr;
        float ref[256];
        const bool haveRef = sel >= 0 && host.refHi && host.refHi(sel, ref);
        // the live analyser already includes its tilt; give the reference the same 4.5 dB/oct view, and its match gain
        const double gain = host.getPlain(P("Ref Gain"));
        auto toY = [&](double db) { return w.y + w.h * (float)(1.0 - (std::min(0.0, std::max(-84.0, db)) + 84.0) / 90.0); };
        std::vector<float> xs(256), ym(256), yr(256);
        for (int i = 0; i < 256; ++i)
        {
            xs[(size_t)i] = w.x + w.w * i / 255.f;
            const double f = 20.0 * std::pow(1000.0, i / 255.0);
            ym[(size_t)i] = live ? toY(live[i]) : w.y + w.h;
            yr[(size_t)i] = haveRef ? toY(ref[i] + gain + 4.5 * std::log2(f / 1000.0)) : w.y + w.h;
        }
        g.clip(w.x, w.y, w.w, w.h);
        g.fillToBaseline(xs, ym, w.y + w.h, kGold.alpha(0.14f));
        g.polyline(xs, ym, 1.6f, kGold);
        if (haveRef) g.polyline(xs, yr, 2.0f, Col(0xffff8fd0));
        g.resetClip();
        g.text("MASTER", w.x + 8, w.y + 12, 10, kGold, Font::SemiBold);
        g.text(haveRef ? "REFERENCE" : "no reference selected", w.x + 70, w.y + 12, 10, haveRef ? Col(0xffff8fd0) : kFaint, Font::SemiBold);
    }

    void drawRefTable(Surface& g, const Widget& w)
    {
        const int sel = (int)std::lround(host.getPlain(P("Ref Track"))) - 1;
        static const char* rows[6] = {"LOUDNESS (LUFS I)", "PEAK TO LOUDNESS", "LOUDNESS RANGE", "TRUE PEAK", "TEMPO", "KEY"};
        const char* mp[6] = {"LUFS I", "PLR", "LRA", "TP Max", "BPM", "Key"};
        g.text("MASTER", w.x + 230, w.y + 8, 10, kGold, Font::SemiBold, Right);
        g.text("REFERENCE", w.x + w.w, w.y + 8, 10, Col(0xffff8fd0), Font::SemiBold, Right);
        for (int r = 0; r < 6; ++r)
        {
            const float y = w.y + 30 + r * 22;
            g.fillRect(w.x, y + 11, w.w, 1, Col(0xff1a2540));
            g.text(rows[r], w.x, y, 10, kDim, Font::SemiBold);
            const int pi = P(mp[r]);
            g.text(pi >= 0 ? host.text(pi, host.getNorm(pi)) : std::string("--"), w.x + 230, y, 12, kText, Font::SemiBold, Right, 120);
            const std::string rv = sel >= 0 && host.refStat ? host.refStat(sel, r) : std::string("--");
            g.text(rv, w.x + w.w, y, 12, kText, Font::SemiBold, Right, 150);
        }
    }

    CoverInfo coverInfo()
    {
        CoverInfo ci;
        ci.key = (int)std::lround(host.getPlain(P("Key")));
        ci.bpm = host.getPlain(P("BPM"));
        ci.plr = host.getPlain(P("PLR")) > 0.5f ? host.getPlain(P("PLR")) : 10.0;
        double bright = 0.5;
        if (!(host.songBands && host.songBands(ci.bands, bright)))
            for (int b = 0; b < 31; ++b) ci.bands[b] = host.getPlain(P("Spec 20") + b);
        ci.bright = bright;
        ci.style = coverStyle_; ci.seed = coverSeed_;
        refreshWords();
        ci.title = songTitle_; ci.showTitle = coverTitle_;
        return ci;
    }
    void drawCoverView(Surface& g, const Widget& w)
    {
        const CoverInfo ci = coverInfo();
        char key[256];
        std::snprintf(key, sizeof key, "%d|%.0f|%.0f|%d|%u|%d|%s|%.3f|%.1f", ci.key, ci.bpm, ci.plr, ci.style, ci.seed, ci.showTitle ? 1 : 0,
                      ci.title.c_str(), g.s, ci.bands[10] + ci.bands[20]);
        if (coverKey_ != key || coverSurf_.W == 0)
        {
            coverKey_ = key;
            coverSurf_.resize(1000, 1000, w.w * g.s / 1000.0f);
            drawCover(coverSurf_, ci);
        }
        g.blit(coverSurf_, (int)std::lround(w.x * g.s), (int)std::lround(w.y * g.s));
        g.strokeRound(w.x, w.y, w.w, w.h, 2, 1, kEdge);
    }

    void refreshWords()
    {
        msw::SongInfo si;
        si.key = (int)std::lround(host.getPlain(P("Key")));
        si.bpm = host.getPlain(P("BPM"));
        si.plr = host.getPlain(P("PLR")) > 0.5f ? host.getPlain(P("PLR")) : 10.0;
        si.keyText = host.text(P("Key"), host.getNorm(P("Key")));
        si.style = host.text(P("Auto Style"), host.getNorm(P("Auto Style")));
        si.platform = host.text(P("Delivery"), host.getNorm(P("Delivery")));
        double bands[31], bright = 0.5;
        if (host.songBands && host.songBands(bands, bright)) si.bright = bright;
        char k[200];
        std::snprintf(k, sizeof k, "%d|%.0f|%s|%s|%u|%u|%.0f", si.key, si.bpm, si.style.c_str(), si.platform.c_str(), titleSeed_, descSeed_, si.plr);
        if (songKey_ == k) return;
        songKey_ = k;
        songTitle_ = msw::makeTitle(si, titleSeed_);
        songDesc_ = msw::makeDescription(si, songTitle_, descSeed_);
    }

    // ---- preset menu (factory + your own) ----
    void openPresetMenu()
    {
        popup.items.clear(); popup.header.clear();
        popup.items.push_back("FULL-CHAIN PRESETS"); popup.header.push_back(true);
        const int np = host.numPrograms();
        for (int i = 0; i < np; ++i) { popup.items.push_back(host.programName(i)); popup.header.push_back(false); }
        const std::vector<std::string> user = host.userPresets ? host.userPresets() : std::vector<std::string>();
        popup.items.push_back("YOUR PRESETS"); popup.header.push_back(true);
        if (user.empty()) { popup.items.push_back("(none yet: use SAVE AS)"); popup.header.push_back(true); }
        for (auto& u : user) { popup.items.push_back(presetName(u)); popup.header.push_back(false); }
        popup.items.push_back("Open the presets folder..."); popup.header.push_back(false);
        const int firstUser = np + 2;
        popup.pick = [this, np, user, firstUser](int i) {
            if (i >= 1 && i <= np) { host.setProgram(i - 1); presetLabel_ = host.programName(i - 1); return; }
            const int u = i - firstUser - (user.empty() ? 1 : 0);
            if (u >= 0 && u < (int)user.size()) { if (host.loadPreset) host.loadPreset(user[(size_t)u]); presetLabel_ = presetName(user[(size_t)u]); return; }
            if (i == (int)popup.items.size() - 1 && host.openPresetFolder) host.openPresetFolder();
        };
        popup.n = (int)popup.items.size();
        popup.custom = true; popup.open = true;
        popup.x = 10; popup.y = 90; popup.w = 230;
        popup.rows = std::max(1, (int)((H - popup.y - 12) / 26.f));
        popup.cur = -1;
    }
    static std::string presetName(const std::string& path)
    {
        std::string n = baseName(path);
        const size_t d = n.rfind(".mspreset");
        return d == std::string::npos ? n : n.substr(0, d);
    }
    void drawCustomPopup(Surface& g)
    {
        const int cols = (popup.n + popup.rows - 1) / popup.rows;
        const int rows = std::min(popup.rows, popup.n);
        const float wTot = cols * popup.w, h = rows * 26.f + 8;
        g.fillRound(popup.x + 3, popup.y + 4, wTot, h, 6, Col(0x80000000));
        g.fillRound(popup.x, popup.y, wTot, h, 6, Col(0xff18233d));
        g.strokeRound(popup.x, popup.y, wTot, h, 6, 1, kEdge);
        for (int i = 0; i < popup.n; ++i)
        {
            const float x = popup.x + (i / popup.rows) * popup.w, y = popup.y + 4 + (i % popup.rows) * 26.f;
            const bool hd = popup.header[(size_t)i];
            const bool hv = !hd && mx >= x && mx < x + popup.w && my >= y && my < y + 26;
            if (hv) g.fillRound(x + 3, y, popup.w - 6, 26, 4, kGold.alpha(0.25f));
            g.text(popup.items[(size_t)i], x + 12, y + 13, hd ? 10 : 12, hd ? kGold : kText, hd ? Font::Bold : Font::Regular, Left, popup.w - 20);
        }
    }

public:
    // Files dropped on the window: into the reference slot under the mouse (REF page), else the selected or first empty slot.
    void dropFiles(const std::vector<std::string>& files, float x, float y)
    {
        if (files.empty() || !host.refLoadFiles) return;
        int slot = -1;
        if (page == 7)
            for (auto& w : widgets) if (w.k == REFROW && x >= w.x && x < w.x + w.w && y >= w.y && y < w.y + w.h) slot = w.extra;
        if (slot < 0)
        {
            for (int i = 0; i < 8 && slot < 0; ++i) if (host.refState && host.refState(i) == 0) slot = i;
            if (slot < 0) slot = std::max(0, (int)std::lround(host.getPlain(P("Ref Track"))) - 1);
        }
        host.refLoadFiles(files, slot);
        page = 7;
    }
    void dragHover(float x, float y)
    {
        dropSlotHover_ = -1;
        if (page == 7) for (auto& w : widgets) if (w.k == REFROW && x >= w.x && x < w.x + w.w && y >= w.y && y < w.y + w.h) dropSlotHover_ = w.extra;
    }
private:

    // ---- popup (combos, program) ------------------------------------------------------------------------
    struct Popup { bool open = false; float x, y, w; int p = -1; bool program = false, zoom = false, custom = false; int n = 0;
                   std::vector<std::string> items; std::vector<bool> header; std::function<void(int)> pick; int cur = -1; int rows = 0; } popup;
    static constexpr float kZooms[6] = {0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f};
    void openPopup(const Widget& w)
    {
        popup.open = true; popup.custom = false; popup.x = w.x; popup.w = std::max(w.w, 150.f); popup.p = w.p; popup.program = w.k == PROGRAM; popup.zoom = w.k == ZOOM;
        popup.n = popup.zoom ? 6 : popup.program ? host.numPrograms() : host.numChoices(w.p);
        const float h = popup.n * 26.f + 8;
        popup.y = w.y + w.h + 2; if (popup.y + h > H - 4) popup.y = std::max(4.f, w.y - h - 2);
        if (popup.x + popup.w > W - 4) popup.x = W - 4 - popup.w;
    }
    void drawPopup(Surface& g)
    {
        if (popup.custom) { drawCustomPopup(g); return; }
        const float h = popup.n * 26.f + 8;
        g.fillRound(popup.x + 3, popup.y + 4, popup.w, h, 6, Col(0x80000000));
        g.fillRound(popup.x, popup.y, popup.w, h, 6, Col(0xff18233d));
        g.strokeRound(popup.x, popup.y, popup.w, h, 6, 1, kEdge);
        int cur = popup.program ? host.currentProgram() : popup.zoom ? -1 : (int)std::lround(host.getNorm(popup.p) * std::max(1, popup.n - 1));
        if (popup.zoom) for (int i = 0; i < 6; ++i) if (host.getZoom && std::fabs(kZooms[i] - host.getZoom()) < 0.01f) cur = i;
        for (int i = 0; i < popup.n; ++i)
        {
            const float y = popup.y + 4 + i * 26.f;
            const bool hv = mx >= popup.x && mx < popup.x + popup.w && my >= y && my < y + 26;
            if (hv) g.fillRound(popup.x + 3, y, popup.w - 6, 26, 4, kGold.alpha(0.25f));
            char zt[24]; std::snprintf(zt, sizeof zt, "%d%%  (%d x %d)", (int)std::lround(kZooms[i % 6] * 100), (int)std::lround(W * kZooms[i % 6]), (int)std::lround(H * kZooms[i % 6]));
            const std::string t = popup.zoom ? std::string(zt) : popup.program ? host.programName(i) : host.choice(popup.p, i);
            g.text(t, popup.x + 12, y + 13, 12, i == cur ? kGold : kText, i == cur ? Font::SemiBold : Font::Regular, Left, popup.w - 20);
        }
    }
    void popupClick(float x, float y)
    {
        if (popup.custom)
        {
            const int col = (int)std::floor((x - popup.x) / popup.w), row = (int)std::floor((y - popup.y - 4) / 26.f);
            const int i = col * popup.rows + row;
            if (col >= 0 && row >= 0 && row < popup.rows && i < popup.n && !popup.header[(size_t)i] && popup.pick) popup.pick(i);
            popup.open = false;
            return;
        }
        const int i = (int)std::floor((y - popup.y - 4) / 26.f);
        if (x >= popup.x && x < popup.x + popup.w && i >= 0 && i < popup.n)
        {
            if (popup.zoom) { if (host.setZoom) host.setZoom(kZooms[i]); }
            else if (popup.program) host.setProgram(i);
            else edit(popup.p, popup.n > 1 ? (double)i / (popup.n - 1) : 0);
        }
        popup.open = false;
    }

    // ---- help line (mouse-over descriptions) --------------------------------------------------------------
    std::string hoverText()
    {
        hoverBand = -1; hoverX = -1;
        if (mx < 0) return "";
        if (popup.open) return "";
        Widget* w = hit(mx, my);
        if (!w) return "";
        if (w->k == EQGRAPH && w->extra == 0)
        {
            const int b = nodeAt(*w, mx, my);
            hoverBand = b;
            if (b >= 0 && b < 6) return "Band " + std::to_string(b + 1) + ": drag to set frequency and gain, scroll for width (Q), double-click to reset.";
            if (b == 6) return "High-pass: drag to set where the lows are cut, scroll for the slope, double-click to switch it on or off.";
            if (b == 7) return "Low-pass: drag to set where the highs are cut, scroll for the slope, double-click to switch it on or off.";
            return "The EQ curve over the live spectrum. Double-click an empty spot to add a band there.";
        }
        if (w->k == MBGRAPH) { hoverX = crossoverAt(*w, mx); return hoverX >= 0 ? "Crossover: drag to move the split between two bands." : "Multiband: click a band to edit it; gold bars show how much each band is being compressed."; }
        if (w->k == GLUECURVE) return "Compression curve: the dot is your signal right now. Drag left/right to move the threshold.";
        if (w->k == HISTORY) return "Gain reduction over the last 5 seconds: how hard the processor is working.";
        if (w->k == SPECGRAPH) return "Live spectrum of the output (1/3-octave bars plus a fine line).";
        if (!w->tip.empty()) return w->tip;
        if (w->k == PAGETAB)
        {
            static const char* d[9] = {"Listen: loudness, spectrum, monitoring.", "Fix: surgical EQ with 6 bands.",
                                       "Tone: filters and broad tonal balance.", "Dynamics: glue compressor and multiband.",
                                       "Character and width: analog, saturation, exciter, clipper, stereo image.", "Finish: true-peak limiter and final check.",
                                       "Start here: one-press Auto Master, quick tweaks and full-chain presets.",
                                       "Reference tracks: load up to 8 songs, A/B them loudness-matched and compare spectra.",
                                       "Release: record the master to WAV, make cover art, titles, descriptions, and open the upload pages."};
            return d[ms_clamp(w->extra, 0, 8)];
        }
        if (w->k == ZOOM) return "Window size: makes all text, knobs and graphs bigger. Remembered next time.";
        if (w->k == PROGRAM) return "Whole-chain programs: complete starting points for the entire master.";
        if (w->p >= 0)
        {
            const std::string n = host.name(w->p);
            auto it = msDescriptions().find(n);
            if (it != msDescriptions().end()) return n + ":  " + it->second;
            if (w->k == READOUT || w->k == METER_LVL || w->k == METER_GR || w->k == METER_GRH || w->k == CORR) return meterText(n);
            return n;
        }
        return "";
    }
    static std::string meterText(const std::string& n)
    {
        if (n == "LUFS S") return "Short-term loudness (last 3 s), EBU R128.";
        if (n == "LUFS I") return "Integrated loudness of everything since the meters were reset. Compare it with your target.";
        if (n == "LUFS M") return "Momentary loudness (last 0.4 s).";
        if (n == "TP Max") return "Highest true peak so far, including peaks between samples.";
        if (n == "To Target") return "How far the integrated loudness is from your target (+ = louder).";
        if (n == "LRA") return "Loudness range: how much the loudness varies. Low = dense, high = dynamic.";
        if (n == "PLR") return "Peak-to-loudness ratio: true peak minus integrated loudness. Higher = punchier.";
        if (n == "PSR") return "Peak-to-short-term ratio: how much punch is left right now.";
        if (n == "Correlation") return "Stereo correlation: +1 mono, 0 wide, below 0 phase problems in mono.";
        if (n == "Out L" || n == "Out R") return "Output level: bright = peak, solid = RMS.";
        return n + ": gain reduction (how much this processor is turning the level down).";
    }
    void drawHelp(Surface& g)
    {
        const bool tips = host.getNorm(P("Tips")) >= 0.5;
        if (!tips) { g.text("Tips are off.", 20, 110, 12, kFaint); return; }
        const std::string& t = hover_;
        g.text("TIP", 20, 110, 11, kGold, Font::Bold);
        g.text(t.empty() ? "Point at anything to see what it does." : t, 52, 110, 12, t.empty() ? kFaint : kText, Font::Regular, Left, 860);
    }

    // ---- loading page --------------------------------------------------------------------------------------
    float splashAlpha()
    {
        if (!showSplash || splashSkip) return 0.f;
        const double t = std::chrono::duration<double>(clock::now() - start).count();
        if (t > 1.8) { showSplash = false; return 0.f; }
        return t > 1.5 ? (float)((1.8 - t) / 0.3) : 1.f;
    }
    void drawSplash(Surface& g)
    {
        const float a = splashAlpha();
        const double t = std::chrono::duration<double>(clock::now() - start).count();
        g.fillRect(0, 0, W, H, Col(0xff070b16).alpha(a));
        const float cx = W / 2.f, cy = 250, R = 110;
        g.fillCircle(cx, cy, R, Col(0xff0e1526).alpha(a));
        g.ring(cx, cy, R, 1.5f, Col(0xff34446e).alpha(a));
        for (int k = 0; k < 60; ++k)
        {
            const float ang = 6.2831853f * k / 60, r0 = R * (k % 5 ? 0.90f : 0.86f), r1 = R * 0.95f;
            g.line(cx + r0 * std::sin(ang), cy - r0 * std::cos(ang), cx + r1 * std::sin(ang), cy - r1 * std::cos(ang), 1, Col(0xff64769a).alpha(a));
        }
        const float head = (float)std::fmod(t * 4.2, 6.2831853);
        for (int i = 0; i < 30; ++i) g.arc(cx, cy, R * 0.985f, 3.5f, head - (i + 1) * 0.04f, head - i * 0.04f, kGold.alpha(a * (1 - i / 30.f)));
        const float ceil = R * 0.5f;
        g.line(cx - R * 0.62f, cy - ceil, cx + R * 0.62f, cy - ceil, 1.5f, kGold.alpha(a));
        g.line(cx - R * 0.62f, cy + ceil, cx + R * 0.62f, cy + ceil, 1.5f, kGold.alpha(a));
        for (int i = 0; i < 15; ++i)
        {
            const float u = i / 14.f, env = 0.35f + 0.65f * std::sin(3.14159f * u);
            float h = env * (0.28f + 0.72f * std::fabs(std::sin((float)(6.2831853 * (t * 1.4 - u * 0.65))))) * ceil * 1.15f;
            const bool hitc = h >= ceil; h = std::min(h, ceil);
            const float bw = R * 1.16f / 15, x = cx - R * 0.58f + i * bw + bw * 0.18f;
            g.fillRound(x, cy - h, bw * 0.64f, 2 * h, bw * 0.3f, (hitc ? kGoldHi : kText).alpha(a));
        }
        const float tw = g.textWidth("MASTER  SESSION", 46, Font::Bold);
        g.text("MASTER", cx - tw / 2, 420, 46, kText.alpha(a), Font::Bold);
        g.text("SESSION", cx - tw / 2 + g.textWidth("MASTER  ", 46, Font::Bold), 420, 46, kGold.alpha(a), Font::Light);
        g.text("PRECISION MASTERING CHAIN", cx, 470, 14, kDim.alpha(a), Font::Regular, Center);
        g.fillRound(cx - 180, 510, 360, 8, 4, Col(0xff1a2540).alpha(a));
        const float p = (float)std::fmod(t * 0.8, 1.0);
        g.clip(cx - 180, 505, 360, 18);
        g.fillRound(cx - 180 - 100 + 460 * p, 510, 100, 8, 4, kGold.alpha(a));
        g.resetClip();
        g.text("by GC Master Session", cx, 560, 12, kFaint.alpha(a), Font::Regular, Center);
    }

    // ---- state ----------------------------------------------------------------------------------------------
    struct Drag { Widget* w = nullptr; float x0 = 0, y0 = 0; double v0 = 0; bool active = false, shift = false; int p = -1, p2 = -1; } drag;
    Host host;
    std::vector<Widget> widgets;
    std::unordered_map<std::string, int> idx;
    std::vector<std::string> names;
    std::unordered_map<int, std::vector<float>> hist;
    int histPos = 0, frame = 0;
    int locals[4] = {0, 0, 0, 0};
    float mx = -1, my = -1;
    int hoverBand = -1, dragBand = -1, hoverX = -1;
    bool splashSkip = false;
    std::string hover_;
    clock::time_point start;
};

} // namespace msg
