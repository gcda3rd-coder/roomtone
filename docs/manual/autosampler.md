---
title: AutoSampler
subtitle: The complete manual
version: "Windows app · inside Roomtone · December 2026"
---

# Welcome

AutoSampler turns your instruments into sampled instruments, on its own. Point it at a VST3 plug-in or a hardware
synth, choose the sounds, and press Start. It plays every note at each loudness you choose, records it, and saves a
ready-to-play instrument for every sound, with no clicking from you while it works.

Each sound is saved as:

- an **SFZ** instrument with **FLAC** samples, which most samplers open (always);
- an **MPC keygroup program** (`.xpm` with WAV files) for your Akai MPC (optional);
- a **Decent Sampler** preset (optional);
- a **Maschine / Maschine+** sound (optional, needs the free ConvertWithMoss);
- a **Roomtone instrument** in My Instruments (optional).

## The versions

| Version | How you get it |
|---|---|
| **Windows app** | `AutoSampler.zip`: unzip it anywhere and run **AutoSampler.exe**. Nothing to install |
| **Inside Roomtone** | **Menu › AutoSampler...** in Roomtone for Windows. It's the same app, and it can add each sound to Roomtone |

Samples you make from commercial plug-ins are for your own use. Check a plug-in's licence before you share or sell them.

# The window

![AutoSampler](img/as_window.jpg)

1. **Instrument**: what you're sampling, the plug-in, **Listen on** and **Play in real time**.
2. **MIDI instrument connection**, for hardware synths only.
3. **Notes**: which notes, how loud, how long, and mono or stereo.
4. **Presets**: which sounds to sample, and how it moves between them.
5. **Names and output**: the instrument's name, its type in Roomtone, and how many presets.
6. **The sounds you added** from the plug-in's window.
7. **Save to** and the extra formats.
8. **Start sampling**, **Stop**, **Test (no instrument)**, **Load settings...** and **Save settings...**
9. **The log**: every note as it's recorded, and a line for each finished sound.

If the window is taller than your screen, scroll the left side with the mouse wheel.

# Sampling a VST3, step by step

## 1. Load the plug-in

1. **Sample**: choose **a VST3 plug-in (loaded here)**.
2. Click **Choose .vst3...** and pick your instrument. Most are in `C:\Program Files\Common Files\VST3`.
3. Click **Load it**. Big sample-based instruments can take a minute. The line below should say **Loaded:** and the
   plug-in's name.
4. **Listen on**: choose **default speakers** or your audio interface to hear each note as it's recorded, or
   **don't listen** to sample silently. Press **Refresh devices** to list your interfaces.
5. Keep **Play in real time** ticked. Instruments that load their sounds from disk while they play (Arturia,
   Kontakt and the like) record silence without it. Untick it only for simple synths, to sample faster.

The MIDI instrument connection box is only for hardware synths: leave it empty.

## 2. Choose the sounds

The simplest way works with every plug-in:

1. Click **Open its window**. The plug-in's own screen opens beside AutoSampler, and you can drag it by its title bar.
2. Choose a sound in the plug-in, type a name for it in the box next to **Add current sound**, then click
   **Add current sound**. AutoSampler keeps everything about the sound, so your own tweaks count too.
3. Repeat for every sound you want. **Remove** drops the one you select.

The other ways are explained in *The four ways to choose sounds*.

## 3. Set the notes

| Setting | What it does |
|---|---|
| **Lowest / highest** | The range to sample. C2 to C7 covers most keys; a bass might be C1 to C4 |
| **Every** | Semitones between samples. 3 is a good balance; 1 samples every note (best, but takes longest) |
| **Loudness layers** | How hard each note is played (MIDI velocities 1 to 127), for example 64,120 for soft and loud. Add more (40,80,120) for pianos |
| **Hold / ring** | How long each note is held, then how long its tail is recorded. Use a longer ring for pads and big reverbs |
| **Channels** | **auto** saves mono for sounds with no stereo width (bass, most leads) and stereo for the rest. Or force mono or stereo |
| **Auto-loop sustained notes** | Finds a seamless loop in each held note, so notes keep sounding when you hold them in a sampler |
| **Fill in every key** | Makes a sample for every key, from an octave below your lowest note to an octave above your highest, from the nearest recorded note. The pitch is shifted with the length kept, so notes are the same length at every pitch, like the MPC's keygroups |

Keep **Fill in every key** ticked. Without it, a sampler plays the nearest recording faster for higher notes (so they
come out shorter) and slower for lower ones (so they come out longer).

## 4. Name it and choose the formats

1. **Instrument name**: for example the plug-in's name. Each sound is named "Instrument Sound", like "My Synth Warm Pad".
2. **Type in Roomtone**: the menu it's listed under in Roomtone (Pianos, Keys, Basses, Strings, Brass, Pads, Synths
   and so on). **auto (from the name)** works it out from the names.
3. **Save to**: the folder for the results (Documents\\AutoSampler unless you change it). Use **Choose folder...**
   to change it.
4. Tick the extra formats you use:
   - **Also make MPC keygroup programs**: an `.xpm` program and WAV files for your MPC.
   - **Also make Maschine / Maschine+ sounds**: needs the free ConvertWithMoss installed.
   - **Also write Decent Sampler presets**: for the free Decent Sampler plug-in.
   - **Also add each sound to Roomtone**: the sound appears in Roomtone under My Instruments. Restart Roomtone if
     it's open.

## 5. Start, and check the results

1. Click **Start sampling** and leave it to run. Before each sound it plays a test note, and if the instrument is
   still loading it waits (up to about 20 seconds) until sound comes out.
2. The log shows each note and its level, then a line like "ok Warm Pad: 42 recorded, 170 samples in all" when a
   sound is done.
3. **Stop** ends it at any time. Sounds already finished are kept.

**Do a quick test first:** add one sound and set the notes to C3–C5. It takes about a minute. Play the result before
starting a long run.

## Where the files go

Inside your Save to folder, one folder per instrument:

| Inside `AutoSampler\My Synth\` | What it is |
|---|---|
| `Warm Pad.sfz` and the `Warm Pad` folder | The instrument and its FLAC samples (keep them together) |
| `Warm Pad.dspreset` | Decent Sampler preset, if ticked |
| `MPC\Warm Pad\` | MPC keygroup program (`.xpm`) and its WAV files, if ticked |
| `Maschine\` | Maschine sounds, if ticked |

**Save settings...** keeps the whole setup, the sound list included, so next time you just load it and press Start.
AutoSampler also remembers your last settings by itself.

**Test (no instrument)** runs the whole process with a test tone instead of an instrument, to check the folders and
formats.

# The four ways to choose sounds

**Sounds to sample** (in the Presets box) decides which sounds AutoSampler goes through.

| Choice | What it does | Best for |
|---|---|---|
| **Sounds I added from its window** | Plays back a list of sounds you picked yourself | Any plug-in, including ones that ignore program changes (most Arturia ones) |
| **.vstpreset files in a folder** | Loads each preset file in a folder | Plug-ins whose presets are saved as .vstpreset files |
| **MIDI program changes / screen** | Steps through presets on its own, by program number | Long preset lists you don't want to add one by one |
| **Just the current sound** | Samples only the sound showing now | One sound, quick tests |

**1. Sounds I added from its window.** See *Choose the sounds* above. It switches to this by itself when you add a
sound. AutoSampler loads each saved sound back into the plug-in and records it.

**2. .vstpreset files in a folder.** Click **Choose preset folder...** and pick the folder with the `.vstpreset`
files. The log says how many it found; if it says 0, the plug-in doesn't keep .vstpreset files there, so use choice 1.
Each sound is named after its file.

**3. MIDI program changes.** AutoSampler sends preset numbers 0, 1, 2... straight to the plug-in:

1. **Change presets by**: **MIDI program change**.
2. **First program / bank**: the number of the first preset, usually 0. Leave bank empty unless the synth uses banks.
3. **Wait after change**: seconds for the new sound to load. Raise it to 3 to 5 for big sample-based instruments.
4. **How many presets** (in Names and output): how many to step through, or type names one per line in **Preset
   names**.

Many VST3s ignore program changes, and then every preset sounds the same. Try 2 presets first and listen.

**4. Just the current sound.** Records only the sound showing in the plug-in; it's saved under the Instrument name.

# Hardware synths

AutoSampler can sample a synth or keyboard connected to your computer: it plays the notes over MIDI and records the
synth's audio through your audio interface.

1. **Sample**: choose **a hardware synth or MIDI instrument (MIDI out + audio in)**.
2. Connect the synth's MIDI in to your computer (USB or a MIDI interface), and its audio outputs to your audio
   interface's inputs.
3. Press **Refresh devices**, then choose the **MIDI out** (the synth), the **Audio in** (your interface) and the
   synth's **MIDI channel**.
4. Choose the sounds: **MIDI program changes** (most synths respond to them), or one of the screen options below.
5. Set the notes and names as for a VST3, and press **Start sampling**.

## Changing presets on the screen

Some synths only change presets from their own editor app on your computer. AutoSampler can press a key or click
the editor's "next preset" button for you. These options appear only for hardware synths.

![Presets and the Ready check (hardware synths)](img/as_hw_presets.jpg)

1. **Change presets by**: MIDI program change, **a key press** or **a mouse click**.
2. **Key**: the key to press, for example `right`, `pagedown` or `ctrl+right`.
3. **Click at x / y**: click **Pick**, then within 3 seconds point the mouse at the editor's next-preset button and
   hold still.
4. **Focus window x / y**: **Pick** an empty spot on the editor's window. It's clicked first so the key or click goes to the editor.
5. **First program / bank**: for program changes.
6. **Wait after change**: seconds for the new preset to load.
7. **Ready check**: tick **Wait for a pixel before sampling each preset**, **Pick** a spot on the screen that
   changes when a new preset loads (the preset's name is good), keep **Wait until** on **it changes**, and
   **Give up after** 15 seconds. AutoSampler then waits for the new sound before it records.

Choose the first preset yourself before pressing Start: that sound is recorded first, then AutoSampler moves to the
next. While it runs, keep the editor's window open and in the same place, and leave the mouse alone.

# Help

**Every note says "no sound came out".** Keep **Play in real time** ticked and sample again. Open the plug-in's window
and check the sound plays when you click its keyboard. For a hardware synth, check the Audio in and the interface's
input level.

**The second sound is silent but the first was fine.** Raise **Wait after change**. AutoSampler also waits for sound
by itself before each sound.

**High notes are short and low notes are long in my sampler.** Sample again with **Fill in every key** ticked.

**All the presets sound the same.** The plug-in ignores program changes: use **Sounds I added from its window**.

**I can't see the bottom of the window.** Scroll the left side with the mouse wheel.

**Maschine sounds aren't made.** Install ConvertWithMoss (free), then tick the Maschine option again.

AutoSampler is free. If you'd like to support it: buymeacoffee.com/gcda3rd
