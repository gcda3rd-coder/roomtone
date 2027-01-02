---
title: Roomtune Studio Suite
subtitle: The complete manual
version: "For Roomtune Studio Suite on Windows and iPad · December 2026"
---

# Welcome

Roomtune Studio Suite (Roomtune for short; it used to be called Roomtone) is a free music studio for Windows and iPad. You can record your voice and instruments, play and
program instruments, make beats, mix with professional effects and master the finished song in one app.

Several of the author's other programs are built in:

- **Lyricore**, a complete vocal suite (tuning, clean-up, compression, colour, space, the Morph Wheel)
- **Blenda**, which plays up to four of your own instruments at once and blends them
- **Master Session**, a full mastering suite with Auto Master, reference tracks and release tools
- **Space Maker**, which carves room in one track for another, only where their frequencies clash
- **AutoSampler**, which turns your VST3 instruments and hardware synths into sampled instruments

Each of these has its own chapter in this manual. Lyricore, Blenda, Master Session and AutoSampler also
have separate manuals of their own for their stand-alone versions.

## Installing

**Windows**

1. Right-click `Roomtune-Studio-Suite-Windows.zip` and choose **Extract All**. Run Roomtune from the extracted folder, not
   from inside the zip, otherwise it can't find its Sounds and Loops folders.
2. Open the folder and run **Roomtune Studio Suite.exe**. Nothing else needs installing. Windows may warn that the app comes
   from an unknown publisher: click **More info**, then **Run anyway**.
3. The first time it runs, Roomtune offers to put its icon on your desktop and in the Start menu.

Your songs are saved in **Documents\\Roomtone** as `.roomtone` files.

**iPad**

1. Connect the iPad to your PC with a cable and open Sideloadly.
2. Drag `Roomtune-Studio-Suite.ipa` into Sideloadly, enter your Apple ID and press **Start**.
3. On the iPad: **Settings › General › VPN & Device Management ›** your Apple ID **› Trust**. On iPadOS 16 and
   later, also turn on **Settings › Privacy & Security › Developer Mode** and restart.
4. With a free Apple ID the app has to be installed again with Sideloadly every 7 days. Your songs stay on
   the iPad.

On the iPad, everything works as it does on the PC. Where this manual says **right-click**, hold your finger
still on the track, clip or pad for half a second.

## The quick tour

The first time you start Roomtune it offers a one-minute tour of the studio. You can take it again at any time
from **Menu › Tutorial**.

# The studio at a glance

![The studio, with the demo song open](img/rt_studio.jpg)

1. **Menu**: songs, sharing, Community, Auto-mix, mastering, export, audio settings, AutoSampler and the tutorial.
2. **Undo and redo** (Ctrl+Z and Ctrl+Y).
3. **Transport**: back to the start, play/stop (Space), record, loop on/off, metronome.
4. **Recording mode** (OVR). How new recordings treat what's already there: see *Recording*.
5. **Position**: bars and beats, and minutes and seconds.
6. **Tempo** in BPM. Drag it, type it, or press **Tap** (or the T key) in time with the music.
7. **Key** of the song. Loops, chords, AutoPitch and Lyricore follow it.
8. **Time signature**.
9. **Snap**: clips and notes snap to the beat grid. Hold Alt while dragging to place them freely.
10. **Add track**.
11. **Browse**: instruments, transitions and effects to drag into your song.
12. **Keys**: play the selected instrument from the computer keyboard, the on-screen keys or a MIDI keyboard.
13. **Sampler**: adds a Pads track (sample, chop and play 64 pads).
14. **Mixer**.
15. **Community**: publish songs, follow people, make songs together.
16. **A track's header**: its name, controls and effects. See *Tracks*.
17. **The ruler**. Click its lower half to move the playhead. Drag in its upper half to set the loop range, and
    click there to switch looping on or off.
18. **A clip** (a region): a recording, a loop, or notes. See *Clips*.
19. **+ Add track**, the same as the top bar's button.

The bar along the bottom shows the song's name and the most useful shortcuts.

## Shortcuts

| Key | What it does |
|---|---|
| Space | Play / stop |
| R | Arm the selected track for recording |
| Home | Back to the start |
| L | Loop on / off |
| S | Split the selected clip at the playhead |
| Delete | Delete the selected clip |
| Ctrl+D | Duplicate the selected clip |
| Alt+drag | Copy a clip as you drag it |
| T | Tap tempo |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| Ctrl+S | Save |
| Ctrl+mouse wheel | Zoom in and out |
| Shift+mouse wheel | Scroll sideways |

# Songs

## New, open and save

Everything is in the **Menu**:

![The Menu](img/rt_menu.jpg)

- **New song**, **Open...**, **Save** (Ctrl+S) and **Save as...**
- **Share as one file (for iPad / another PC)...** saves the song with every sound it uses (recordings, imported
  audio, loops, pads, sampler sounds) as one `.roomtonepack` file. Move it however is easiest (iCloud Drive,
  OneDrive, Google Drive, AirDrop, email or a USB cable), then on the other device choose **Menu › Open...**
  and pick it. It's unpacked into its own folder in Documents/Roomtone and opens ready to play.
- **Export mix (WAV)...** writes the finished song as a WAV file (what you hear: muted tracks are left out, and with a track soloed only the soloed ones).
- **Export stems (one WAV per track)...** writes each track as its own WAV file in a "<song> Stems" folder.
- **Samples dragged in**: what Roomtune does with audio you drag onto a track: **Ask each time**, **Always
  stretch to the song's tempo**, or **Never** (keep its own speed).

## Tempo, key and time signature

Set them in the top bar. Loops and audio that follow the song's tempo play at the new tempo straight away.
Loops with a key play in the song's key. Changing the key moves them to the new key without changing their tempo.

# Tracks

## Adding tracks

Click **Add track** (top bar or below the tracks):

![Add track](img/rt_addtrack.jpg)

| Track | What it's for |
|---|---|
| Voice / Audio | Recording your voice or any instrument through a microphone or audio interface, or importing audio |
| Roomtune instrument | Roomtune's own instruments: pianos, strings, brass, basses, synths, drum kits and more |
| Your VST3 / AU instrument | One of your own plug-in instruments, on its own |
| Instrument (Blenda) | Up to four of your own instruments, blended together (see *Blenda*) |
| Instrument with a starter chord part | An instrument track with a chord progression already on it |
| Drums | A drum kit with the step sequencer |
| Pads | 64 pads: sample, chop and play (see *Pads*) |
| Sampler | One sound played across the keys, or sliced onto the keys |
| Import audio file... | An audio file onto a new track |

You can also drag audio files (WAV, AIFF, FLAC, OGG or MP3) from your computer straight onto the tracks.

## The track header

![A track's header](img/rt_header.jpg)

1. **Name**. Double-click to rename it.
2. **M** mutes the track, **S** solos it (only soloed tracks play), **R** arms it for recording.
3. **Volume** fader.
4. **Pan** knob (left / right).
5. **Input** for audio tracks (which microphone or interface input it records), or the **sound** for
   instrument tracks. Click it to change the sound.
6. **FX** opens the track's effects. See *Effects*.

Audio tracks also have **MON**, which plays what comes into the track's input through the speakers, so you
hear yourself as you record. Turn it off if your interface already does that.

## The track menu

Right-click a track's header for:

- **Rename**, **Duplicate track** (a copy right below it, with its clips, sound and effects) and **Delete track**
- **Input** (audio tracks): the input it records from
- **Automation**: show a lane for the volume, pan or any knob of the track's instrument or effects, and
  **Write automation while playing**. See *Automation*.
- **Sample this instrument (make it a Roomtune sound)...** records the track's instrument note by note and adds
  it to your sounds under My Instruments.
- **Replace with Blenda (your plugins)...** turns the track into a Blenda track and keeps its notes.

# Clips

A clip is one piece of audio or notes on a track.

**The grid.** Click the snap button in the top bar (it shows the grid, such as **1/16**) to turn snapping on or
off and to choose the grid for the whole song: 1 bar, 1/2 down to 1/64, dotted and triplet. Clips snap to it, and
the piano roll, the step grid and Quantize start with it.

- **Move** a clip by dragging it, also onto another track. Hold **Alt** while dragging to copy it.
- **Trim** it by dragging its left or right edge. On a loop, drag the right edge further to repeat the loop.
- **Select** it by clicking. **S** splits it at the playhead, **Ctrl+D** duplicates it and **Delete** deletes it.
- Double-click an instrument clip to open the **piano roll**, or a drum clip to open the **step sequencer**.
- Double-click an empty part of an instrument track to make a new one-bar clip.

Right-click a clip for more:

![The clip menu (an audio clip)](img/rt_region_menu.jpg)

| Menu item | What it does |
|---|---|
| Split at playhead, Duplicate, Delete | As above |
| Effects on this clip only... | Effects that work on just this clip, not the whole track (also the **FX** button on every clip, audio or MIDI) |
| Play from here | Starts playing from where you clicked |
| Match to the song's tempo (stretch) | The clip follows the song's tempo |
| Play at its own speed | The clip stops following the song's tempo |
| Make a sampler from this audio | A new Sampler track that plays this sound (see *Sampler*) |
| Turn the melody into MIDI notes | Writes the melody as notes on a new piano track (see *Audio to MIDI*) |
| Edit notes (piano roll) | Instrument clips: opens the piano roll |
| Make the repeats / chords into notes | Turns note repeat and chord playing into real notes you can edit |
| Region settings | Gain, transpose (audio keeps its timing), fade in and out, and reverse |

# Recording

1. Choose your audio interface in **Menu › Audio settings...** (see *Audio settings*).
2. Right-click the track and pick its **Input**, then press **R** on the track to arm it.
3. Press the record button (or R with the track selected). Recording starts at the playhead.
4. Press Space to stop.

Instrument tracks record what you play on a MIDI keyboard or the Keys panel. Adding a track arms the new track
and disarms the others, so the track you just added is ready to record.

## Recording options

Click **OVR** in the top bar:

![Recording options](img/rt_record_menu.jpg)

| Option | What it does |
|---|---|
| Overdub | Records on top of what's there: both play |
| Replace | Records over what's there |
| Punch in / out | Records from the start of the loop range on the ruler |
| Punch: keep recording until I stop | On by default. The take keeps going past the range until you press Stop; the range then ends where you stopped and the playhead goes back to the pre-roll, ready for the next take. Off: recording stops at the end of the range |
| Pre-roll | Plays a little before the punch-in, so you can come in on time |
| Post-roll | Keeps playing after the punch-out |
| Auto crossfades | No clicks where takes meet |
| Low-latency monitoring | Bypasses plug-ins that add delay while you record |
| Write automation | Moving faders and knobs while playing records the moves |
| Monitoring on for tracks | Hear what you play or sing through armed tracks. On by default |
| Count-in before recording | Off, 1, 2, 4 or 8 bars of click before recording starts (works from bar 1; not part of the take) |
| Metronome | The click while playing and recording (the same as the metronome button) |
| Metronome only while recording | The click while recording, not while you just play the song |
| Metronome volume | 25 %, 50 %, 75 % or 100 % |

# Instruments

## Roomtune instruments and the browser

Click **Browse** in the top bar. The **Instruments** tab lists every instrument by type: Roomtune's own
instruments, the ones you made (My Instruments), and your plug-in instruments by their maker.

![Browse: Instruments](img/rt_browse.jpg){width=34%} ![Browse: Transitions](img/rt_browse_tr.jpg){width=34%}

- **Drag** an instrument onto a track to change its sound, or onto empty space for a new track.
  **Double-click** it to add it on a new track.
- Type in **Search instruments** to find one by name, or pick a type in **All instruments**.
- Click the **star** to make an instrument a favourite. **Favourites** shows only those.
- The **Transitions** tab has risers, downlifters, impacts, sweeps and reverse effects. Drag one onto a track at
  the change in your song. They follow the song's tempo, except one-shots like impacts.

Instruments you make with AutoSampler, or with **Sample this instrument**, are listed under **My Instruments**,
sorted by type. Roomtune works out the type from the name (for example, a name with "Brass" in it goes under
Brass). You can also choose the type in AutoSampler.

## The piano roll

Double-click an instrument clip:

![The piano roll](img/rt_pianoroll.jpg)

1. **Zoom** out and in.
2. **Grid**: the note length that notes snap to (for example 1/16).
3. **Quantize** moves the selected notes (or all of them) onto the grid.
4. **The keys**. Click one to hear it.
5. **The notes**. Click an empty spot to draw a note. Drag a note to move it, drag its right edge to change its
   length, and right-click or double-click it to delete it. Hold **Alt** to place notes off the grid.
6. **Velocity**: how hard each note is played. Drag a bar up or down.

## Playing live: the Keys panel

Click **Keys** in the top bar:

![The Keys panel](img/rt_keys.jpg)

- Play the selected instrument with your computer keyboard: the keys **A W S E D F T G Y H U J K O L P ;**
  play notes, and **Z / X** move an octave down or up. You can also click the on-screen keys or plug in a MIDI
  keyboard.
- **Repeat** repeats the note you hold at a note length you pick (1/4 to 1/64, also dotted and triplet), in time
  with the song.
- **Chord** plays a whole chord from one key: major, minor, 7th, major 7th, minor 7th, sus2, sus4, diminished,
  augmented, add9, minor add9, 6th, 9th, power chord, octaves, or **In key**, which plays the chord that fits the
  song's key on each note.
- **Velocity** sets how hard the computer keys play.

To record what you play, arm the instrument track (R) and press Record.

# Drums

**Add track › Drums** gives you a drum kit with a starter beat. Double-click the drum clip to open the step
sequencer:

![The drum step sequencer](img/rt_drums.jpg)

1. **The drums**: one row for each sound in the kit.
2. **The steps**. Click a step to add or remove a hit, or drag to paint a run. **Shift** makes an accent, **Alt**
   makes a soft (ghost) hit.
3. **Step length**: 8th, 16th, triplet or 32nd steps.
4. **Clear** removes every hit.

Change the kit with the track's sound button.

# Pads

**Add track › Pads** (or **Sampler** in the top bar) gives you 64 pads in four banks (A to D) of 16. The track's
**Open the pads** button opens them.

![The pads](img/rt_pads.jpg)

- **Sample**: pick the input (your microphone or interface), press **Sample**, make the sound and press **Stop**.
  Silence at both ends is trimmed and the sound goes on the selected pad.
- **Resample song**: the song, or its loop range, becomes a sound on the pad.
- **Load sound...**, or drag sound files onto a pad (several files fill the next pads).
- **Chop...** cuts the pad's sound onto the pads from there: at its hits, or into 8 or 16 equal parts.
- **Play** by tapping a pad (higher on the pad is louder), or with the keys 1–4, Q–R, A–F and Z–V (pad 1 is Z).
- For the selected pad: drag the white lines on its waveform to trim it, and set **Tune**, **Volume**, **Pan**,
  **Fade in** and **Fade out**. Choose **Reverse**, and how it plays: **One-shot** (plays to the end), **Hold**
  (plays while held) or **Loop**. **Choke groups** make pads cut each other off, like open and closed hi-hats.
- Right-click a pad to load, sample onto it, copy it to another pad or clear it.
- **Make a beat**: double-click the pad track's clip for a step grid with a row per pad, or arm the track, press
  Record and play the pads.
- **Tempo and key**: each pad shows the tempo and key Roomtune hears in its sound.
- **Warp** makes a pad follow the song's tempo: turn the tempo up and the sound stretches to match, at the same
  pitch. With Warp on, **Tune** changes the pitch and keeps the length.
- **Poly** lets a pad play over itself instead of cutting itself off.
- **Choose several pads**: Ctrl-click pads one by one, Shift-click a range, or right-click a pad > *Choose every
  pad in this bank* / *Choose every pad with a sound*. Changes (a choke group, Tune, Warp...) go to all of them.

Sampled sounds are saved in a **Samples** folder next to the song.

# Sampler

The Sampler turns any sound into an instrument:

- **Add track › Sampler**, then choose an audio file, or
- right-click an audio clip and choose **Make a sampler from this audio**.

Short sounds (under 1.5 seconds) play across the keys: C4 plays the sound as recorded. Longer sounds, like a
drum loop or a phrase, are cut at their hits into up to 16 slices, one per key from C2 up. Change the mode at the
top of the sampler panel: **Play across the keys**, **Slices at the hits** or **16 equal slices**. The **Tune**
knob moves the sound in semitones and shows its key and the new key.

# The mixer

Click **Mixer** in the top bar:

![The mixer](img/rt_mixer.jpg)

Every track has a fader, pan, mute and solo and a level meter, an **FX** button for its effects (it shows how many
it has) and an **Out** button: where the track plays to, the master or a bus. The **Master** strip on the right
controls the whole mix; its **FX** button opens the effects on the whole mix (Master Session goes there) and its
**Master** button masters the song.

## Bus tracks

A bus is a track other tracks play into, so one set of effects and one fader work on all of them: a drum bus,
a vocal bus, a reverb shared by several tracks. **Add track › Bus track**, or a track's **Out › New bus...**.
Send tracks to it with their **Out** button (or *Plays into* in the track menu). A bus has no clips or recording of
its own. Roomtune won't let buses play into each other in a loop.

## Delay compensation and nudge

Some effects and plug-ins delay the sound a little to do their work (a limiter that looks ahead, many VSTs).
Roomtune makes up for it by itself: every track, bus, clip effect and the master stay in time, and your VST
instruments' delay inside Blenda is lined up too.

To move a whole track a few milliseconds yourself, right-click its header > **Nudge (ms)...**: + plays it later,
- earlier, from -100 to +100 ms (double-click the slider for 0). Handy for a part that feels behind or a recording
with interface delay. It's saved with the song.

## Swing

Each instrument, drum and pad track has its own swing: right-click the track header > **Swing** (or the Swing menu
on the step grid). 50 % is straight, 75 % is full swing, on 1/8 or 1/16 notes. The notes stay where they are; the
off-beats play late, as on an MPC.

## Auto-mix

**Menu › Auto-mix** listens to each track and sets its fader so drums, bass, vocals and the other parts sit at
usual levels, and spreads the other parts left and right. Tracks are recognised by their names (drum, beat,
bass, vocal, voice...) and their vocal effects. It's a starting balance: adjust it by ear. Undo puts the faders
back.

# Effects

Click a track's **FX** button to open its effects. Every track starts with its 6-band EQ:

![The EQ](img/rt_eq.jpg)

1. **The effects chain**: the EQ, then the effects you add, in order. Each has **On** (bypass), **^ v** to move
   it and **x** to remove it. You can also drag effects up and down.
2. **The EQ graph** over the live spectrum. Drag a numbered band to change its frequency and gain (Shift for fine
   steps). Use the mouse wheel on it for its width (Q). Double-click a band to switch it on or off, Alt-click it
   for 0 dB, or click empty space to switch on the nearest band there.
3. **The band's settings**: on/off, its shape (bell, low and high shelves, low and high cut from 6 to 96 dB per
   octave, notch, band-pass, tilt), **Dynamic** mode, and whether it works on stereo, mid, side, left or right.
4. **Frequency**, **Gain** and **Q (width)** knobs for the selected band.
5. **Reset EQ** sets every band back to 0 dB.

## Adding effects

Click **+ Add effect**, or drag an effect from **Browse › Effects** onto a track or into its effects chain.

![+ Add effect](img/rt_addeffect.jpg){width=30%} ![Browse: Effects](img/rt_browse_fx.jpg){width=34%}

| Group | Effects |
|---|---|
| Vocal | AutoPitch, Lyricore vocal chain, Lyricore (full suite), Voice cleaner, Vocal rider, Mic Mod |
| Mix | Space maker (sidechain) |
| Mastering | Master Session (mastering suite), Mastering |
| Dynamics | Multiband compressor, Multiband gate, De-esser, Transient shaper, Multiband limiter |
| Tone | Stereo imager |
| Character | Multiband saturation, Lo-fi |
| Space | Reverb, Delay (tempo sync, ping-pong, tape) |
| Modulation | Chorus, Flanger, Phaser, Tremolo / auto-pan |
| Your plug-ins | Your own VST3 (Windows) and AUv3 (iPad) effects, by maker |

The multiband effects split the sound into 1 to 6 bands: drag the split lines, and click a band to set it,
with solo and bypass and a meter for each band.

To use your own plug-ins, choose **+ Add effect › Your plug-ins › Scan for plug-ins**, or **Add a VST3 folder
and scan...** if they're somewhere unusual.

## Vocal tools

**AutoPitch** pulls the voice onto the notes of the song's key (or a key and scale you pick).

- **Retune speed**: 0 ms is a hard, robotic tune, 40 ms (the default) sounds natural, higher is gentler.
- **Humanize** keeps the natural drift on long notes. **Strength** is how far notes are pulled.
- **Style Robotic** flattens vibrato for the classic effect.
- **Transpose** moves the voice in semitones, and **Formant** makes it deeper (−) or brighter (+) without
  changing the pitch.
- **Voice range**: pick Low for deep voices and High for high ones if the tracking wobbles.

It adds a short delay (about 30 ms), which Roomtune makes up for on playback and export.

**Voice cleaner** takes hiss and background noise out (**Noise reduction**; raise **Smoothness** if it sounds
watery), steady room or air-conditioner noise (**Room noise**), the echo of a bare room (**De-reverb**) and mains
hum (pick 50 or 60 Hz), and quietens the gaps (**Gate**; a depth of 0 is off).

![The voice cleaner](img/rt_voiceclean.jpg)

**Vocal rider** evens out a take like a hand on the fader: quiet lines come up and loud ones go down, towards
the **Target** level, by up to **Range** dB. **Ignore below** keeps it from lifting breaths.

**Mic Mod** makes your microphone sound like another kind. Set **Your mic** (for example an SM7B-type dynamic)
and **Sound like** (a bright studio condenser, a warm tube condenser, a ribbon, a radio voice...). **Proximity**
adds or removes the close-up bass, **Tube warmth** adds a gentle tube stage and **Low cut** removes rumble. The
curves are Roomtune's own approximations of how each kind of microphone usually sounds, not measurements of any
particular microphone.

For the full vocal suite, see *Lyricore* below.

# Space Maker

Space Maker makes room in one track for another, only in the frequencies where they clash. Use it when two
parts fight, for example guitars, keys or a pad against the vocal, or the kick against the bass.

Put it on the track that should step aside, and set **Make room for** to the track that should come through.
Whenever that track plays, the first one dips only in the frequencies the other is using at that moment. Both stay
clear without turning the backing down.

![Space Maker on the Keys track, making room for the Vocal](img/rt_space.jpg)

1. **Depth**: how far it dips.
2. **Sensitivity**: how quiet a sound can be and still make room.
3. **Attack** and **Release**: how fast it dips and comes back.
4. **Lowest** and **Highest**: limit it to a range, for example 40 to 200 Hz for kick against bass.
5. **Make room for**: the track that should come through.
6. **Mode**: **Only where they clash**, or **Whole band (ducking)**, which dips all frequencies like classic
   sidechain ducking.

**To set it up:**

1. On the track that should step aside, click **FX › + Add effect › Mix › Space maker (sidechain)**.
2. Set **Make room for** to the vocal (or whichever track should come through).
3. Play the song. Start with **Depth** at 6 dB and raise it until the vocal is clear. If the backing sounds like
   it's pumping, lower Depth or raise Release.

# Lyricore, the vocal suite

Lyricore is a complete vocal chain: pitch correction, clean-up, EQ and de-essing, two compressors, colour,
delay and reverb, and the Morph Wheel that moves the whole sound between styles. It's built into Roomtune; its own
manual covers the stand-alone and iPad versions.

**In Roomtune** there are two ways to use it, both under **+ Add effect › Vocal**:

- **Lyricore (full suite)**: Lyricore's whole screen, with every module, its presets and the Morph Wheel. Its
  effect row has **Open Lyricore**.
- **Lyricore vocal chain**: Lyricore's presets as a simple effect (preset, amount, morph, and tuning to the
  song's key), right in the effects panel.

Lyricore's Key follows the song's key in Roomtune. Its settings are saved in the song.

![Lyricore's Main page](img/ly_main_marked.jpg)

1. **Presets**. Click the name for every preset by category, or use the arrows for the next and previous one.
2. **Mode** and **Oversample**. Mode Mix works on the whole vocal. Oversample Auto runs the colour stages at a
   higher rate for a cleaner sound.
3. **Bypass** turns Lyricore off to compare, and **Gain Match** keeps the level the same when you do.
4. **Pages**: Main, Pitch, Clean-up, EQ & De-ess, Dynamics, Colour, Space and Output.
5. **The Morph Wheel**. Drag the dot towards a style (Clean, Warm, Thick, Bright, Aggressive, Airy, Vintage,
   Modern, Wide, Intimate, Radio, Hard Tune) and the whole chain moves with it.
6. **Morph** on/off, **Depth** (how far the wheel moves the settings), **Int** (intensity), **Glide** (how
   smoothly it moves), and **Morph Slot** to save positions and switch between them.
7. **Pitch display**: the note being sung and how far it is corrected.
8. **Pitch correction**: on/off, **Character**, **Key**, **Scale**, **Tune Sound** and **Retune Speed**.
9. **Quick controls** for the most-used settings on every page: input gain, compressors, drive, air, reverb, delay,
   width and output.
10. **Meters**: input and output, and the gain reduction of each compressor, the de-esser and the limiter.

See the Lyricore manual for every page and control in detail.

# Blenda, the instrument blender

Blenda plays up to four of your own instruments at once, your VST3s on Windows or AUv3s on iPad, and blends them
into one sound: layered, split across the keyboard, or morphed between with the Blend pad. It's built into
Roomtune; its own manual covers the stand-alone and VST3 versions.

**In Roomtune:** choose **Add track › Instrument (Blenda: your VST3 / AUv3 instruments, blended)**. The track's
**Open Blenda** button reopens its screen. Right-click any instrument track and choose **Replace with Blenda** to
turn it into a Blenda track and keep its notes.

![Blenda's Plugins page](img/bl_plugins_marked.jpg)

1. **Main volume**.
2. **Patch**: the four slots and all their settings. Click for your patches, or use the arrows. **SAVE** keeps it,
   **NEW** starts again.
3. **Tempo** (in Roomtune it follows the song).
4. **The four slots**. Click a slot to select it. Drop an instrument on it, or right-click it for more.
5. **The selected slot's settings**: volume, pan, transpose, reverb and delay sends, its sequencer (**SEQ**) and
   effects (**FX**), and **OPEN PLUGIN** for the instrument's own screen.
6. **Pages**: Plugins, Mix, Blend, Sequence and Effects.
7. **Find instruments**: search, filter (All, Favourites, Recently used), **ADD FOLDER...** and **SCAN FOR PLUGINS**.
8. **Your instruments**. Click one to put it in the selected slot, or drag it onto any slot. Right-click for
   favourites.
9. **Patches**: your saved patches.
10. **Blend**: switches the blend on, and the **Blend X**, **Blend Y** and **Glide** knobs.
11. **Each slot's level** in the blend.
12. **The keyboard**: click to play. Its colours show each slot's key range.

See the Blenda manual for every page in detail.

# Master Session, the mastering suite

Master Session is a complete mastering chain: EQ, analog character, glue compression, multiband compression,
stereo imaging, saturation, an exciter, a clipper and a true-peak limiter. It has Auto Master, up to eight
reference tracks, loudness targets for every platform, and release tools. Its own manual covers the VST3 and
MPC versions.

**In Roomtune:**

1. Open the **Mixer** and click **Master** on the master strip (or **FX** on the master).
2. Click **+ Add effect › Mastering › Master Session (mastering suite)**. Keep it last on the master.
3. Click **Open Master Session**.

![Master Session in Roomtune's master effects](img/rt_master_fx.jpg)

![Master Session's Auto page](img/ms_auto_marked.jpg)

1. **Pages**, in working order: Auto, Analyze, Ref, EQ, Tone, Dynamics, Color, Finish and Release.
2. **Preset**: 22 full-chain presets plus every preset you've saved.
3. **Save as...** saves your own.
4. **Finish**: the platform you're releasing on. It sets the loudness target and true-peak ceiling.
5. **Master / Reference**: switch between hearing your master and your reference track.
6. **In / Out** levels. Drag up or down; double-click resets.
7. **Auto Master**: press it, then play the song.
8. **Style**, **Finish for** (or a loudness target) and **Amount**.
9. **Quick tweaks**: loudness, ceiling, glue, tilt, bass, air, width and warmth.
10. **Full-chain presets**, one click each.
11. **Meters**: short-term and integrated loudness (LUFS), the highest true peak, and how far you are from the
    target.

**Auto Master in four steps:**

1. Pick a **Style** (Balanced, Hip-Hop, Trap, Pop, R&B, EDM, House, Rock, Acoustic, Lo-Fi, Podcast, or Match Ref,
   which copies your reference track's tone and loudness) and where you'll release it (**Finish for**).
2. Press the big button and play the song from the top.
3. It listens to 15 seconds of music (pauses are skipped), analyses the tone, dynamics, stereo image, tempo and
   key, sets the whole chain, then test-masters what it heard to hit the loudness target exactly.
4. **What it did** lists every change. Everything stays editable on the other pages, and **Undo** puts it all back.

Auto Master uses analysis and rules plus a real test-master of your audio. It is not a trained AI model.

See the Master Session manual for every page in detail.

## Simple mastering

For a quick master without Master Session, choose **Menu › Master the song**. This puts **Mastering** on the
master, after the master's own EQ:

- **Style**: Balanced, Warm, Bright, Punchy or Open.
- **Intensity**: how much of the style (tone and glue compression).
- **Loudness**: how hard the limiter is pushed. More is louder, but you lose punch past about 8 dB.
- **Ceiling**: the highest peak in the export. −1 dB is safe for streaming.
- **Width**: narrower or wider stereo.

The master fader comes after mastering. The first time you add Mastering it goes from −3 dB to 0 dB, so the
Ceiling is the true peak of your export. Leave it at 0 dB when mastering.

# AutoSampler

AutoSampler turns your VST3 instruments and hardware synths into sampled instruments, preset by preset, with no
clicking from you once it starts. It plays every note at each loudness you choose, records it, and saves a
ready-to-play instrument: as SFZ with FLAC samples, MPC keygroup programs, Decent Sampler presets, Maschine
sounds, and Roomtune instruments.

**In Roomtune:** **Menu › AutoSampler (sample your VST3s and hardware synths, every preset)...** opens it. Tick
**Also add each sound to Roomtune (My Instruments)** and each sound you make appears in Roomtune's instrument list
under My Instruments, sorted by type.

![AutoSampler](img/as_window.jpg)

1. **Instrument**: a VST3 or a hardware synth, the VST3 file, **Load it** and **Open its window**, **Listen on**
   (your speakers or audio interface) and **Play in real time**.
2. **MIDI instrument connection**, for hardware synths: MIDI out, audio in and MIDI channel.
3. **Notes**: the range, how far apart the samples are, the loudness layers, how long each note is held and
   rings, mono or stereo, auto-loop, and **Fill in every key**.
4. **Presets**: which sounds to sample and how it changes between them.
5. **Names and output**: the instrument name and its type in Roomtune.
6. **The sounds** you added from the plug-in's window.
7. **Save to** and the extra formats.
8. **Start sampling**, **Stop**, **Test** and your saved settings.
9. **The log**: every note as it's recorded.

**To sample a VST3:**

1. **Sample**: choose **a VST3 plug-in (loaded here)**, click **Choose .vst3...** and pick it, then **Load it**.
2. Click **Open its window**. Choose a sound in the plug-in, type a name for it and click **Add current sound**.
   Repeat for every sound you want.
3. Set the **Notes** (the defaults suit most instruments) and the **Instrument name**.
4. Tick the formats you want, and **Also add each sound to Roomtune** if you want it in Roomtune.
5. Click **Start sampling**. Leave it to run.

Keep **Play in real time** ticked. Instruments that load their sounds from disk (Arturia, Kontakt and the like)
make no sound without it. Before each sound, AutoSampler plays a test note and waits up to about 20 seconds
for the instrument to load. Keep **Fill in every key** ticked too: every key gets its own sample, so notes are
the same length at every pitch.

See the AutoSampler manual for every option, the four ways to choose sounds, and hardware synths.

# More tools

## Audio to MIDI

Right-click an audio clip and choose **Turn the melody into MIDI notes**. Roomtune listens to the melody
(singing, humming, whistling, a bass line or a lead, one note at a time) and writes it as notes on a new piano
track right below, in time. Change the sound with the track's sound button, or fix notes in the piano roll.
Chords and drums can't be turned into notes this way.

## Automation

Automation makes a fader or knob move by itself as the song plays.

1. Right-click the track's header, choose **Automation**, and pick what to automate: volume, pan, or any knob of
   the track's instrument or effects. A lane appears over the track's clips.
2. Click in the lane to add points, drag them to move them, and right-click a point to delete it or clear the lane.
3. Or turn on **Write automation while playing** and move the fader or knob while the song plays: your moves are
   recorded.

**Hide automation** hides the lane again; the moves keep playing.

## Community

Click **Community** in the top bar, then sign in or create an account.

![Community](img/rt_community.jpg)

- **Publish** the song that's open. Roomtune uploads a mixdown, with a description; tick **Let people remix it** to
  share its tracks too.
- **The feed**: everyone's songs, or only the people you follow. Like, comment and follow.
- **Heat of the Day**: the most-played songs of the last 24 hours.
- **Make songs together**: add people to a song, choose who can only listen, and save versions for everyone
  (**Menu › Save a version for everyone**). Open any version as a copy.
- **Live sessions**: work on a song together at the same time.
- **Videos**: post short videos of up to 30 seconds (MP4 or MOV).
- **Block** or **report** anyone or anything that shouldn't be there.

**Back to the studio** returns to your song.

## Using an MPC or other gear

**Menu › MIDI & external gear** has the MIDI and audio ins and outs for an MPC, a drum machine or a keyboard
connected by USB. Nothing is set up by itself: turn on what you want.

- **Follow external MIDI clock**: Roomtune takes the MPC's tempo, and starts, stops and jumps when it does. On the MPC,
  turn on sending MIDI clock to the USB port.
- **Use the device as the sound card**: Roomtune plays out through the MPC, and the MPC's outputs come in as inputs:
  set an audio track's input to them and turn on **MON** to hear them, or **R** to record them.
- The MPC's pads play Roomtune's sounds and your VSTs: give a MIDI track on the MPC the computer (USB) port as its
  output; it plays the selected or armed track.
- **One MIDI channel per track**: several MPC tracks play several Roomtune tracks at once. Roomtune gives its
  instrument tracks channels 1, 2, 3...; set each MPC MIDI track to the same channel. Change a track's channel by
  right-clicking its header > **MIDI channel** (it works for any MIDI keyboard or controller too). A track with a
  channel records from that channel when armed; channels no track has keep playing the selected track.
- **New MIDI channels get their own track**: when a MIDI channel that no track has starts playing, Roomtune
  adds an instrument track for it and routes that channel there. Pick its sound or VST and play on.
- **How to connect an MPC or other gear...** lists the steps.

### An MPC template for Roomtune

Set this up once on the MPC and every new project is ready for Roomtune:

1. Start an empty project on the MPC.
2. Add a MIDI track for each Roomtune sound you want to play (+ next to the record button, Type: MIDI).
3. In each track's settings (the cog), under **MIDI Routing**, set **MIDI Output Port** to the computer (USB) port
   and **MIDI Output Channel** to 1 for the first track, 2 for the second, and so on.
4. **Menu > Preferences > MIDI / Sync**: set **Sync Output** to **MIDI Clock** and turn on **Sync** for the USB
   output port, so Roomtune follows the MPC's tempo.
5. Save it: **Menu > Save > Save Project**, with **Save as Template** ticked.
6. **Preferences > Project Load/Save**: choose the project as the **Template File** (then *New From Template*
   uses it, and **New Project Dialog** set to *Demo/Template/Recent* offers it), or set **New Project Behavior** to
   *User Auto Load Project* and pick it as the **User Auto Load File** to load it every time.

Menu names follow Akai's MPC 3.11 guide; your MPC's screens may word them a little differently.

## Audio settings

**Menu › Audio settings...** At the top you'll see what's open right now, a **Test sound** button and an input meter.

- **Type**: ASIO (audio interfaces, with the lowest delay), Windows Audio, or DirectSound. With an interface
  (Focusrite, Behringer, PreSonus...) choose ASIO and its ASIO driver.
- **No sound out?** Pick your speakers or interface under Output and press **Test sound**.
- **Input meter not moving?** Pick the input device and tick its channels. On Windows, also check **Settings ›
  Privacy & security › Microphone › Let desktop apps access your microphone**.

On the iPad, plug in an audio interface (with a USB-C or Lightning adapter) and Roomtune uses it for recording and
playback. Allow microphone access the first time you record.

# Help

**Roomtune can't find its sounds or loops.** Run it from the extracted folder, not from inside the zip.

**No sound when I record.** Check the track's input (right-click the track), that the track is armed (R), and the
input meter in Menu › Audio settings.

**I hear myself twice, or with a delay.** Turn off **MON** on the track if your audio interface already plays
what you record, or turn on **Low-latency monitoring** in the OVR menu.

**A plug-in doesn't show up.** Choose + Add effect › Your plug-ins › Scan for plug-ins, or Add a VST3 folder and scan.

**A sampled instrument from AutoSampler is silent.** Sample it again with **Play in real time** ticked.

Roomtune is free. If you'd like to support it: buymeacoffee.com/gcda3rd
