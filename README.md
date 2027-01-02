# AutoSampler

Samples your instruments on its own: every note and loudness layer of every preset, saved as multisampled
instruments (FLAC samples + SFZ + Decent Sampler preset) in a folder you choose.

## VST3 instruments (nothing else needed)
1. **Choose .vst3...** (usually in `C:\Program Files\Common Files\VST3`) and **Load it**.
2. Pick what to sample:
   - **Sounds I added from its window**: *Open its window*, choose a sound in the plug-in's own browser, close the
     window (or leave it open), type a name, **Add current sound**. Repeat for every sound you want.
   - **.vstpreset files in a folder**: point it at a folder; every preset in it is loaded and sampled.
   - **MIDI program changes**: for plug-ins that change sound with program changes (set how many presets).
   - **Just the current sound**.
3. Set the notes (range, every N semitones), loudness layers, hold / ring time, the folder to save to, and **Start
   sampling**. Notes are rendered by the plug-in inside AutoSampler, faster than real time.

Sample-based instruments may need a few seconds after a preset loads: raise *Wait after change*.

## MIDI instruments (hardware synths, other apps)
Choose *a MIDI instrument* at the top, pick the MIDI out and the audio in, and how presets change (program change, a
key press, or a click on its "next" button). *Ready check*: wait for a pixel on screen to change (or turn a colour)
before each preset. *Pick* buttons: point at the spot within 3 seconds.

Sounds from paid instruments stay under their makers' licences: for your own music.

Command line (same engine): `python autosampler.py run settings.json` (see example-config.json), `pick`, `devices`, `test`.

## Hardware synths, mono, Roomtone

- **Hardware synth:** set *Sample* to "a hardware synth or MIDI instrument", pick your MIDI out and the audio input it's plugged into, and how presets change (program change is easiest).
- **Mono or stereo:** *Channels* on "auto" records mono when the sound has no real stereo width (bass guitars, 808s, most leads) and stereo otherwise. You can force mono or stereo.
- **Roomtone:** tick "Also add each sound to Roomtone" and each sampled sound also goes into Roomtone's My Instruments (restart Roomtone to see it). In Roomtone, Menu > AutoSampler opens this app with that box ticked.

## Straight into your MPC

"Also make MPC keygroup programs" is on by default. Each sound gets its own folder, `<Save to>/<Instrument name>/MPC/<sound>/`, holding a `.xpm` keygroup program and its `.WAV` samples (24-bit, one keygroup per sampled note, velocity layers stacked, loops kept).

- **MPC standalone (Live, One, Key, X):** copy the sound's folder to your SD card or USB drive (or the MPC's internal drive), then on the MPC browse to it and load the `.xpm`.
- **MPC software:** drag the `.xpm` into the browser or onto a track.

Keep the `.xpm` and its `.WAV` files in the same folder. The MPC finds the samples next to the program.

## Maschine / Maschine+

Tick "Also make Maschine / Maschine+ sounds". AutoSampler hands each finished sound to **ConvertWithMoss** (free and open source, from mossgrabers.de), which writes a Maschine 3 sound (`.mxsnd` plus its samples) into a `Maschine` folder. Install ConvertWithMoss once; AutoSampler finds it in Program Files. On Maschine+, copy the folder to the SD card (e.g. into your user library folder) and load the sound from the browser. In Maschine on a computer, drag the `.mxsnd` onto a pad.

## iPad / Mac (AUv3)

Every sound is also an `.sfz` with its samples and, if ticked, a Decent Sampler `.dspreset`. These load in AUv3 sampler apps on iPad and Mac, such as sfizz-based SFZ players (e.g. isfizz) or AudioLayer (SFZ import). Copy the sound's folder (the `.sfz` and the folder of samples next to it) to the iPad with Files, iCloud Drive or AirDrop.
