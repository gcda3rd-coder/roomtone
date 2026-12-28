---
title: Lyricore
subtitle: Vocal Suite · The complete manual
version: "Desktop (VST3, AU, Standalone) · iPad (AUv3) · Akai MPC · inside Roomtone · December 2026"
---

# Welcome

Lyricore is a complete vocal chain in one plug-in. It cleans up a recording, tunes it, shapes its tone, controls its
dynamics, adds colour and space, and finishes it with a limiter. The **Sound Morph Wheel** moves the whole chain
between vocal styles with one drag, and the **55 factory presets** start you off for rap, melodic, R&B, pop,
rock, world, voice-over, vintage and effects.

## The versions

| Version | Where it runs | How you use it |
|---|---|---|
| **Desktop** | Windows, macOS and Linux: VST3, AU (macOS) and a stand-alone app | In your DAW (FL Studio, Ableton Live, Cubase, Reaper, Studio Pro, Logic, MPC 3 software...) on a vocal track, or the stand-alone app with a microphone |
| **iPad** | iPadOS, as an AUv3 plug-in inside the Lyricore app | In GarageBand, AUM, Cubasis or Logic Pro for iPad |
| **Akai MPC** | MPC hardware (MPC OS 3.10.1 or later) and the MPC Sample | As an insert effect on the MPC, with touch pages |
| **Inside Roomtone** | Roomtone for Windows and iPad | Effects › Vocal › Lyricore (full suite) |

The desktop, iPad and Roomtone versions have the same screen, described in this manual. The MPC version uses the
same sound engine with touch pages, described in *Lyricore on the MPC*.

# Installing

## Windows and macOS

1. Copy `Lyricore.vst3` to your VST3 folder:
   - Windows: `C:\Program Files\Common Files\VST3`
   - macOS: `~/Library/Audio/Plug-Ins/VST3` (and `Lyricore.component` to `~/Library/Audio/Plug-Ins/Components` for AU)
   - Linux: `~/.vst3`
2. Rescan plug-ins in your DAW. Lyricore is an audio effect: put it on a vocal track.

The stand-alone app (`Lyricore.exe` or `Lyricore.app`) runs on its own: choose your microphone and speakers in
**Options › Audio settings** at the top of its window.

## iPad

1. On your PC, install Apple's iTunes (from apple.com, not the Microsoft Store version), plug in the iPad and tap
   **Trust** on the iPad.
2. Install Sideloadly (sideloadly.io) on the PC and open it.
3. Drag `Lyricore-iPad.ipa` onto Sideloadly, pick your iPad, type your Apple ID and click **Start**. Sideloadly
   signs the app with your Apple ID on your PC; your password goes only to Apple.
4. On the iPad: **Settings › General › VPN & Device Management ›** your Apple ID **› Trust**. On iPadOS 16 or
   later, also turn on **Settings › Privacy & Security › Developer Mode** and restart when asked.
5. Open the Lyricore app once, so iPadOS finds the plug-in. Then add Lyricore from the Audio Unit effects list on a
   vocal track in GarageBand, AUM, Cubasis or Logic Pro for iPad.

With a free Apple ID the signature lasts 7 days: after that, plug in and click Start in Sideloadly again (your
settings and presets are kept). A free Apple ID allows at most 3 sideloaded apps at once.

## Akai MPC

1. Copy the folder `Lyricore - VST - Lyricore` into a folder named `VST2 Plugins` at the top of a USB drive or SD card.
2. On the MPC (MPC OS 3.10.1 or later): **Preferences › Enhancements (Beta)**, turn on **Enable Enhancements** and
   **External Plugin Support**. Restart if asked.
3. Load Lyricore as an insert effect on a track or program. It's listed under External Plugins.

**MPC Sample** (firmware 1.4.0 or later): turn on **MIDI Config › Dev Enhancements (Beta) › Custom Plug-In
Support**, and copy the folder to `VST2 Plugins` on the microSD card in SD Card Access mode. Lyricore runs there as a
Knob FX.

## Inside Roomtone

Nothing to install. On a vocal track choose **FX › + Add effect › Vocal › Lyricore (full suite)**. Its effect row
has **Open Lyricore**. Lyricore's Key follows the song's key, and its settings are saved in the song. **Lyricore
vocal chain** in the same menu is a simpler version: preset, amount, morph and tuning to the song's key, right in
Roomtone's effects panel.

# Quick start

1. Put Lyricore on your vocal track.
2. Click the preset name at the top and pick a preset close to your style, for example **Rap › Modern Rap Lead**
   or **R&B › Silky R&B**.
3. Sing or play the vocal. On the Main page, set **Key** and **Scale** to your song's key if you want pitch
   correction, and turn on **Pitch Corr**.
4. Drag the dot on the **Morph Wheel** towards the sound you want (for example Warm, Bright or Radio). Turn
   **Morph** on first.
5. Check the meters: the input should peak around −12 to −6 dB. Use **Input Gain**, or turn on **Auto Input** on
   the Output page.

Recording through Lyricore? Set **Mode** to **Tracking** for the lowest delay while you record, then back to
**Mix** for full quality. Every setting is kept when you switch.

# The screen

![The Main page](img/ly_main_marked.jpg)

1. **Presets**. Click the name for every preset by category; use the arrows for the next and previous one.
2. **Mode** (Tracking or Mix) and **Oversample** (Auto, Off, 2x, 4x).
3. **Bypass** turns everything off to compare. **Gain Match** keeps the level the same when you bypass, so the
   comparison isn't fooled by loudness.
4. **Pages**: Main, Pitch, Clean-up, EQ & De-ess, Dynamics, Colour, Space and Output.
5. **The Sound Morph Wheel**.
6. **Morph controls**: on/off, Depth, Intensity, Glide and Morph Slot.
7. **Pitch display**: the note being sung, its frequency, and how far it's being corrected.
8. **Pitch correction**: on/off, Character, Key, Scale, Tune Sound and Retune Speed.
9. **Quick controls**: the settings you reach for most, from every page.
10. **Meters**: input and output levels, and the gain reduction of the FET and opto compressors, the de-esser and
    the limiter. Below them: Auto Input's gain, the Vocal Rider and the Floor Guard.

**Knobs:** drag up or down (hold Shift for fine steps), double-click to go back to the default, or use the mouse
wheel. **Switches:** click. Drag the corner at the bottom right to make the window bigger or smaller.

## Presets

There are 55 factory presets in 11 categories:

| Category | Presets |
|---|---|
| Rap | Modern Rap Lead, Hard Hitting Rap, Boom Bap Lead, Drill Lead, Conscious Rap, Rap Ad-Libs, Rap Doubles, Rap Hook |
| Melodic | Melodic Trap, Hard Tune Trap, Emo Rap, Robot Melody, Auto Harmony Space, Pluggnb |
| R&B | Silky R&B, 90s R&B, Neo Soul, Bedroom R&B, Gospel Lead |
| Pop | Modern Pop Lead, Pop Ballad, Bright Pop, Indie Pop, Pop Backing Vocals |
| Rock | Rock Lead, Grunge Scream, Punk Shout, Alt Rock Doubled |
| World | Afrobeats Lead, Reggaeton Lead, Dancehall Toast, EDM Topline |
| Voice | Podcast Clean, Radio Host, Audiobook, YouTube Voice-Over, Room Rescue, ASMR Whisper |
| Vintage | Vintage 60s, Lo-Fi Bedroom, Telephone, Old Radio |
| FX | Megaphone, Deep Monster, Chipmunk, Ethereal Shimmer, Cyborg, Wide Ambient Pad |
| Tracking | Tracking Monitor, Tracking Rap, Tracking Tuned |
| Basics | Clean Start, Warm And Thick, Airy Lift, Intimate Close |

Change any setting and the preset name shows **(edited)**. To keep your settings, click the preset name and choose
**Save current settings as a preset...**; they're listed under **My presets**. **Save changes to** updates one of yours.

## The Sound Morph Wheel

The wheel blends twelve vocal characters: **Clean, Warm, Thick, Bright, Aggressive, Airy, Vintage, Modern, Wide,
Intimate, Radio** and **Hard Tune**. Turn **Morph** on, then drag the dot: the direction picks which characters are
blended, and the distance from the centre is how far towards them the whole chain moves. Everything it moves stays
editable on the other pages.

- **Morph Depth**: the distance from the centre.
- **Morph Int** (intensity): scales every change the wheel makes, from 0 to 200%.
- **Morph Glide**: how smoothly the sound moves when the dot jumps.
- **Morph Slot** and **Save position...**: keep up to 8 wheel positions and switch between them (Live uses the dot).

# The pages

## Pitch

![Pitch](img/ly_pitch.jpg)

Pitch correction pulls the voice onto the notes of the key and scale you choose. **Character** sets a style for
the correction. **Tune Sound** chooses how it's done: **Modern** keeps your tone, **Natural** is a classic method that
also keeps your tone, and **Classic** is the 1997 hard-tune sound, where the voice's tone moves with the pitch.
For a hard, robotic tune, set **Retune Spd** low (0 to 10 ms). For a natural tune, use 40 ms or more and raise
**Humanize**.

| Control | Range (default) | What it does |
|---|---|---|
| **Pitch Corr** | Off / On (Off) | Pitch correction on/off |
| **Key** | C, C#, D, D#, E, F, F#, G, G#, A, A#, B (C) | Root note of the key that notes are corrected to |
| **Scale** | Chromatic, Major, Minor, Harm Min, Mel Min, Maj Pent, Min Pent, Blues, Dorian, Mixolyd, Phrygian (Chromatic) | Scale (Chromatic = every semitone) |
| **Retune Spd** | 0us to 400ms (40ms) | Retune time: 0 = instant hard tune, higher = more natural |
| **Humanize** | 0% to 100% (30%) | Lets sustained notes keep natural drift and vibrato |
| **Transition** | 0us to 500ms (60ms) | Glide time between target notes |
| **Strength** | 0% to 100% (100%) | How far toward the target pitch the voice is pulled |
| **Formant Keep** | Off / On (On) | Preserve formants when correcting (avoids chipmunk/muffled tone) |
| **Range Low** | 50Hz to 500Hz (log) (70Hz) | Lowest pitch the detector tracks |
| **Range High** | 200Hz to 1.60kHz (log) (1.00kHz) | Highest pitch the detector tracks |
| **Tune Mode** | Natural, Robotic (Natural) | Natural or robotic (stepped, vibrato-flattening) correction |
| **Character** | Natural, Modern Rap, Melodic Rap, Hard Tune, R&B, Pop, Robotic, Vintage, Deep Vocal, Bright Vocal (Natural) | Vocal-character setting: sets speed, humanize, transition and formant together |
| **MIDI Guide** | Off / On (Off) | Correct to notes from MIDI input (desktop only: MPC effects receive no MIDI) (not on the MPC) |
| **Transpose** | -12st to +12st (+0st) | Shift the corrected pitch by semitones |
| **Fine Tune** | -50ct to +50ct (+0ct) | Offset the tuning reference in cents |
| **Tune Sound** | Modern, Natural, Classic (Modern) | How the correction is made: Modern (keeps your tone, PSOLA), Natural (classic method that keeps your tone) or Classic (the 1997 hard-tune sound: the voice's tone moves with the pitch). Natural and Classic work in Mix mode; Tracking always uses Modern |
| **Formant** | Off / On (Off) | Formant shifting on/off |
| **Fmt Shift** | -12.0st to +12.0st (+0.0st) | Move formants down (deeper, bigger) or up (smaller, brighter) without changing pitch |

## Clean-up

![Clean-up](img/ly_clean.jpg)

Fixes problems in the recording before anything else: noise, hum, room echo and harsh frequencies, and evens out
the level with the Vocal Rider.

| Control | Range (default) | What it does |
|---|---|---|
| **Cleanup** | Off / On (Off) | Noise reduction, hum removal and gate |
| **Noise Red** | 0% to 100% (40%) | Broadband noise reduction depth |
| **NR Sense** | 0% to 100% (50%) | How much of the signal is treated as noise |
| **Hum Freq** | Off, 50 Hz, 60 Hz (Off) | Mains hum fundamental to remove (with harmonics) |
| **Hum Remove** | 0% to 100% (60%) | Depth of the hum notches |
| **Room Noise** | 0% to 100% (0%) | Reduction of steady room tone and air-conditioner noise |
| **NR Smooth** | 0% to 100% (50%) | Artifact control: higher = smoother, fewer watery artifacts |
| **Gate Thresh** | -80dB to -20dB (-60dB) | Downward expander threshold |
| **Gate Range** | +0.0dB to +40dB (+12dB) | Maximum gate attenuation (0 = gate off) |
| **De-Reverb** | Off / On (Off) | Reduce room reflections |
| **DeVerb Amt** | 0% to 100% (30%) | Reverb tail reduction depth |
| **DeVerb Tail** | 20ms to 500ms (log) (120ms) | Expected room decay: longer treats more of the tail as room |
| **DeVerb Sens** | 0% to 100% (50%) | How readily decaying energy is classed as reverb |
| **De-Harsh** | Off / On (Off) | Adaptive upper-mid harshness reduction |
| **Harsh Amt** | 0% to 100% (30%) | Reduction depth |
| **Harsh Focus** | 1.50kHz to 8.00kHz (log) (3.20kHz) | Centre of the region watched for harshness |
| **Harsh Sens** | 0% to 100% (50%) | How far a resonance must stand out before it is reduced |
| **Harsh Speed** | 0% to 100% (50%) | Reaction speed (higher = faster, more surgical) |
| **Vocal Rider** | Off / On (Off) | Automatic level riding |
| **Rider Mode** | Auto, Hold, Manual (Auto) | Auto rides; Hold freezes the current gain; Manual uses Rider Gain |
| **Rider Tgt** | -30dB to -6.0dB (-18dB) | Target vocal level |
| **Rider Sense** | 0% to 100% (50%) | Ignores signal below this activity level (breaths, bleed) |
| **Rider Speed** | 0% to 100% (50%) | Riding speed |
| **Rider Range** | +0.0dB to +12dB (+6.0dB) | Maximum boost or cut |
| **Rider Gain** | -12dB to +12dB (+0.0dB) | Manual override gain (Manual mode) |

## EQ & De-ess

![EQ & De-ess](img/ly_eq.jpg)

A six-band EQ with low and high cut, a dynamic EQ that only works when a frequency gets too loud, and a
split-band de-esser for sharp S and T sounds. Drag the points on the graph, or use the knobs below it.

| Control | Range (default) | What it does |
|---|---|---|
| **EQ** | Off / On (On) | Subtractive EQ section on/off (filters and four bands) |
| **Low Cut** | 20Hz to 500Hz (log) (80Hz) | High-pass filter frequency |
| **LowCut Slope** | 12 dB, 24 dB, 36 dB, 48 dB (24 dB) | High-pass slope |
| **High Cut** | 3.00kHz to 20.0kHz (log) (20.0kHz) | Low-pass filter frequency (20 kHz = off) |
| **HiCut Slope** | 12 dB, 24 dB, 36 dB, 48 dB (12 dB) | Low-pass slope |
| **B1 Type** | Bell, Lo Shelf, Hi Shelf, Notch (Lo Shelf) | Band 1 shape |
| **B1 Freq** | 20Hz to 20.0kHz (log) (120Hz) | Band 1 frequency |
| **B1 Gain** | -18dB to +18dB (+0.0dB) | Band 1 gain |
| **B1 Q** | 0.10 to 18.0 (log) (0.70) | Band 1 bandwidth |
| **B2 Type** | Bell, Lo Shelf, Hi Shelf, Notch (Bell) | Band 2 shape |
| **B2 Freq** | 20Hz to 20.0kHz (log) (350Hz) | Band 2 frequency |
| **B2 Gain** | -18dB to +18dB (+0.0dB) | Band 2 gain |
| **B2 Q** | 0.10 to 18.0 (log) (1.00) | Band 2 bandwidth |
| **B3 Type** | Bell, Lo Shelf, Hi Shelf, Notch (Bell) | Band 3 shape |
| **B3 Freq** | 20Hz to 20.0kHz (log) (2.50kHz) | Band 3 frequency |
| **B3 Gain** | -18dB to +18dB (+0.0dB) | Band 3 gain |
| **B3 Q** | 0.10 to 18.0 (log) (1.00) | Band 3 bandwidth |
| **B4 Type** | Bell, Lo Shelf, Hi Shelf, Notch (Hi Shelf) | Band 4 shape |
| **B4 Freq** | 20Hz to 20.0kHz (log) (10.0kHz) | Band 4 frequency |
| **B4 Gain** | -18dB to +18dB (+0.0dB) | Band 4 gain |
| **B4 Q** | 0.10 to 18.0 (log) (0.70) | Band 4 bandwidth |
| **B5 Type** | Bell, Lo Shelf, Hi Shelf, Notch (Bell) | Band 5 shape (not on the MPC) |
| **B5 Freq** | 20Hz to 20.0kHz (log) (700Hz) | Band 5 frequency (not on the MPC) |
| **B5 Gain** | -18dB to +18dB (+0.0dB) | Band 5 gain (not on the MPC) |
| **B5 Q** | 0.10 to 18.0 (log) (1.00) | Band 5 bandwidth (not on the MPC) |
| **B6 Type** | Bell, Lo Shelf, Hi Shelf, Notch (Bell) | Band 6 shape (not on the MPC) |
| **B6 Freq** | 20Hz to 20.0kHz (log) (5.00kHz) | Band 6 frequency (not on the MPC) |
| **B6 Gain** | -18dB to +18dB (+0.0dB) | Band 6 gain (not on the MPC) |
| **B6 Q** | 0.10 to 18.0 (log) (1.00) | Band 6 bandwidth (not on the MPC) |
| **Dynamic EQ** | Off / On (Off) | Dynamic EQ on/off |
| **DEQ1 Freq** | 40Hz to 16.0kHz (log) (300Hz) | Dynamic band 1 frequency (default: low-mid mud) |
| **DEQ1 Q** | 0.30 to 12.0 (log) (1.20) | Dynamic band 1 bandwidth |
| **DEQ1 Thresh** | -60dB to +0.0dB (-30dB) | Band level where band 1 starts acting |
| **DEQ1 Range** | -18dB to +12dB (-6.0dB) | Maximum cut (negative) or boost (positive) for band 1 |
| **DEQ2 Freq** | 40Hz to 16.0kHz (log) (3.20kHz) | Dynamic band 2 frequency (default: upper-mid bite) |
| **DEQ2 Q** | 0.30 to 12.0 (log) (2.00) | Dynamic band 2 bandwidth |
| **DEQ2 Thresh** | -60dB to +0.0dB (-30dB) | Band level where band 2 starts acting |
| **DEQ2 Range** | -18dB to +12dB (-4.0dB) | Maximum cut (negative) or boost (positive) for band 2 |
| **DEQ Attack** | 500us to 100ms (log) (5.0ms) | Dynamic EQ attack |
| **DEQ Release** | 10ms to 1.00s (log) (120ms) | Dynamic EQ release |
| **De-Esser** | Off / On (On) | De-esser on/off |
| **Lo Ess Freq** | 2.00kHz to 7.00kHz (log) (4.50kHz) | Centre of the lower sibilance band (sh, ch) |
| **Lo Ess Thr** | -60dB to +0.0dB (-28dB) | Lower band threshold |
| **Lo Ess Red** | +0.0dB to +24dB (+6.0dB) | Lower band maximum reduction |
| **Hi Ess Freq** | 5.00kHz to 14.0kHz (log) (8.00kHz) | Centre of the upper sibilance band (s, t) |
| **Hi Ess Thr** | -60dB to +0.0dB (-30dB) | Upper band threshold |
| **Hi Ess Red** | +0.0dB to +24dB (+8.0dB) | Upper band maximum reduction |
| **Ess Attack** | 100us to 20ms (log) (1.0ms) | De-esser attack |
| **Ess Release** | 10ms to 300ms (log) (60ms) | De-esser release |
| **Ess Listen** | Off, Low, High (Off) | Solo the band a detector listens to, to find the sibilance frequency by ear |

## Dynamics

![Dynamics](img/ly_dyn.jpg)

Two compressors: a fast **FET** compressor for punch and control, and a smooth **Optical** compressor for an even,
musical level. Run them in series or in parallel, and blend in a heavily compressed parallel bus for density.
The graphs show each compressor's curve and gain reduction.

| Control | Range (default) | What it does |
|---|---|---|
| **FET Comp** | Off / On (On) | FET-style compressor on/off |
| **FET Amount** | 0% to 100% (35%) | Compression amount (drive into the fixed threshold, auto-compensated) |
| **FET Input** | -12dB to +24dB (+0.0dB) | Input gain: more colour and grab |
| **FET Output** | -24dB to +24dB (+0.0dB) | Output gain |
| **FET Ratio** | 4:1, 8:1, 12:1, 20:1, All (4:1) | Ratio. All = all-buttons-in style aggressive mode |
| **FET Attack** | 20us to 800us (log) (200us) | Attack (20 us to 800 us) |
| **FET Release** | 50ms to 1.10s (log) (250ms) | Release time: how fast the FET recovers after a peak |
| **FET Mix** | 0% to 100% (100%) | Parallel blend of the FET stage |
| **Opto Comp** | Off / On (On) | Optical-style leveller on/off |
| **Opto Amount** | 0% to 100% (35%) | Peak reduction |
| **Opto Gain** | -12dB to +24dB (+0.0dB) | Makeup gain |
| **Opto Mode** | Compress, Limit (Compress) | Compress or limit |
| **Opto Mix** | 0% to 100% (100%) | Parallel blend of the opto stage |
| **Comp Route** | Serial, Parallel (Serial) | Serial = FET then Opto; Parallel = side by side, summed |
| **Parallel** | Off / On (Off) | Parallel crush bus on/off |
| **Par Blend** | 0% to 100% (25%) | Level of the parallel bus |
| **Par Crush** | 0% to 100% (60%) | Compression depth on the parallel bus |
| **Par Tone** | Dark, Neutral, Bright, Air (Neutral) | Tone of the parallel bus |
| **Par Drive** | +0.0dB to +24dB (+6.0dB) | Saturation on the parallel bus |

## Colour

![Colour](img/ly_colour.jpg)

**Saturation** adds harmonics (tube, tape and others) for warmth and presence. The **Vocal Body Shaper** adds
thickness, chest, warmth, presence, air and clarity.

| Control | Range (default) | What it does |
|---|---|---|
| **Saturation** | Off / On (On) | Saturation on/off |
| **Sat Type** | Tube, Tape, Console, Analog, Exciter, SoftClip (Tube) | Saturation character |
| **Drive** | +0.0dB to +24dB (+3.0dB) | Drive into the saturator |
| **Sat Tone** | -100% to 100% (0%) | Darker or brighter saturation |
| **Harmonics** | 0% to 100% (20%) | Upper harmonic enhancement |
| **Sat Mix** | 0% to 100% (100%) | Saturation blend |
| **Sat AutoGn** | Off / On (On) | Output compensation for drive |
| **Body Shaper** | Off / On (On) | Vocal tone and body shaping on/off |
| **Thickness** | 0% to 100% (0%) | Low-mid weight |
| **Chest** | 0% to 100% (0%) | Chest resonance |
| **Warmth** | 0% to 100% (0%) | Gentle low-mid lift with softened highs |
| **Presence** | 0% to 100% (0%) | Forward upper-mid focus |
| **Air** | 0% to 100% (0%) | High shelf air |
| **Clarity** | 0% to 100% (0%) | Cuts boxiness and lifts articulation |
| **Brightness** | 0% to 100% (0%) | Broad top-end tilt |
| **Density** | 0% to 100% (0%) | Upward compression for a denser, fuller sound |

## Space

![Space](img/ly_space.jpg)

**Delay** and **Reverb**, plus **Smart FX Ducking**, which turns the delay and reverb down while you sing and lets
them bloom in the gaps, and **Stereo** width.

| Control | Range (default) | What it does |
|---|---|---|
| **Delay** | Off / On (Off) | Delay on/off |
| **Delay Mode** | Slap, Stereo, PingPong (Stereo) | Slap, stereo or ping-pong |
| **Delay Sync** | Off / On (On) | Sync to host tempo |
| **Delay Time** | 1.0ms to 2.00s (log) (120ms) | Delay time when not synced |
| **Delay Div** | 1/32, 1/16T, 1/16, 1/16D, 1/8T, 1/8, 1/8D, 1/4T, 1/4, 1/4D, 1/2, 1/1 (1/4) | Note value when synced |
| **Feedback** | 0% to 95% (25%) | Amount of each repeat fed back into the delay |
| **Delay LoCut** | 20Hz to 2.00kHz (log) (300Hz) | High-pass in the delay path |
| **Delay HiCut** | 1.00kHz to 20.0kHz (log) (6.00kHz) | Low-pass in the delay path |
| **Delay Mix** | 0% to 100% (15%) | Delay level |
| **Delay Duck** | 0% to 100% (40%) | How far the delay is lowered while the vocal is active |
| **Delay Width** | 0% to 100% (100%) | Stereo width of the repeats |
| **Delay Wow** | 0% to 100% (0%) | Tape-style time modulation |
| **Reverb** | Off / On (Off) | Reverb on/off |
| **Reverb Type** | Room, Plate, Hall, Chamber, Ambient, Vintage, Shimmer (Plate) | Reverb algorithm |
| **Decay** | 0.20s to 12.0s (log) (1.60s) | Reverb decay time (RT60) |
| **Pre-Delay** | 0us to 250ms (30ms) | Gap before the reverb starts, keeps the vocal upfront |
| **Damping** | 0% to 100% (50%) | High-frequency damping in the tail |
| **Rev LoCut** | 20Hz to 1.00kHz (log) (200Hz) | High-pass on the reverb |
| **Rev HiCut** | 1.00kHz to 20.0kHz (log) (9.00kHz) | Low-pass on the reverb |
| **Reverb Mix** | 0% to 100% (12%) | Reverb level |
| **Reverb Duck** | 0% to 100% (40%) | How far the reverb is lowered while the vocal is active |
| **Rev Width** | 0% to 100% (100%) | Stereo width of the reverb |
| **Shimmer** | 0% to 100% (0%) | Octave-up feedback in the tail (any reverb type; Shimmer type starts high) |
| **Smart Duck** | Off / On (On) | Lower delay and reverb while the vocal is active |
| **Duck Amount** | 0% to 100% (100%) | Master scale for the delay and reverb duck depths |
| **Duck Thresh** | -60dB to +0.0dB (-30dB) | Vocal level that counts as active |
| **Duck Sense** | 0% to 100% (50%) | Detector speed and knee: higher reacts to quieter, shorter phrases |
| **Duck Rel** | 50ms to 2.00s (log) (400ms) | How quickly effects swell back between phrases |
| **Duck Mode** | Auto, Force Duck, Force Open (Auto) | Manual override: always ducked or always open |
| **Stereo** | Off / On (On) | Stereo enhancement on/off |
| **Width** | 0% to 200% (100%) | Side-signal width (100% = unchanged) |
| **Spread** | 0% to 100% (0%) | Mono-compatible decorrelated spread |
| **Mono Below** | 20Hz to 500Hz (log) (120Hz) | Everything below this stays mono |
| **Centre Lock** | 0% to 100% (100%) | Protects the lead vocal in the centre from widening |
| **Mid Gain** | -12dB to +12dB (+0.0dB) | Level of the centre (mid) signal |
| **Side Gain** | -12dB to +12dB (+0.0dB) | Level of the stereo (side) signal |
| **Mono Check** | Off / On (Off) | Monitor the output in mono |

## Output

![Output](img/ly_output.jpg)

The limiter, the Morph Wheel's settings and the global settings: input and output gain, Auto Input, the overall
**Vocal Amt** (how much of all the processing you hear) and **Dry/Wet**, the chain order, and **Floor Guard**.

| Control | Range (default) | What it does |
|---|---|---|
| **Limiter** | Off / On (On) | Output limiter on/off |
| **Ceiling** | -12dB to +0.0dB (-1.0dB) | Limiter ceiling |
| **Lim Release** | 10ms to 500ms (log) (80ms) | Limiter release |
| **Morph** | Off / On (Off) | Sound Morph Wheel on/off. In Tracking mode its Hard Tune sector tunes only while Pitch Corr is on (no added latency) |
| **Morph Angle** | 0deg to 360deg (0deg) | Position around the wheel (which characters are blended) |
| **Morph Depth** | 0% to 100% (0%) | Distance from the centre (how far toward the characters) |
| **Morph Int** | 0% to 200% (100%) | Scales every morph offset |
| **Morph Glide** | 0us to 2.00s (150ms) | Glide time when the wheel jumps |
| **Morph Slot** | Live, Slot 1, Slot 2, Slot 3, Slot 4, Slot 5, Slot 6, Slot 7, Slot 8 (Live) | Recall a saved wheel position (Live = use Angle/Depth) |
| **Meter View** | In/Out, Gain Red, Spectrum (In/Out) | Which meters the main screen shows (display only; safe for the MPC parameter-0 nudge) |
| **Mode** | Tracking, Mix (Mix) | Tracking = lowest latency and CPU; Mix = full quality. Switching keeps every setting |
| **Input Gain** | -24dB to +24dB (+0.0dB) | Gain before all processing |
| **Auto Input** | Off / On (Off) | Measures the vocal while it plays and sets the input level to about -18 dBFS RMS |
| **Output Gain** | -24dB to +24dB (+0.0dB) | Gain after all processing, before the limiter |
| **Vocal Amt** | 0% to 100% (100%) | Overall processing depth: scales every module between neutral and its setting |
| **Dry/Wet** | 0% to 100% (100%) | Latency-aligned blend of the unprocessed and processed vocal |
| **Bypass** | Off / On (Off) | Bypass everything (crossfaded, latency-aligned) |
| **Gain Match** | Off / On (On) | Level-match bypass so A/B comparisons are not fooled by loudness |
| **Oversample** | Auto, Off, 2x, 4x (Auto) | Oversampling for nonlinear stages. Auto = off in Tracking, 2x in Mix |
| **Chain Order** | Standard, Comp>EQ, Tone First, DeEss Last, Custom (Standard) | Module order. Custom = free order saved with the state (desktop editor) |
| **Floor Guard** | Off / On (On) | Keeps compression from raising background hiss and hum between phrases |

# Lyricore on the MPC

The MPC version has the same sound engine, the same presets and the Morph Wheel, on touch pages. Each page shows
up to 16 controls; turn the Q-Links or touch a control and turn the data wheel.

![The MAIN page on the MPC](img/ly_mpc_main.jpg)

| Page | What's on it |
|---|---|
| MAIN | Preset, Mode, Auto Input, Bypass, Character, Key, Scale, Pitch Corr, Retune Speed, Humanize, Vocal Amt, Dry/Wet, Input Gain, Reverb Mix, Delay Mix, Output Gain |
| MORPH | The Morph Wheel: Morph, Morph Slot, angle, depth, intensity and glide |
| PITCH, PITCH 2 | Every pitch correction and formant setting, and Tune Sound |
| CLEAN UP | Clean-up, noise reduction, hum, gate and de-reverb |
| EQ, EQ 2, DYN EQ | The EQ bands and the dynamic EQ |
| DE-ESS, HARSH | The de-esser and the de-harsher |
| COMP | The FET and optical compressors and the routing |
| COLOUR, BODY | Saturation and the Vocal Body Shaper |
| RIDER | The Vocal Rider |
| DELAY, REVERB | Delay and reverb |
| SPACE | Smart FX Ducking and stereo |
| OUTPUT | The limiter and output settings |

![The PITCH page](img/ly_mpc_pitch.jpg){width=49%} ![The DELAY page](img/ly_mpc_delay.jpg){width=49%}

The settings marked *(not on the MPC)* in the tables above are on the desktop and iPad versions only: EQ bands 5
and 6, and the custom chain order. The MPC follows the project's tempo for delay sync, and saves Lyricore's
settings with the project.

# Tips

- **Too much latency while recording?** Set Mode to **Tracking**. It skips the stages that add delay (keeping their
  settings) so you hear yourself straight away.
- **Comparing before and after:** use **Bypass** with **Gain Match** on, so louder doesn't fool you into thinking
  it's better.
- **Harsh or sibilant?** Raise **Harsh Amt** on the Clean-up page, or the de-esser's thresholds on the EQ & De-ess page.
- **Thin voice?** Try **Basics › Warm And Thick**, or the Morph Wheel towards Warm or Thick.
- **Pitch correction sounds robotic when you don't want it to?** Raise Retune Speed and Humanize, or choose Tune
  Sound **Natural**.

Lyricore is free and open-source software (GNU AGPL v3). If it helps your music, you can support it at
buymeacoffee.com/gcda3rd. Donations never unlock anything: every feature stays free for everyone.
