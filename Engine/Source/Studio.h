// Roomtone Studio engine: a thin, testable layer over Tracktion Engine. The app, the iPad build and tests use it.
// Tracks are addressed by index (top to bottom); regions by a stable id within the song.
#pragma once
#include "AudioAnalysis.h"
#include "LivePlayPlugin.h"
#include <juce_data_structures/juce_data_structures.h>
#include <utility>
#include "roomtone/fx/Eq6.h"
#include "FxKinds.h"
#include "PadSettings.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace juce { class AudioDeviceManager; class MidiMessage; }

namespace juce { class AudioProcessor; }

namespace roomtone {

struct Note { int pitch; double startBeat; double lengthBeats; int velocity = 100; };

struct TrackInfo
{
    std::string name;
    uint32_t colour = 0xff8a7cf0;   // ARGB
    bool instrument = false;
    float volumeDb = 0, pan = 0;
    bool mute = false, solo = false, armed = false;
    bool bus = false;    // a bus: no clips of its own, other tracks play into it (its effects work on all of them)
    int output = -1;     // where the track plays to: -1 the master, else the index of a bus track
};

struct Region
{
    // what the audio is, when Roomtone has looked (dragged in, or asked): keyRoot -1 / note -1 = not known
    uint64_t id = 0;
    int track = 0;
    std::string name;
    double start = 0, length = 0;   // seconds on the timeline
    double offset = 0;              // seconds into the source file (audio)
    bool midi = false;
    std::string file;               // audio source file
    uint32_t colour = 0;            // 0 = use the track's colour
    float gainDb = 0, transpose = 0;   // transpose: semitones (audio keeps its timing)
    double fadeIn = 0, fadeOut = 0;    // seconds (audio)
    bool reversed = false;             // audio
    double rate = 1;                   // seconds of the source per second of the timeline (loops follow the tempo)
    double loopLength = 0;             // a loop: its length in the source (seconds); it repeats; 0 = plays once
    int keyRoot = -1; bool minor = false; int note = -1;   // audio: its key (or a one-shot's note), as recorded
    double bpm = 0;                    // audio matched to the song's tempo: its own tempo (0 = plays at its own speed)
};

struct Level { float leftDb = -100, rightDb = -100; };

struct SoundInfo { std::string name, category, path, pack; };   // pack: "" (Blenda's sounds) or a sound pack's name

struct LoopEntry
{
    std::string name, category, path;
    double bpm = 120, beats = 8;
    int root = -1;        // key's pitch class (-1: drums, no key)
    bool minor = false;
    bool transition = false;   // one of Roomtone's transitions (risers, impacts...), not a loop
    bool oneShot = false;      // plays as it is (impacts, whooshes): doesn't follow the tempo
    bool endsOnDrop = false;   // a riser / build: meant to end on the downbeat it leads into
    double seconds = 0;        // a one-shot's length
};

struct EffectInfo { std::string kind, name; bool bypassed = false; };

class Studio
{
public:
    Studio();                       // creates the engine (headless-safe; call from the message thread)
    ~Studio();

    // songs
    void newProject (const std::string& editFilePath);
    bool openProject (const std::string& editFilePath);
    bool save();
    bool saveAs (const std::string& editFilePath);
    std::string projectPath() const;
    // a song in one file, to move between devices (iPad <-> PC): the song plus every sound it uses (recordings,
    // imported audio, loops, pad and sampler sounds) in a .roomtonepack (a zip). Saves the song first.
    // compact: recordings go in as FLAC (lossless, about half the size), for sending over the internet
    bool exportPack (const std::string& packPath, int* soundsPacked = nullptr, bool compact = false);
    // unpacks a .roomtonepack into its own folder inside destFolder and opens it; returns the song's path ("" = failed)
    std::string importPack (const std::string& packPath, const std::string& destFolder);
    bool hasChanges() const;
    // small notes saved inside the song (e.g. which shared community song it is, which version it came from)
    void setSongTag (const std::string& key, const std::string& value);
    std::string songTag (const std::string& key) const;

    void setTempo (double bpm);
    double tempo() const;
    void setKey (int rootPitchClass, bool minor);
    // the song's key from what's in it: the notes of its instrument parts, and the keys found in its audio and pad sounds.
    // false when there's too little to tell
    bool detectKey (int& root, bool& minor);
    int keyRoot() const;
    bool keyMinor() const;
    void setTimeSignature (int numerator, int denominator);
    int timeSigNumerator() const;
    int timeSigDenominator() const;
    double beatsToSeconds (double beats) const;
    double secondsToBeats (double seconds) const;

    // tracks
    int addAudioTrack (const std::string& name);                        // returns track index
    int addBusTrack (const std::string& name);                          // a bus: send tracks to it with setTrackOutput
    // where a track plays to: -1 the master, or a bus track. Refused (false) if it would loop back on itself.
    bool setTrackOutput (int track, int busTrack);
    int trackOutput (int track) const;
    bool isBus (int track) const;
    // nudge a whole track later (+) or earlier (-) by milliseconds, -100..+100; 0 = off. Saved in the song, undoable.
    void setTrackNudgeMs (int track, double ms);
    double trackNudgeMs (int track) const;
    int addInstrumentTrack (const std::string& name, const std::string& soundPath = {});   // a Blenda sound (preset file)
    // Blenda: the sounds (preset .json files in <folder>/<Category>/) and the sample library they use
    static bool setSoundsFolder (const std::string& dir);
    static std::vector<SoundInfo> sounds();

    // your own plug-ins (VST3 on Windows/Mac, AU/AUv3 on Mac and iPad); the scan is shared with Blenda
    struct UserPlugin { std::string id, name, maker, format; bool instrument = false; };
    static std::vector<UserPlugin> userPlugins();
    static void scanUserPlugins (std::function<void()> done);
    static bool scanningUserPlugins();
    static std::string userPluginScanStatus();
    static void addUserPluginFolder (const std::string& path);
    static bool setSampleLibrary (const std::string& dir);   // Blenda's library: <dir>/<Category>/*.sfz
    static std::string sampleLibrary();
    // a sound pack (Roomtone Sounds): <dir>/Instruments/<Category>/*.sfz and <dir>/Presets/<Category>/*.json.
    // Call before anything plays. True if it has sounds
    static bool addSoundPack (const std::string& dir, const std::string& name);
    // a pack whose instruments still play in songs that use them, but whose sounds aren't listed for new tracks
    static bool addHiddenSoundPack (const std::string& dir);
    static void setListBlendaSounds (bool);   // false: only the packs' sounds are listed (Blenda's own still play in old songs)
    static std::vector<std::string> soundPacks();   // the folders added
    // loops: <folder>/loops.json lists them. A loop placed in a song follows its tempo, and (if it has a key) its key
    static bool setLoopsFolder (const std::string& dir);
    static bool setTransitionsFolder (const std::string& dir);   // <dir>/transitions.json: listed with the loops
    static std::vector<LoopEntry> loops();
    bool addLoop (int track, const LoopEntry&, double startSeconds);   // one region; drag its end to repeat it
    bool setTrackSound (int track, const std::string& soundPath);   // one undo step
    // editing an instrument track's sound (Blenda sounds; not the sampler or full-Blenda tracks)
    bool canEditSound (int track) const;
    float soundParam (int track, const std::string& id) const;          // e.g. "l1.f.cutoff"
    float soundParamPlaying (int track, const std::string& id) const;   // with the morph wheel
    bool setSoundParam (int track, const std::string& id, float value);  // plays at once; undoable
    std::string soundLayerSource (int track, int layer) const;
    bool setSoundLayerSource (int track, int layer, const std::string& source);
    std::string soundMacroName (int track, int macro) const;
    bool soundMacroUsed (int track, int macro) const;
    std::pair<float, float> soundMorph (int track) const;
    bool setSoundMorph (int track, float x, float y);
    bool soundEdited (int track) const;
    bool resetSoundEdits (int track);
    static std::vector<std::string> sampleInstruments();   // names, for a layer's source
    // Blenda's full synth (its own screen) as an instrument track; and an instrument's sound opened in it
    int addFullBlendaTrack (const std::string& name);
    bool isFullBlendaTrack (int track) const;
    // one of your VST3 / AU instruments right on a track, without Blenda (its window: hostedEdition (track, -1))
    bool setTrackPluginInstrument (int track, const std::string& userPluginId);   // replaces the track's instrument
    bool isPluginInstrumentTrack (int track) const;
    bool openInFullBlenda (int track);   // an old Blenda-sound track becomes a Blenda host (your plugins), notes kept
    void setTrackIsDrums (int track, bool);   // a drum track: its clips open in the drum step grid
    bool trackIsDrums (int track) const;
    // a hosted edition, to show its own screen: fx < 0 = the track's full Blenda; else a "Lyricore (full suite)" effect
    juce::AudioProcessor* hostedEdition (int track, int fx);
    std::string trackSound (int track) const;                        // the sound's name ("" = not a Blenda track)
    // the sampler: an instrument track that plays one audio file across the keys, or chopped into slices on the
    // keys from C2 (36) up. mode 0 = across the keys, 1 = slices at the hits, 2 = 16 equal slices
    int addSamplerTrack (const std::string& name, const std::string& audioPath, int mode);

    // pads: a pad sampler track (64 pads in 4 banks of 16; pad n plays from note 36 + n)
    int addPadTrack (const std::string& name);
    bool isPadTrack (int track) const;
    PadSettings pad (int track, int pad) const;
    bool setPad (int track, int pad, const PadSettings&);            // one undo step per call (see beginEdit)
    bool loadPad (int track, int pad, const std::string& audioFile);   // the whole file, settings back to normal
    bool clearPad (int track, int pad);
    bool copyPad (int track, int from, int to);
    double padSeconds (int track, int pad) const;
    std::vector<float> padPeaks (int track, int pad) const;          // a peak per 1/200 s
    int padLastPlayed (int track) const;
    // chops a sound onto pads from firstPad: mode 0 = at its hits (up to 16), 1 = 8 equal parts, 2 = 16 equal parts
    int chopToPads (int track, const std::string& audioFile, int firstPad, int mode);
    // one hit of a sound (a loop's first note or drum hit, say) saved on its own in the song's Samples folder, with a
    // short fade at the end: for a one-shot instrument. hit = which hit (0 = first). Returns the file ("" = none found)
    std::string oneShotFrom (const std::string& audioFile, int hit = 0);
    int countHits (const std::string& audioFile);
    // sampling: records from an audio input (index into audioInputs()) until stopSampling, which trims the
    // silence at both ends, saves it next to the song (Samples/) and puts it on the pad. Returns the file ("" = nothing)
    bool startSampling (int input);
    bool isSampling() const;
    float samplingLevel() const;   // 0..1, what's coming in while sampling
    std::string stopSampling (int track, int pad);
    // resampling: the song (the loop range if there is one, else the whole song) becomes a sound on the pad
    std::string resampleSong (int track, int pad);
    bool setSamplerMode (int track, int mode);
    bool setSamplerFile (int track, const std::string& audioPath);
    struct SamplerInfo { std::string file; int mode = -1; double length = 0; std::vector<double> slices;
                         int tune = 0;                  // semitones
                         SampleAnalysis analysis; };    // its key or note (and tempo), worked out once per file
    bool setSamplerTune (int track, int semitones);     // -24..24
    SamplerInfo samplerInfo (int track) const;        // mode -1: not a sampler
    void deleteTrack (int track);
    // "Sample this instrument": plays the track's instrument (Blenda with your VST3s, any instrument track) note by
    // note, records each one and makes a Roomtone instrument of it in My Instruments (listed with the sounds, saved
    // for every song). For your own use: commercial plug-ins' sounds stay under their makers' licences.
    struct SampleSettings
    {
        std::string name;
        int lowNote = 36, highNote = 96, step = 3;   // every 3 semitones from C2 to C7; the notes between are stretched
        int layers = 1;                              // velocity layers (1..3)
        double noteSeconds = 2.0, tailSeconds = 1.5; // held, then let ring
        bool withEffects = false;                    // the track's effects too (else just the instrument)
    };
    static void setMyInstrumentsFolder (const std::string& dir);
    static std::string myInstrumentsFolder();
    std::string sampleInstrument (int track, const SampleSettings&, std::string* error);   // the new sound's preset, "" = failed
    int duplicateTrack (int track);   // a copy right below it: its regions, sound, effects and settings ("Vocal copy"). -1 = couldn't
    int numTracks() const;
    TrackInfo trackInfo (int track) const;
    void setTrackName (int track, const std::string&);
    void setTrackColour (int track, uint32_t argb);
    void setTrackVolumeDb (int track, float db);
    void setTrackPan (int track, float pan);   // -1..1
    void setTrackMute (int track, bool);
    void setTrackSolo (int track, bool);
    bool setTrackArmed (int track, bool);      // audio track: its audio input (trackInput); instrument: MIDI inputs
    // audio inputs of the current audio device ("Input 1 + 2" ...), and which one an audio track records from
    std::vector<std::string> audioInputs() const;
    int trackInput (int track) const;              // index into audioInputs(); 0 by default
    void setTrackInput (int track, int input);      // re-arms the track on the new input if it was armed
    float inputLevel() const;                        // 0..1, the audio device's input right now (for a meter)
    Level trackInputLevel (int track);               // what the track's input is hearing (peak since the last call)
    bool trackMonitoring (int track) const;          // hear the input through the track while it's armed (default on)
    void setTrackMonitoring (int track, bool);
    // monitoring for tracks that haven't been set either way (a setting; on unless changed)
    static void setDefaultMonitoring (bool on);
    static bool defaultMonitoring();
    // what's being played into an armed instrument track while recording (shown live; end < 0 = still held)
    struct LiveNote { int pitch = 60, velocity = 100; double start = 0, end = -1; };
    std::vector<LiveNote> liveRecordedNotes (int track) const;
    double recordStartedAt() const;   // seconds, where the current recording began
    static std::string inputLabel (const std::vector<int>& deviceChannels);   // "Input 1 (mono)", "Inputs 1 + 2 (stereo)"
    void playTestSound();                            // a short beep on the outputs
    std::string audioDeviceSummary() const;          // the device type, devices, rate and buffer in words
    // live playing: MIDI keyboards and Roomtone's own keyboard (computer keys / on-screen) play this instrument track
    bool setLiveTrack (int track);             // -1 = none
    int liveTrack() const;
    void playNote (int pitch, int velocity);   // velocity 0 = note off
    // note repeat and chords on an instrument track (see LivePlayPlugin): repeat = index into divisions() + 1, 0 = off;
    // chord = index into chordTypes(), 0 = off. They play what you play (keys, MIDI keyboard) and the track's notes.
    bool setNoteRepeat (int track, int repeat);
    bool setChordType (int track, int chord);
    int noteRepeat (int track) const;
    int chordType (int track) const;
    // writes what repeat / chords play into the region's notes, and turns them off on its track (so nothing doubles)
    bool bakeLivePlay (uint64_t region);
    std::vector<std::string> midiInputs() const;
    Level trackLevel (int track);              // peak since the last call (meters)
    Level masterLevel();
    void setMasterVolumeDb (float db);
    float masterVolumeDb() const;

    // the 6-band EQ every track has
    fx::EqBand trackEqBand (int track, int band) const;
    void setTrackEqBand (int track, int band, const fx::EqBand&);   // one undo step per call (see beginEdit)
    double trackEqResponseDb (int track, double hz) const;
    double trackEqBandResponseDb (int track, int band, double hz) const;
    double trackEqRecentAudio (int track, float* out, int n) const;   // latest n mono samples after the EQ; returns rate

    // the track's effects after its EQ, in order (see FxKinds.h for the kinds and their settings)
    std::vector<EffectInfo> trackEffects (int track) const;
    static constexpr int masterTrack = -100;   // the effect calls take this for the master bus (mastering)
    // effects on one audio region only (an intro with a filter, one loop pass with reverb...): the effect calls take
    // this key in place of a track index. 0 = not an audio region. The effects move and copy with the region.
    static constexpr int firstClipKey = -1000;
    int clipEffectsKey (uint64_t region);
    int numClipEffects (uint64_t region) const;
    int addTrackEffect (int track, const std::string& kind);   // returns its index, -1 for an unknown kind; "plugin:<id>" = yours
    bool removeTrackEffect (int track, int index);
    bool moveTrackEffect (int track, int from, int to);
    bool setTrackEffectBypassed (int track, int index, bool);
    double effectParam (int track, int index, const std::string& id) const;
    void setEffectParam (int track, int index, const std::string& id, double value);
    // sidechain (Space maker): the track an effect listens to; -1 = none
    bool setEffectSidechain (int track, int index, int sourceTrack);
    int effectSidechain (int track, int index) const;
    double effectMeterDb (int track, int index, int band) const;

    // regions
    bool addAudioRegion (int track, const std::string& audioPath, double startSeconds);   // wav/aiff/flac/ogg/mp3
    bool addMidiRegion (int track, double startBeat, double lengthBeats, const std::vector<Note>& notes);
    std::vector<Region> regions (int track) const;
    std::vector<Note> regionNotes (uint64_t region) const;   // beats from the region's start, sorted by start
    int addNote (uint64_t region, const Note&);              // returns its index, -1 if not a MIDI region
    bool setNote (uint64_t region, int index, const Note&);
    bool removeNote (uint64_t region, int index);
    bool quantizeNotes (uint64_t region, double gridBeats);  // note starts to the nearest grid line
    // swing, one amount per track (MPC style): 50 = straight .. 75 = full swing, on the 1/8 or 1/16 grid.
    // The notes stay where they are; the off-beats play late (drum steps, recorded notes, pads, every MIDI clip on it).
    void setTrackSwing (int track, int percent, int gridDiv);   // gridDiv 8 or 16
    int trackSwing (int track) const;                           // 50 = off
    int trackSwingGrid (int track) const;                       // 8 or 16
    void syncSwing();                                           // new clips pick up their track's swing (cheap; call any time)
    bool moveRegion (uint64_t region, double newStartSeconds, int newTrack);
    bool trimRegion (uint64_t region, double newStartSeconds, double newLengthSeconds);   // changes its edges
    bool splitRegion (uint64_t region, double atSeconds);
    bool duplicateRegion (uint64_t region);   // puts a copy right after it
    uint64_t copyRegion (uint64_t region, double startSeconds, int track);   // a copy anywhere (Alt+drag). 0 = couldn't
    // match audio to the song's tempo: it's `bpm` and `beats` long, and from now on follows the song's tempo (it
    // stretches, keeping its pitch; transposing it keeps its timing). bpm 0 = back to its own speed
    bool warpRegion (uint64_t region, double bpm, double beats);
    void setRegionAnalysis (uint64_t region, const SampleAnalysis&);   // remembers its key / note (shown when tuning)
    static const SampleAnalysis& analysis (const std::string& audioFile);   // worked out once per file (cached)
    bool deleteRegion (uint64_t region);
    bool setRegionGain (uint64_t region, float db);
    bool setRegionFades (uint64_t region, double fadeInSeconds, double fadeOutSeconds);   // audio
    bool setRegionReversed (uint64_t region, bool);                                      // audio
    bool setRegionTranspose (uint64_t region, float semitones);
    // audio to MIDI: the melody of a sung, hummed or played (one note at a time) audio region becomes notes
    // on a new instrument track, right under it in time. Returns the new track, or -1 (nothing found).
    int audioToMidi (uint64_t region, const std::string& soundPath = {});   // audio: pitch shift; MIDI: moves the notes
    double lengthSeconds() const;
    // peaks (0..1) of an audio file at `pointsPerSecond`, for drawing waveforms (cached)
    const std::vector<float>& peaks (const std::string& audioPath, int pointsPerSecond = 200);

    // transport
    void play();
    void stop();
    void record();
    // overdub (the default): a new recording goes on top of what's on the track and both play; on an instrument track
    // the new notes join the clip they're played over (and each loop pass adds more). Off: a new recording replaces
    // what was there. Saved with the song.
    void setOverdub (bool);
    bool overdub() const;
    // punch in/out: recording happens only inside the range marked on the ruler (the loop range, which stops looping).
    // Record starts playing preRoll bars before it, so you hear the song and get into it, and stops postRoll bars
    // after it. The song keeps these.
    void setPunch (bool);
    bool punch() const;
    // open-ended punch (default on): recording starts at the punch-in and keeps going until you stop, however long the
    // take; then the range ends where you stopped. Either way, after a punch take the playhead goes back to the
    // pre-roll, ready for the next take.
    void setPunchOpenEnded (bool);
    bool punchOpenEnded() const;
    void finishPunchTake (double stoppedAt);   // what happens when a punch take stops (tick() calls it; tests)
    void setPreRoll (double bars);    // 0..4 (0.25 = a beat in 4/4)
    double preRoll() const;           // default 1
    void setPostRoll (double bars);
    double postRoll() const;          // default 1
    // auto crossfades (default on): each new recording fades in and out over a few milliseconds, and where it replaces
    // part of an older one (Replace, punch) the two crossfade over 10 ms instead of cutting, so there's no click
    void setAutoCrossfade (bool);
    bool autoCrossfade() const;
    // low-latency monitoring (default on): while you record or monitor, plug-ins that delay the sound (pitch
    // correction's look-ahead, linear-phase EQ...) are bypassed on the armed tracks, so you hear yourself with only the
    // audio device's own delay. They're back on for playback. (For zero delay, turn the track's MON off and use your
    // interface's direct monitoring.)
    void setLowLatencyMonitoring (bool);
    bool lowLatencyMonitoring() const;
    void tidyNewRecordings (const std::vector<uint64_t>& regionsThatWereThere);   // what tick() does after a recording (for tests)
    void tick();   // call often (the UI's timer): stops at the end of the post-roll and tidies up new recordings
    bool isPlaying() const;

    // MIDI channel per track: channel N of any MIDI input (an MPC's tracks, a keyboard split) always plays this track,
    // whichever track is selected; it records from there too. 0 = none (it plays when selected, like a keyboard).
    // Channels no track has keep playing the selected track.
    void setTrackMidiChannel (int track, int channel);
    int trackMidiChannel (int track) const;
    void giveTracksMidiChannels();            // instrument tracks in order get channels 1, 2, 3... (up to 16)
    std::vector<int> tracksOnMidiChannel (int channel) const;   // what an input's channel N is routed to now (tests)
    // MPC channels route themselves: notes from an MPC on a channel no track has yet make a new instrument track
    // ("MPC ch N") that channel plays from then on. onAutoTrack tells the app (to show and select it).
    void setAutoMpcChannels (bool);
    bool autoMpcChannels() const;
    std::function<void (int track, int channel)> onAutoTrack;
    void handleAutoChannelNote (int channel, const std::string& from);   // what the MIDI listener does (tests)
    bool isMpcPort (const std::string& name) const;

    // following another machine's MIDI clock (an MPC): its tempo, start, continue, stop and song position.
    // Listens on every MIDI input (the MPC's USB port included); the song's tempo follows it while on.
    void setFollowMidiClock (bool);
    bool followMidiClock() const;
    double midiClockTempo() const;            // 0 = no clock coming in
    std::string midiClockSource() const;      // the port it comes from
    void handleClockMessage (const juce::MidiMessage&, double seconds, const std::string& from);   // (tests)
    void applyMidiClock();                    // acts on what came in (the app runs it ~50 times a second)
    bool isRecording() const;
    double position() const;
    void setPosition (double seconds);
    void setLoop (bool on, double startSeconds, double endSeconds);
    bool looping() const;
    double loopStart() const;
    double loopEnd() const;
    void setMetronome (bool);
    bool metronome() const;
    // the click: only while recording, and how loud (0..1)
    void setMetronomeRecordingOnly (bool);
    bool metronomeRecordingOnly() const;
    void setMetronomeVolume (float);
    float metronomeVolume() const;
    // count-in: bars of click before recording starts (0, 1, 2, 4 or 8); works from bar 1 too.
    // The take starts where you pressed record; the count-in itself isn't recorded.
    static void setCountInBars (int);
    static int countInBars();

    // automation: a track's volume, pan and its plug-ins' knobs (Blenda's, Lyricore's, your VST3 effects') change over
    // the song along a curve of points. Values are 0..1 (the knob's range); times in seconds.
    struct AutoParam { std::string id, name, group; bool hasPoints = false; };
    struct AutoPoint { double time = 0; float value = 0; };
    std::vector<AutoParam> automationParams (int track) const;            // volume and pan first
    std::vector<AutoPoint> automation (int track, const std::string& id) const;
    int addAutomationPoint (int track, const std::string& id, double time, float value);   // its index; one undo step
    int moveAutomationPoint (int track, const std::string& id, int index, double time, float value);   // new index
    void removeAutomationPoint (int track, const std::string& id, int index);
    void clearAutomation (int track, const std::string& id);
    float automationValue (int track, const std::string& id) const;        // now (follows the curve while playing)
    std::string automationText (int track, const std::string& id, float value) const;   // "-6.0 dB", "L 20" ...
    // the lane shown over the track's regions ("" = none); saved with the song
    void showAutomation (int track, const std::string& id);
    std::string shownAutomation (int track) const;
    // writing: while playing, moving a fader, a pan knob or a plug-in's knob records its moves as points
    void setAutomationWrite (bool);
    bool automationWrite() const;

    // undo
    // live co-editing (LiveSync): the song's state tree and where the song lives
    juce::ValueTree liveState();
    std::string songFolder() const;
    void liveApplied (const juce::ValueTree& changed);   // after LiveSync changed this element: its knobs catch up
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;
    void beginEdit();   // groups the following changes into one undo step (called by each change anyway)

    bool renderTo (const std::string& wavPath);   // offline mixdown of the whole song
    // stems: one WAV per track ("01 Drums.wav"...) in the folder, with the track's own effects and level; the master's
    // effects (mastering) are left off unless withMaster. Muted tracks are skipped. Returns how many were written
    int renderStems (const std::string& folder, bool withMaster = false, std::function<void (int, int)> progress = {});
    bool renderToOgg (const std::string& oggPath, double* seconds = nullptr);   // the mixdown, compressed (~1 MB a minute)
    // auto-mix: a starting balance. Each track is measured on its own and its fader set so drums, bass, vocals
    // and the other parts sit at usual levels; other parts are spread left and right. One undo step.
    // Returns a line per track that changed ("Drums: -3.1 dB, centre").
    std::vector<std::string> autoMix();

    juce::AudioDeviceManager& audioDevices();     // for the audio settings dialog
    void* engineForTests();                       // the tracktion::Engine (tests drive a simulated audio interface)

    std::function<void()> onChange;   // fires (on the message thread) after the song changes
    // a hosted plug-in is about to go (its instrument is swapped), or with nullptr all of them (the song is closing):
    // its window must close now, while the plug-in still exists
    std::function<void (juce::AudioProcessor*)> onPluginClosing;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace roomtone
