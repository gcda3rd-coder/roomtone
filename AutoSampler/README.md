# Roomtone AutoSampler

A separate app that samples your instruments on its own, like a sampling robot: it plays every note (and loudness
layer) over MIDI, records what comes back on an audio input, changes presets by itself (MIDI program change, a key
press, or a click on the instrument's "next preset" button), waits for each preset to load with a pixel colour check,
finds loop points in sustained notes, and saves each preset as an instrument: FLAC samples + SFZ + a Roomtone preset
(so it's in Roomtone under My Instruments) + a Decent Sampler preset.

## Set up (Windows)
1. A virtual MIDI cable so the app can play your instrument: **loopMIDI** (free). Make a port, and pick it as the MIDI
   input in your instrument's standalone app (or your host).
2. Route the instrument's sound back in: your audio interface's loopback, or a virtual audio cable (VB-CABLE, free).
3. Open **Roomtone AutoSampler.exe**, press *Refresh devices*, pick the MIDI out and audio in, set the notes, how presets
   change, and press **Start sampling**. Try **Test** first: it checks everything works without an instrument.

*Pick* buttons: press, then point at the spot within 3 seconds (x / y, and for the ready check, the colour there).

Sounds from paid instruments stay under their makers' licences: for your own music.

Command line (same engine): `python autosampler.py run config.json` (see example-config.json), `pick`, `devices`, `test`.
