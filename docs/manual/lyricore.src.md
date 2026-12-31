---
title: Lyricore
subtitle: Vocal Suite · The complete manual
version: "Desktop (VST3, AU, Standalone) · iPad (AUv3) · Akai MPC · inside Roomtune · December 2026"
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
| **Inside Roomtune** | Roomtune for Windows and iPad | Effects › Vocal › Lyricore (full suite) |

The desktop, iPad and Roomtune versions have the same screen, described in this manual. The MPC version uses the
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

## Inside Roomtune

Nothing to install. On a vocal track choose **FX › + Add effect › Vocal › Lyricore (full suite)**. Its effect row
has **Open Lyricore**. Lyricore's Key follows the song's key, and its settings are saved in the song. **Lyricore
vocal chain** in the same menu is a simpler version: preset, amount, morph and tuning to the song's key, right in
Roomtune's effects panel.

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

{{controls: Pitch Correction, Formant}}

## Clean-up

![Clean-up](img/ly_clean.jpg)

Fixes problems in the recording before anything else: noise, hum, room echo and harsh frequencies, and evens out
the level with the Vocal Rider.

{{controls: Noise Reduction, De-Reverb, De-Harsher, Vocal Rider}}

## EQ & De-ess

![EQ & De-ess](img/ly_eq.jpg)

A six-band EQ with low and high cut, a dynamic EQ that only works when a frequency gets too loud, and a
split-band de-esser for sharp S and T sounds. Drag the points on the graph, or use the knobs below it.

{{controls: EQ, Dynamic EQ, De-Esser}}

## Dynamics

![Dynamics](img/ly_dyn.jpg)

Two compressors: a fast **FET** compressor for punch and control, and a smooth **Optical** compressor for an even,
musical level. Run them in series or in parallel, and blend in a heavily compressed parallel bus for density.
The graphs show each compressor's curve and gain reduction.

{{controls: FET Compressor, Optical Compressor, Compression Routing, Parallel Processing}}

## Colour

![Colour](img/ly_colour.jpg)

**Saturation** adds harmonics (tube, tape and others) for warmth and presence. The **Vocal Body Shaper** adds
thickness, chest, warmth, presence, air and clarity.

{{controls: Saturation, Vocal Body Shaper}}

## Space

![Space](img/ly_space.jpg)

**Delay** and **Reverb**, plus **Smart FX Ducking**, which turns the delay and reverb down while you sing and lets
them bloom in the gaps, and **Stereo** width.

{{controls: Delay, Reverb, Smart FX Ducking, Stereo}}

## Output

![Output](img/ly_output.jpg)

The limiter, the Morph Wheel's settings and the global settings: input and output gain, Auto Input, the overall
**Vocal Amt** (how much of all the processing you hear) and **Dry/Wet**, the chain order, and **Floor Guard**.

{{controls: Output, Sound Morph Wheel, Global}}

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
