// The studio window: top bar, ruler, tracks (headers + timeline lanes), mixer.
#pragma once
#include "Studio.h"
#include "Theme.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace roomtone::ui {

juce::PropertiesFile& appSettings();
bool isFavorite (const std::string& path);      // a sound, loop or transition the user starred
void toggleFavorite (const std::string& path);

// shared view state
struct View
{
    explicit View (Studio& s) : st (s) {}
    Studio& st;
    double pps = 80;            // pixels per second
    double viewStart = 0;       // seconds at the left edge of the lanes
    uint64_t selected = 0;      // selected region
    int selectedTrack = -1;
    bool snap = true;
    double gridBeats = 0;       // the global grid: 0 auto (beat, or bar when zoomed out), -1 a bar, else beats (0.25 = 1/16)
    std::function<void()> gridChanged;
    std::function<void()> changed;     // song changed: refresh everything
    std::function<void()> viewMoved;   // zoom / scroll changed: repaint
    std::function<void (int track)> openEq;
    std::function<void()> openMastering;
    std::function<void (int track, const std::string& kind)> dropEffect;   // an effect dropped on a track
    std::function<void (uint64_t region)> openPianoRoll;
    std::function<void (std::function<void (std::string)>)> chooseSound;   // shows the sound browser
    std::function<bool (int track)> isDrums;   // a drum-kit sound: its regions open in the step grid
    std::function<void (const LoopEntry&, int track, double at)> dropLoop;
    std::function<void (const std::string& sound, int track)> dropSound;   // a preset path or "vsti:<id>"
    std::function<void (int track)> openSampler;
    std::function<void (int track)> openSound;   // the sound editor (layers, macros, morph wheel)
    std::function<void (int track)> openPads;
    std::function<void (int track, int fx)> openEdition;   // fx < 0: the track's full Blenda
    std::function<void (const std::string& file, const std::string& name)> makeSampler;
    std::function<void (const std::string& file, const std::string& name, int mode)> makeInstrument;   // 0 one-shot across the keys, 1 slices
    std::function<void (const std::string& file, const std::string& name)> chopToNewPads;

    // what's being recorded right now, drawn as it comes in: (time, peak 0..1) per armed track
    std::map<int, std::vector<std::pair<double, float>>> liveTakes;

    double xToTime (float x) const { return viewStart + x / pps; }
    float timeToX (double t) const { return (float) ((t - viewStart) * pps); }
    double gridSeconds() const;   // beat, or bar when zoomed out
    double snapTime (double t) const;
};

class Ruler : public juce::Component
{
public:
    explicit Ruler (View& v) : view (v) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    View& view;
    double dragFrom = -1;
};

class TrackHeader : public juce::Component, public juce::DragAndDropTarget
{
public:
    TrackHeader (View&, int track);
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool dropHover = false;
    void update();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void setLevel (Level l, bool fromInput);   // the meter: the input while armed, else what the track plays
    int track;
private:
    View& view;
    juce::Label name;
    juce::TextButton mute { "M" }, solo { "S" }, arm { "R" }, eq { "FX" }, sound, input, monitor { "MON" };
    float meterL = 0, meterR = 0, holdL = 0, holdR = 0;   // 0..1
    bool meterIsInput = false;
    void showInputs();
    juce::Slider volume { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox },
                 pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    TrackInfo info;
};

class Lane : public juce::Component, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget
{
public:
    Lane (View&, int track);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragMove (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    int track;
    std::function<int (int yInParent)> trackAtY;   // which track a drag is over
    std::function<void (int track, double start, double length, bool on)> ghost;   // drag preview on other lanes
    void setGhost (double start, double length, bool on) { ghostOn = on; ghostStart = start; ghostLen = length; repaint(); }
private:
    enum class Drag { none, move, trimLeft, trimRight, autoPoint };
    // automation lane (shown over the regions when the track shows one): points, their y <-> value
    std::string autoId;
    std::vector<Studio::AutoPoint> autoPts;
    int autoDrag = -1;
    float autoY (float v) const { return 8.0f + (1.0f - v) * ((float) getHeight() - 16.0f); }
    float autoV (float y) const { return juce::jlimit (0.0f, 1.0f, 1.0f - (y - 8.0f) / juce::jmax (1.0f, (float) getHeight() - 16.0f)); }
    int autoPointAt (juce::Point<float>) const;
    void paintAutomation (juce::Graphics&);
    bool autoMouseDown (const juce::MouseEvent&);
    const Region* regionAt (float x) const;
    Drag zoneOf (const Region&, float x) const;
    void showRegionMenu (const Region&);
    View& view;
    std::vector<Region> regions;
    Drag drag = Drag::none;
    bool copying = false;   // Alt+drag: copy instead of move
    Region dragged;
    double grabOffset = 0, previewStart = 0, previewLen = 0;
    int previewTrack = -1;
    bool ghostOn = false, dropHover = false;
    double ghostStart = 0, ghostLen = 0, dropTime = 0;
    bool dropEffect = false;
    friend class TracksArea;
};

class TracksArea : public juce::Component
{
public:
    explicit TracksArea (View& v);
    void rebuild();     // track count changed
    void update();      // values changed
    void meters();      // meters and what's being recorded (about 30 times a second)
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int headerW = 230, rowH = 88;
    std::function<void()> addTrackMenu;
    void repaintAutomation() { for (auto* l : lanes) if (! l->autoId.empty()) l->repaint(); }
private:
    View& view;
    juce::OwnedArray<TrackHeader> headers;
    juce::OwnedArray<Lane> lanes;
    juce::TextButton addTrack { "+  Add track" };
};

class Playhead : public juce::Component
{
public:
    explicit Playhead (View& v) : view (v) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    View& view;
};

class MixerStrip : public juce::Component
{
public:
    MixerStrip (View&, int track);   // track -1 = master
    void update();
    void paint (juce::Graphics&) override;
    void resized() override;
    void setLevel (Level l) { level = l; repaint (meterArea); }
    int track;
private:
    View& view;
    juce::Label name;
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow },
                 pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::TextButton mute { "M" }, solo { "S" }, master { "Master" }, fx { "FX" }, out { "Out: Master" };
    juce::Rectangle<int> meterArea;
    Level level;
};

class Mixer : public juce::Component
{
public:
    explicit Mixer (View& v) : view (v) {}
    void rebuild();
    void update();
    void meters();
    void paint (juce::Graphics& g) override { g.fillAll (col::panel); }
    void resized() override;
private:
    View& view;
    juce::OwnedArray<MixerStrip> strips;
};

// a button that shows a drawn icon (and its words, if any)
struct IconButton : juce::TextButton
{
    IconButton (Icon i, const juce::String& words = {}) : juce::TextButton (words), icon (i) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    Icon icon;
    juce::Colour iconColour { col::text };
};

// "Support Roomtune": a coffee-yellow button that's easy to find
struct SupportButton : juce::Button
{
    SupportButton() : juce::Button ("Support") {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    bool compact = false;
};

// the transport display: bars.beats big, the clock under it
struct TimeDisplay : juce::Component
{
    void paint (juce::Graphics&) override;
    juce::String bars { "1.1" }, clock { "0:00.0" };
    bool playing = false, recording = false;
};

class TopBar : public juce::Component
{
public:
    explicit TopBar (View& v);
    void tapTempo();
    void update();
    void tick();   // transport display
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onMenu, onAddTrack, onToggleMixer, onRecord, onToggleKeys, onToggleLoops, onOpenSampler, onOpenCommunity, onLive;
    juce::TextButton liveButton { "LIVE" };   // shown while in a live session
    juce::Component* part (const juce::String& name);   // for the tour: "add", "rec", "play", "tempo", "menu"...
    IconButton mixerButton { Icon::mixer, "Mixer" }, keysButton { Icon::keys, "Keys" }, loopsButton { Icon::loops, "Browse" },
               samplerButton { Icon::sampler, "Sampler" }, communityButton { Icon::community, "Community" };
private:
    View& view;
    IconButton menu { Icon::menu }, undo { Icon::undo }, redo { Icon::redo }, toStart { Icon::toStart }, play { Icon::play },
               rec { Icon::record }, loop { Icon::loop }, click { Icon::metronome }, snap { Icon::snap, "Snap" }, add { Icon::plus, "Add track" };
    juce::TextButton recMode;   // overdub / replace
    juce::TextButton tap { "Tap" };   // tap tempo
    std::vector<double> taps;   // ms
    TimeDisplay time;
    SupportButton support;
    juce::Label tempo;
    juce::ComboBox key, sig, gridBox;
};

class FxPanel;
class Tour;
class PianoRoll;
class KeysPanel;
class DrumPanel;

class LoopBrowser;
class SamplerPanel;
class SoundPanel;
class LooperPanel;
class PadsPanel;
class CommunityView;
class LiveSession;

class StudioView : public juce::Component, private juce::Timer, public juce::KeyListener, public juce::DragAndDropContainer
{
public:
    explicit StudioView (Studio&);
    ~StudioView() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    bool keyStateChanged (bool isKeyDown, juce::Component*) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void newSong();
    void openSong();
    void saveSong (bool askName);
    bool confirmDiscard (std::function<void()> then);   // asks to save unsaved changes first
private:
    void timerCallback() override;
    void refresh();
    void showMenu();
    void showAddTrack();
    void exportMix();
    void exportStems();   // one WAV per track
    void chooseLibrary();
    void showSounds (std::function<void (std::string)> picked);
    void audioSettings();
    void useMpcSoundCard();
    void mpcHelp();
    void checkForMpc();
    void setUpForMpc();
    juce::uint32 lastMpcCheck = 0;
    bool mpcAsked = false;
    void updateScroll();
    void zoomAround (double factor, double atTime);
    juce::File songsFolder() const;

    Studio& st;
    View view { st };
    TopBar top { view };
    std::unique_ptr<Tour> tour;
public:
    void startTour();
    void dropSoundOn (const std::string& what, int track);
private:
    Ruler ruler { view };
    TracksArea tracks { view };
    juce::Viewport scroller;
    Playhead playhead { view };
    juce::ScrollBar hbar { false };
    Mixer mixer { view };
    bool showMixer = false;
    std::unique_ptr<FxPanel> eqPanel;   // the track's effects (EQ first)
    std::unique_ptr<PianoRoll> roll;
    std::unique_ptr<KeysPanel> keysPanel;
    std::unique_ptr<DrumPanel> drumPanel;
    std::unique_ptr<LoopBrowser> loopBrowser;
    std::unique_ptr<SamplerPanel> samplerPanel;
    std::unique_ptr<SoundPanel> soundPanel;
    void showSound (int track);
    std::unique_ptr<LooperPanel> looperPanel;
    std::unique_ptr<PadsPanel> padsPanel;
    std::unique_ptr<CommunityView> community;
    std::unique_ptr<LiveSession> live;
    void goLive (const juce::String& projectId, const juce::String& title);
    void endLive();
    void showLiveMenu();
    void showCommunity();
    void showPads (int track);
    void showLooper();
    void openMastering();
    void sharePack();
    void showSampler (int track);
    void chooseSample (std::function<void (juce::File)> picked);
    void addLoopAt (const LoopEntry&, int track, double at);
    void showDrums (uint64_t region);
    void toggleKeys (bool on);
    void showEq (int track);
    void showRoll (uint64_t region);
    void closePanels();
    int lastTrackCount = -1;
    std::unique_ptr<juce::FileChooser> chooser;
    // Blenda's and Lyricore's own screens, in their own windows
    struct EditionWindow;
    juce::OwnedArray<EditionWindow> editions;
    void showEdition (int track, int fx, const juce::String& title);
    void checkEditions();
    void closeEditions (juce::AudioProcessor* onlyThis);   // nullptr: every plug-in window
    int editionTicks = 0;
    juce::Label status;
};

} // namespace roomtone::ui
