---
title: Blenda
subtitle: The instrument blender · The complete manual
version: "Desktop (VST3, AU, Standalone) · inside Roomtune · December 2026"
---

# Welcome

Blenda plays up to four instruments at once and blends them into one sound. Put your own plug-in instruments (VST3 on
Windows, macOS and Linux, AU on macOS, AUv3 in Roomtune for iPad) in its four slots. Then layer them, split them
across the keyboard, give each its own arpeggiator and effects, and move between them with the **Blend pad**.
Save the whole thing as a **patch** and bring it back with one click.

## The versions

| Version | Where it runs | How you use it |
|---|---|---|
| **VST3 / AU** | Windows, macOS and Linux | As an instrument in your DAW (FL Studio, Ableton Live, Cubase, Reaper, Studio Pro, Logic, MPC 3 software...) |
| **Standalone** | Windows, macOS and Linux | On its own, played from a MIDI keyboard or the on-screen keys |
| **Inside Roomtune** | Roomtune for Windows and iPad | Add track › Instrument (Blenda), with your VST3s (Windows) or AUv3s (iPad), and Roomtune's own instruments |

All the versions have the same screen, described in this manual.

# Installing

1. Copy `Blenda.vst3` to your VST3 folder:
   - Windows: `C:\Program Files\Common Files\VST3`
   - macOS: `~/Library/Audio/Plug-Ins/VST3` (and `Blenda.component` to `~/Library/Audio/Plug-Ins/Components` for AU)
   - Linux: `~/.vst3`
2. Rescan plug-ins in your DAW and load Blenda on an instrument track.
3. The first time Blenda opens it looks for your plug-in instruments. Click **SCAN FOR PLUGINS** on the Plugins page to
   look again after you install new ones, or **ADD FOLDER...** if yours are in a folder of their own.

The stand-alone app (`Blenda.exe` or `Blenda.app`) runs on its own: choose your MIDI keyboard and speakers in
**Options › Audio/MIDI settings** at the top of its window.

**Inside Roomtune** there's nothing to install: choose **Add track › Instrument (Blenda: your VST3 / AUv3
instruments, blended)**. The track's **Open Blenda** button reopens Blenda's screen. Right-click any instrument
track and choose **Replace with Blenda (your plugins)** to turn it into a Blenda track and keep its notes. In
Roomtune, Blenda's slots can also play Roomtune's own instruments, and its tempo follows the song.

# Quick start

1. On the **Plugins** page, click one of your instruments. It goes into slot 1.
2. Click slot 2, then click another instrument (or drag an instrument onto any slot).
3. Play. Both instruments sound together. Balance them with each slot's **VOL**.
4. Open the **Blend** page, turn **BLEND ON** and drag the dot: each instrument gets more of the mix the closer the dot
   is to its corner.
5. Click **SAVE** at the top to keep it as a patch.

# The screen

![The Plugins page](img/bl_plugins_marked.jpg)

1. **Main volume** for everything Blenda plays.
2. **Patch**: the four slots with their instruments and all their settings. Click the name for your patches, or use
   the arrows for the next and previous one. **SAVE** keeps it, **NEW** starts again with four empty slots.
3. **BPM**: the tempo the arpeggiators and synced delays follow. In a DAW and in Roomtune it follows the song.
4. **The four slots.** Click a slot to select it; the slot's switch turns it on or off. Double-click a slot to open the
   instrument's own window. Right-click it for the slot menu.
5. **The selected slot's settings**: **VOL**, **PAN** and **TRANSPOSE**, its sends to the shared **FX1 REVERB** and
   **FX2 DELAY**, its sequencer (**SEQ**) and effects (**FX**), and **OPEN PLUGIN** for the instrument's own window.
6. **Pages**: Plugins, Mix, Blend, Sequence and Effects.
7. **Finding instruments**: type in **Search your instruments**, or choose **All instruments**, **Favourites** or
   **Recently used**. **ADD FOLDER...** adds a folder of plug-ins, **SCAN FOR PLUGINS** looks for new ones.
8. **Your instruments**, grouped by maker. Click one to put it in the selected slot, or drag it onto any slot.
   Right-click one to load it into a particular slot or to add it to your favourites.
9. **Patches**: your saved patches, with a search box. **SAVE PATCH** and **NEW** are below them.
10. **Blend**: switches the blend on, and the **BLEND X**, **BLEND Y** and **GLIDE** knobs.
11. **Each slot's level** in the blend.
12. **The keyboard.** Click to play. The coloured lines above it show each slot's key range.

## The slot menu

Right-click a slot:

| Item | What it does |
|---|---|
| Open the plugin's window | The instrument's own screen, to choose its sounds and edit them |
| Choose a plugin... | Pick an instrument, also from your recently used ones |
| (Roomtune's instruments) | Inside Roomtune: put one of Roomtune's own instruments in the slot |
| Save slot preset... | Keeps this slot: the instrument, its sound and the slot's settings |
| Load slot preset... | Brings back a slot preset |
| Clear slot | Empties the slot |

Patches are kept in **Documents\\Blenda\\Patches** and slot presets in **Documents\\Blenda\\Slot Presets**. A patch
remembers each instrument's own sound, so it plays exactly as you left it. If an instrument isn't installed on
this computer, its slot says so and the others still play.

# The pages

## Mix

![Mix](img/bl_mix.jpg)

The four slots side by side, like a small mixer, with the two shared effects on the right.

| Control | What it does |
|---|---|
| **Fader** | The slot's volume |
| **PAN** | Left / right |
| **TRANSPOSE** | Moves the slot's notes up or down in semitones |
| **REVERB**, **DELAY** | How much of the slot goes to the shared reverb and delay |
| **KEY LO**, **KEY HI** | The lowest and highest keys the slot plays. Set them to split the keyboard: for example, a bass below C3 and a piano above it |
| **VEL LO**, **VEL HI** | The softest and hardest notes the slot plays. Use them to switch to a different instrument when you play harder |
| **MIDI** | Which MIDI channel the slot listens to: Omni (all) or 1 to 16. Use it to play each slot from its own keyboard or track |

**FX1 REVERB (shared)**: **SIZE**, **DAMP** (darker or brighter), **PREDELAY** and **LEVEL**.

**FX2 DELAY (shared)**: **SYNC** to the tempo (then **TIME** is a note length from 1/32 to 1/1, with triplets and
dotted notes) or free time in **MS**; **FEEDBACK**, **TONE** and **LEVEL**.

## Blend

![Blend](img/bl_blend.jpg)

The Blend pad mixes the four slots by where the dot is. Each slot has a corner: slot 1 top left, 2 top right,
3 bottom left and 4 bottom right. Turn on **BLEND ON**, then drag the dot. Each slot gets more of the mix the closer
the dot is to its corner. In the middle, all four play equally.

- **GLIDE** sets how smoothly the mix moves when the dot jumps.
- **BLEND X** and **BLEND Y** at the bottom are the dot's position. Automate them in your DAW (or in Roomtune) to
  move between sounds as the song plays.

## Sequence

![Sequence](img/bl_sequence.jpg)

Each slot has its own arpeggiator and 16-step pattern, which follow the tempo. Select a slot on the left, then:

| Control | What it does |
|---|---|
| **ARP ON** | Turns the slot's arpeggiator on. Hold notes and the slot plays them in the pattern below, in time with the song |
| **LATCH** | Keeps playing after you let go of the keys, until you play new ones |
| **MODE** | Up, Down, Up-Down, Down-Up, Random, As Played, or Chord (the whole chord on each step) |
| **RATE** | The note length of each step, from 1/32 to 1/1 |
| **OCTAVES** | How many octaves it climbs |
| **GATE** | How long each note lasts within its step |
| **SWING** | Pushes every second step later, for a shuffle |
| **STEPS** | How many of the 16 steps it uses |
| **The 16 steps** | Click a step to switch between off, on and accent (louder) |

Give two slots different patterns and rates to build a moving part from two instruments.

## Effects

![Effects](img/bl_effects.jpg)

Each slot has a 3-band EQ (**LOW**, **MID** with **MID FREQ**, and **HIGH**) and three effects in series
(1 › 2 › 3). For each effect choose a **TYPE**: Chorus, Ensemble, Phaser, Flanger, Drive, Compressor, Delay, Reverb,
Rotary, Tremolo, Auto-Pan, Bitcrush or Filter. Then set its controls and **MIX**. Select a slot on the left to see
its effects.

# Tips

- **Fat layers:** put two instruments with similar sounds in slots 1 and 2 and set one slot's **TRANSPOSE** to +12 or −12.
- **Split keyboard:** set a bass's **KEY HI** to B2 and a piano's **KEY LO** to C3 on the Mix page.
- **Dynamic layers:** set a soft pad's **VEL HI** to 90 and a bright lead's **VEL LO** to 91; play harder to switch.
- **Evolving sounds:** automate **BLEND X** and **BLEND Y**, or move the dot by hand while you record.
- **Too much CPU?** Turn off slots you're not using with their switch; empty slots use nothing.
- **Can't find a plug-in?** Click **SCAN FOR PLUGINS**, or **ADD FOLDER...** for a folder of its own. Blenda
  can't be loaded inside itself.

Blenda is free and open source. If you'd like to support it: buymeacoffee.com/gcda3rd
