---
title: Master Session
subtitle: Mastering suite · The complete manual
version: "VST3 (Windows, macOS, Linux) · Akai MPC · inside Roomtune · version 1.3 · December 2026"
---

# Welcome

Master Session is a complete mastering chain. It takes your finished mix and makes it ready to release: balanced,
controlled, polished and exactly as loud as the platform you're releasing on expects.

```
in > Input > EQ (6 bands + HP/LP + bass/tilt/air) > Analog character > Glue compressor > 4-band multiband
   > 3-band imager > Saturation > Exciter > Soft/Hard clipper > True-peak limiter > Output > meters
```

Press **Auto Master** and play your song, and it sets the whole chain for you. Every setting stays open for you to
fine-tune, and Undo puts it all back.

## The versions

| Version | Where it runs | How you use it |
|---|---|---|
| **VST3** | Windows, macOS and Linux | On your master bus in any VST3 host: MPC 3 software, Studio Pro, Ableton Live, FL Studio, Cubase, Reaper, Bitwig... |
| **MPC** | MPC hardware (MPC OS 3.10.1 or later) and the MPC Sample | On the MPC's master or a track, with touch pages and Q-Links |
| **Inside Roomtune** | Roomtune for Windows and iPad | On Roomtune's master: Mixer › Master › + Add effect › Mastering › Master Session |

The VST3 and Roomtune versions have the same window, described in this manual. The MPC version has the same
sound engine on six function-key pages, described in *Master Session on the MPC*. Recording the master, cover
art, titles and upload links (the Release page) need a computer, so they're on the VST3 and Roomtune versions only.

# Installing

## VST3

Easiest: run **Install on Windows.bat** or **Install on Mac.command** from the download, then rescan plug-ins in your DAW.

Or copy the whole `Master Session.vst3` folder by hand:

| System | Folder |
|---|---|
| Windows (64-bit, Intel/AMD or ARM) | `C:\Program Files\Common Files\VST3\` |
| macOS (Intel and Apple Silicon) | `~/Library/Audio/Plug-Ins/VST3/` (then run the two Terminal lines in INSTALL) |
| Linux (x86-64) | `~/.vst3/` (no plug-in window on Linux: your DAW shows its controls) |

It appears as **GC Master Session › Master Session**, an audio effect in the **Mastering** category. Put it last on
your master bus. It works on stereo and mono tracks too.

## MPC

1. Copy the folder `GC Master Session - VST - Master Session` into a folder named `VST2 Plugins` at the top of a
   USB drive or SD card.
2. On the MPC (MPC OS 3.10.1 or later): **Preferences › Enhancements (Beta)**, turn on **Enable Enhancements** and
   **External Plugin Support**.
3. Load it from External plugins on the master.

**MPC 3 desktop software:** use the VST3 version. **MPC Sample** (firmware 1.4.0 or later): turn on **MIDI Config ›
Dev Enhancements (Beta) › Custom Plug-In Support** and copy it to `VST2 Plugins` on the SD card. It runs as a
Knob FX: see *Master Session on the MPC*.

## Inside Roomtune

Nothing to install:

1. Open the **Mixer** and click **Master** on the master strip.
2. Click **+ Add effect › Mastering › Master Session (mastering suite)**. Keep it last.
3. Click **Open Master Session**.

Its settings are saved in the song. Export the song with **Menu › Export mix (WAV)**, or record the master on the
Release page.

# Quick start: master a song in a minute

1. Put Master Session last on your master.
2. On the **Auto** page, pick a **Style** for your music and **Finish for** the platform you're releasing on.
3. Press **AUTO MASTER** and play the song from the top. After 15 seconds of music it sets the whole chain.
4. Read **What it did**. Play the song and compare with **Master / Reference** or the Bypass on the Analyze page.
5. Fine-tune on the other pages if you like, then export. **Undo** puts everything back.

# The window

![The Auto page](img/ms_auto_marked.jpg)

1. **Pages**, in the order a mastering engineer works: Auto, Analyze, Ref, EQ, Tone, Dynamics, Color, Finish, Release.
2. **Preset**: 22 full-chain presets plus every preset you've saved.
3. **Save as...** saves your own. They're plain text files in **Documents\\Master Session\\Presets**, so they keep
   working in later versions.
4. **Finish**: the platform you're releasing on. It sets the loudness target and true-peak ceiling (see the table
   below).
5. **Master / Reference**: A/B with your reference track.
6. **In** and **Out** levels: drag up or down, double-click resets.
7. **Auto Master**: the big button.
8. **Style**, **Finish for**, **or Target**, and **Amount**.
9. **Quick tweaks**: the main settings of the whole chain on one page.
10. **Full-chain presets**, one click each.
11. **Meters**: short-term and integrated loudness, the highest true peak, and how far you are from the target.

Below the pages, the **tip bar** describes whatever you point at. **SIZE** makes the window 75% to 200% (it's
remembered), and **TIPS** turns the descriptions on or off.

**Mouse:** knobs drag up or down (Shift for fine steps), double-click resets, the wheel steps. On the EQ graph, drag
the points, use the wheel for Q, double-click to reset or add a band. On the glue curve, drag the threshold. On
the multiband, drag the crossovers.

## Finish: platform targets

| Platform | Target | Ceiling |  | Platform | Target | Ceiling |
|---|---|---|---|---|---|---|
| Spotify | −14 LUFS | −1 dBTP | | SoundCloud | −14 LUFS | −1 dBTP |
| Apple Music | −16 LUFS | −1 dBTP | | TikTok / Reels | −14 LUFS | −1 dBTP |
| YouTube | −14 LUFS | −1 dBTP | | CD / Download | −9 LUFS | −0.3 dBTP |
| Amazon Music | −14 LUFS | −1 dBTP | | Club / DJ | −8 LUFS | −0.3 dBTP |
| Tidal | −14 LUFS | −1 dBTP | | Podcast | −16 LUFS | −1 dBTP |
| Deezer | −15 LUFS | −1 dBTP | | Broadcast EBU / US TV | −23 / −24 LUFS | −1 / −2 dBTP |

Spotify and SoundCloud ask for −2 dBTP if a master is louder than −14 LUFS; Auto Master does that for you. TikTok,
Amazon and Deezer publish no official numbers: these are the values they're observed to use.

# The pages

## 1 · Auto

One-press mastering.

1. Pick a **Style**: Balanced, Hip-Hop, Trap, Pop, R&B, EDM, House, Rock, Acoustic, Lo-Fi, Podcast, or **Match Ref**,
   which copies the tone and loudness of your selected reference track. Then choose **Finish for** (or a **Target**).
2. Press the big button and play the song from the top.
3. It listens to 15 seconds of music (pauses are skipped) and analyses the tone, dynamics, stereo image, tempo and
   key. It sets the whole chain, then test-masters what it heard in the background, so the compressors give the
   intended gain reduction and the limiter hits the exact loudness target. That takes a few seconds.
4. **What it did** lists every change. **Undo** puts all of it back.

**Amount** sets how far it moves the tone, glue, width and colour; the loudness target is always met. **Detect
BPM / Key** shows the song's tempo and key (with its Camelot code) and changes nothing.

**Quick tweaks**: **Loudness** (how hard the limiter is driven), **Ceiling**, **Glue**, **Tilt** (darker or
brighter), **Bass**, **Air**, **Width** and **Warmth**.

**Full-chain presets**: Master Init, Streaming −14, Loud Club, Gentle Glue, Wide & Air, Vintage Tape, Hip-Hop Punch,
Broadcast −23, Pop Shine, R&B Silk, Trap Heavy, Boom Bap Dust, EDM Festival, House Groove, Rock Power, Acoustic
Natural, Jazz Open, Lo-Fi Warm, Afrobeats Bounce, Drum & Bass, Podcast Voice and Cinematic Wide.

Auto Master uses analysis and rules plus a real test-master of your audio. It is not a trained AI model.

## 2 · Analyze

![Analyze](img/ms_analyze.jpg)

- **Spectrum**: a 1/3-octave analyser. **Speed** (Fast, Medium, Slow) and **Tilt** (0, 3 or 4.5 dB per octave, so a
  balanced mix looks flat).
- **Listening**: **Compare** switches between Off, **Bypass**, and **Matched** (bypass at the same loudness, so you
  judge the processing rather than the volume). **Monitor** plays **Stereo**, **Mono**, **Side** only, or **Delta**
  (only what the chain adds).
- **Target** and **Reset**: the loudness target, and a reset for the integrated loudness, range and true-peak readouts.
- **Quality**: **Precise** (best) or **Light** (less CPU).
- **Readouts**: momentary loudness (LUFS M), loudness range (LRA), PLR and PSR (peak-to-loudness ratios),
  correlation and the highest true peak.

## 3 · Ref

![Ref](img/ms_ref.jpg)

Compare your master with up to 8 reference tracks: songs you'd like yours to sound like.

1. Press **LOAD**, or drop WAV, AIFF, MP3 or FLAC files onto the window (up to 10 minutes each). Each is analysed:
   loudness, PLR, LRA, true peak, tempo and key.
2. Click a track to select it.
3. **Master / Reference** (top bar) switches what you hear. The meters always read your master.
4. **Match loudness** plays the reference as loud as your master, so you compare tone, not volume. **Start at** picks
   the part to loop.

The graph lays your master's spectrum (cyan) over the reference's (pink), and the table compares their numbers.
Songs remember their reference files.

## 4 · EQ

![EQ](img/ms_eq.jpg)

A six-band EQ over the live spectrum, with high-pass (**HP**) and low-pass (**LP**) filters.

- Drag a point to change its frequency and gain; use the mouse wheel for its width (Q). Double-click resets it.
- **Natural** or **Linear** phase. Natural is the classic sound with little delay; Linear keeps the phase exactly
  and adds more delay.
- Each band has **Freq**, **Gain** and **Q** knobs and works on **Stereo**, **Mid** or **Side**.
- **Preset**: Flat, Clean Lows, Mud Cut, Tame Harsh, De-Box, Vocal Focus, Tight Sides, Notch 60 Hz.

## 5 · Tone

![Tone](img/ms_tone.jpg)

Broad tone shaping:

- **Filters**: **High-pass** and **Low-pass**, each with a slope (off, 6 to 48 dB per octave), a frequency and its
  own Stereo / Mid / Side choice.
- **Tonal balance**: **Bass** (with **Bass freq**), **Tilt** (with its **Pivot**), and **Air** (with **Air freq**),
  on Stereo, Mid or Side.
- **Preset**: Neutral, Warm, Bright, Smile, Vintage Dark, Modern Air, Big Low End.

The **Result** graph shows the combined curve.

## 6 · Dynamics

![Dynamics](img/ms_dynamics.jpg)

**Glue compressor**: holds the mix together. **Thresh**, **Makeup**, **Mix** (parallel compression), **Ratio**
(1.5:1 to 10:1), **Attack**, **Release** (or **Auto**, which recovers fast after hits and slowly after long
passages) and **SC HPF** (keeps the bass from driving it). Drag the curve left or right to move the threshold. The
trace shows the gain reduction over the last 5 seconds. Presets: Off, Gentle 1.5:1, Bus Glue 2:1, Punchy 4:1,
Dense, Parallel, Transparent.

**Multiband**: four bands (**Low**, **Lo-Mid**, **Hi-Mid**, **High**). Drag the lines to move the crossovers, click a band
to set its **Thresh**, **Ratio** and **Gain**; **Attack** and **Release** are shared. Bars show each band's gain
reduction. Presets: Off, Gentle Control, Tame Low End, De-Harsh, De-Ess Top, Broadcast.

## 7 · Color

![Color](img/ms_color.jpg)

**Analog**: the sound of hardware: **Console**, **Tape**, **Tube** or **Iron**, with **Drive** and **Color**.

**Saturation**: **Tape**, **Tube** or **Transistor**, with **Drive** and **Mix**.

**Exciter**: adds harmonics to the top end: **Even**, **Blend** or **Odd**, with **Excite** and **Excite freq**.

**Clipper**: **Soft** or **Hard**, with **Drive** and **Ceiling**: shaves the loudest peaks before the limiter.

**Stereo image**: three bands (**Low**, **Mid**, **High**) with their width and crossovers (**X Low**, **X High**).
**Mono bass** keeps the low end in the middle (below 60 to 250 Hz), and **Phase safe** stops widening before the
mix would sound hollow in mono. The **correlation** meter shows how well the master plays in mono (+1 is mono, 0 is
very wide, below 0 is trouble).

Presets: Clean, Subtle Console, Warm Tape, Tube Glow, Iron Weight, Air Sparkle, Loud Clip, Full Analog (colour),
and Neutral, Mono Bass, Wide Top, Big Stereo, Focused, Mono Check (image).

## 8 · Finish

![Finish](img/ms_finish.jpg)

**True-peak limiter**: the last stage. **Gain** (how hard it's pushed: more is louder), **Ceiling** (the highest
peak), **Release**, **Link** (stereo link) and **True peak** on or off. **Algorithm**: **Clean** (transparent),
**Punchy**, **Dense** or **Loud**. Presets: Transparent, Streaming, Punchy, Loud & Dense, Club Hot, Broadcast.

**Final check**: integrated loudness, how far you are from the target, the highest true peak, loudness range, PLR
and PSR. Aim for your target with a few dB of PLR left, so the song still has punch.

## 9 · Release

![Release](img/ms_release.jpg)

Everything for putting the song out (VST3 and Roomtune):

1. **Record the master**: press the red button and play the song from the start. It writes a 24-bit WAV of exactly
   what the master puts out, trims the silence, and stops by itself after 4 seconds of silence. It's saved in
   **Music\\Master Session**; **Open folder** shows it.
2. **Cover art**: generated from your song. The key picks the colours, the tempo sets the rhythm of the pattern and
   the sound shapes it. Choose one of four styles; **New design** makes another and **Title on cover** shows or hides
   the title. **Save cover** writes a 3000 × 3000 PNG and JPG, the size Spotify, Apple Music and distributors ask for.
3. **Title & description**: suggestions built from the style, tempo, key and mood, with hashtags. **New** gives
   another, **Copy** puts it on the clipboard for your upload form.
4. **Upload & release**: opens YouTube Studio, TikTok, Instagram, SoundCloud, Bandcamp, DistroKid, TuneCore,
   CD Baby, Spotify for Artists or Apple Music for Artists in your browser. Sign in there and add the WAV and cover.

The cover is generative design from your audio, and the titles are rule-based: neither uses an AI service. Master
Session can't upload for you, because each platform only lets apps it has approved post to it, and Spotify, Apple
Music and Amazon only take music through distributors.

# Master Session on the MPC

The MPC version has the same sound engine, the same presets and Auto Master, on six function-key pages. Press a
function key again to go through its sub-pages.

| Key | Step | Pages |
|---|---|---|
| F1 | Start & listen | **AUTO** (Auto Master, style, platform, amount, quick tweaks, undo, BPM/key) › **REF** › **ANALYZE** › **SPECTRUM** |
| F2 | Fix | **EQ** (the EQ curve over the spectrum) › **BANDS 1-4** › **BANDS 5-6** |
| F3 | Tone | **TONE** (HP/LP, bass, tilt, air, EQ and Tone presets) |
| F4 | Dynamics | **GLUE** (gain reduction meter and trace) › **MULTI** › **MB SET** (crossovers, timing) |
| F5 | Character & stereo | **COLOR** (analog, saturation, exciter, clipper) › **IMAGE** (widths, mono bass, phase safe, correlation) |
| F6 | Finish | **LIMIT** › **FINAL** (overview) › **PRESETS** (your 8 user slots, platform) |

**On the EQ page**, the 16 Q-Links shape the curve directly:

| Q-Link row | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| top | B1 Freq | B2 Freq | B3 Freq | B4 Freq |
| 2nd | B1 Gain | B2 Gain | B3 Gain | B4 Gain |
| 3rd | B5 Freq | B6 Freq | HP Freq | LP Freq |
| bottom | B5 Gain | B6 Gain | B1 Q | B4 Q |

**Tips**: when you touch or move a control, a one-line description appears at the top of the screen. Turn them off
with **Tips** on the ANALYZE page.

**Reference tracks**: put WAV, AIFF, MP3 or FLAC files (up to 8, up to 6 minutes each) in the **References**
folder inside the plug-in's folder on your MPC drive (`GC Master Session - VST - Master Session`), then reload the
plug-in. **Ref Track** picks one, **Ref Listen** switches between your master and the reference, **Ref Match** plays
it at your master's loudness and **Ref Start** picks where it starts.

**Your presets**: on the PRESETS page pick a **User Slot**, press **Save User** to keep the current settings and
**Load User** to bring them back. They're kept in the **User Presets** folder in the plug-in's folder.

**MPC Sample** (as a Knob FX): the six knobs are

| Knob | Normal | With SHIFT |
|---|---|---|
| 1 | Loudness | Ceiling |
| 2 | Glue | Width |
| 3 | Tilt | Warmth |

Every other setting stays at the Master Init program on the MPC Sample.

# Tips

- **Mix first, master last.** Leave 3 to 6 dB of headroom on the mix (peaks around −6 dBFS), with no limiter on it.
- **Compare at the same loudness.** Use **Matched** on the Analyze page, or **Match loudness** with a reference.
  Louder always sounds "better" for a moment.
- **Check in mono.** Set Monitor to Mono for a moment. If the vocal or bass drops away, lower the width or turn on
  Phase safe.
- **Don't chase loudness.** Streaming platforms turn loud masters down. Hit the platform's target and keep the punch.
- **Latency:** Natural phase adds about 600 samples; Linear phase up to about 9,000. Your DAW (and Roomtune)
  makes up for it on playback; use Natural phase while recording.

Master Session is free (MIT licence). Built with the Steinberg VST3 SDK. VST is a registered trademark of Steinberg
Media Technologies GmbH.
