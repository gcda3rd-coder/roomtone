// Roomtone Studio engine: a thin, testable layer over Tracktion Engine. The app, the iPad build and tests use it.
// Tracks are addressed by index (top to bottom); regions by a stable id within the song.
#pragma once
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

namespace juce { class AudioDeviceManager; }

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
};

struct Region
{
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
};

struct Level { float leftDb = -100, rightDb = -100; };

struct SoundInfo { std::string name, category, path, pack; };   // pack: "" (Blenda's sounds) or a sound pack's name

struct LoopEntry
{
    std::string name, category, path;
    double bpm = 120, beats = 8;
    int root = -1;        // key's pitch class (-1: drums, no key)
    bool minor = false;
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
    int keyRoot() const;
    bool keyMinor() const;
    void setTimeSignature (int numerator, int denominator);
    int timeSigNumerator() const;
    int timeSigDenominator() const;
    double beatsToSeconds (double beats) const;
    double secondsToBeats (double seconds) const;

    // tracks
    int addAudioTrack (const std::string& name);                        // returns track index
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
    struct SamplerInfo { std::string file; int mode = -1; double length = 0; std::vector<double> slices; };
    SamplerInfo samplerInfo (int track) const;        // mode -1: not a sampler
    void deleteTrack (int track);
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
    static std::string inputLabel (const std::vector<int>& deviceChannels);   // "Input 1 (mono)", "Inputs 1 + 2 (stereo)"
    void playTestSound();                            // a short beep on the outputs
    std::string audioDeviceSummary() const;          // the device type, devices, rate and buffer in words
    // live playing: MIDI keyboards and Roomtone's own keyboard (computer keys / on-screen) play this instrument track
    bool setLiveTrack (int track);             // -1 = none
    int liveTrack() const;
    void playNote (int pitch, int velocity);   // velocity 0 = note off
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
    bool moveRegion (uint64_t region, double newStartSeconds, int newTrack);
    bool trimRegion (uint64_t region, double newStartSeconds, double newLengthSeconds);   // changes its edges
    bool splitRegion (uint64_t region, double atSeconds);
    bool duplicateRegion (uint64_t region);   // puts a copy right after it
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
    bool isPlaying() const;
    bool isRecording() const;
    double position() const;
    void setPosition (double seconds);
    void setLoop (bool on, double startSeconds, double endSeconds);
    bool looping() const;
    double loopStart() const;
    double loopEnd() const;
    void setMetronome (bool);
    bool metronome() const;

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
    bool renderToOgg (const std::string& oggPath, double* seconds = nullptr);   // the mixdown, compressed (~1 MB a minute)
    // auto-mix: a starting balance. Each track is measured on its own and its fader set so drums, bass, vocals
    // and the other parts sit at usual levels; other parts are spread left and right. One undo step.
    // Returns a line per track that changed ("Drums: -3.1 dB, centre").
    std::vector<std::string> autoMix();

    juce::AudioDeviceManager& audioDevices();     // for the audio settings dialog

    std::function<void()> onChange;   // fires (on the message thread) after the song changes

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace roomtone
