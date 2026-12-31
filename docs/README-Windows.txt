Roomtune Studio Suite for Windows (early test build)
==============================================

Run "Roomtune Studio Suite.exe". Nothing to install. Windows may warn that the app is from an unknown publisher (it isn't signed):
click "More info" > "Run anyway".

Songs are saved in Documents\Roomtone as .roomtone files (the same file type as before the new name).

Getting started
- "+ Track" (top right) or "+ Add track": a Voice/Audio track, an Instrument (synth with a starter chord region),
  or import audio files. You can also drag audio files (wav, aiff, flac, ogg, mp3) from Explorer onto a track.
- Drag a region to move it (also onto another track). Drag its left or right edge to trim it.
  Right-click a region: split at the playhead, duplicate, delete, or Region settings: gain, transpose (audio keeps
  its timing), fade in/out and reverse.
- Click the ruler's lower half (or an empty part of a track) to move the playhead. Drag in the ruler's upper half to
  set the loop; click there to switch looping on or off.
- Recording: Menu > Audio settings to pick your audio interface, press R on a track to arm it, then Rec.
- Mixer (top right): faders, pan, mute/solo and meters for every track and the master.
- FX (button on each track): the track's effects. First the 6-band EQ with the live spectrum behind it. Drag a numbered node to change its
  frequency and gain (Shift for fine steps), mouse wheel on it for width (Q), double-click to switch it on/off,
  Alt-click for 0 dB, or click empty space to switch on the nearest band there. Pick each band's shape
  (bell, shelves, low/high cut 6-96 dB/oct, notch, band-pass, tilt), stereo/mid/side/left/right, and dynamic mode.
  "+ Add effect": multiband compressor, gate, de-esser, saturation, stereo imager, transient shaper, limiter (1-6 bands:
  drag the split lines; click a band to set it, with solo/bypass and a meter per band), reverb, delay (tempo sync,
  ping-pong, tape), chorus, flanger, phaser, tremolo/auto-pan and lo-fi. Each has On/bypass, and ^ v to reorder.
- Instruments are Blenda's 500 sounds ("+ Track" > Instrument, or the sound button on an instrument track to change
  it). Sampled sounds (pianos, guitars, strings...) use your Blenda Library: Roomtune finds it in
  Documents\Blenda\Blenda\Blenda Library (or Documents\Blenda Library); otherwise Menu > Blenda sample library.
- Instruments: double-click an instrument region to open the piano roll (click to draw notes, drag to move,
  drag a note's right edge to change its length, right-click to delete; velocity lane below; grid and quantize).
  Double-click empty space on an instrument track for a new 1-bar region.
- Drums: "+ Track" > Drums gives a drum kit with a starter beat and opens the step sequencer (click steps,
  drag to paint, Shift for accents, Alt for soft hits; 8th, 16th, triplet or 32nd steps). Double-click a drum
  region to edit it; change the kit with the sound button (Percussion).
- Loops (top right): 50 drum grooves, bass lines, chord progressions and arps made with Blenda's sounds (free to use
  in anything). Click one to hear it, drag it onto a track or double-click it. Loops follow the song's tempo, and the
  ones with a key follow the song's key. Drag a loop's right edge to repeat it.
- Keys (top right): play the selected instrument with your computer keyboard (A W S E D F T G Y H U J K O L P ;
  with Z / X for octaves), the on-screen keys, or a MIDI keyboard. Arm the instrument track (R) and press Rec to
  record what you play.
- Menu > Export mix (WAV).

Keys: Space play/stop - Ctrl+Z / Ctrl+Y undo/redo - Ctrl+S save - S split - Delete delete - Ctrl+D duplicate -
L loop - R record - Home back to the start - Ctrl+mouse wheel zoom - Shift+mouse wheel scroll.

Roomtune is free. If you'd like to support it: https://buymeacoffee.com/gcda3rd

SAMPLER
-------
Turn any sound into an instrument.
  - + Track > "Sampler", then choose an audio file (wav, aif, flac, ogg, mp3).
  - Or right-click an audio region > "Make a sampler from this audio".
Short sounds (under 1.5 s) play across the keys: C4 plays the sample as recorded.
Longer sounds (a drum loop, a phrase) are cut at their hits, up to 16 slices, one per pad
(C2 upward). Change the mode at the top of the sampler panel:
  Play across the keys / Slices at the hits / 16 equal slices.
Click the pads to hear them (higher on a pad = louder), play them from the computer keys or a
MIDI keyboard, record, or draw notes in the piano roll. The track's sound button reopens the panel.

LOOPER
------
Loops > "Looper" opens it at the bottom. Four columns: Drums, Bass, Chords, Arps & Melodies.
Click a loop to swap it in (click it again, or "Off", to stop that column). Loops play in time
round the loop range (1, 2, 4 or 8 bars) and follow the song's tempo and key. Each column is a
track ("Looper: Drums" ...), so what you build stays in your song: extend it, record over it,
or edit it on the timeline. A minor loop in a major song plays in the relative minor
(A minor in C major), and a major loop in a minor song in the relative major.

AUTOPITCH (vocal tuning)
------------------------
FX > + Add effect > Vocal > AutoPitch, on a vocal track. It pulls the voice onto the notes of
the song's key (change the key in the top bar and it follows), or a key and scale you pick.
  Retune speed: 0 ms = hard, robotic tune; 40 ms (default) = natural; higher = gentler.
  Humanize keeps the natural drift on long notes. Strength = how far notes are pulled.
  Style Robotic flattens vibrato for the classic effect. Transpose moves the voice in semitones,
  Formant makes it deeper (-) or brighter (+) without changing the pitch.
  Voice range: pick Low for deep voices, High for high ones if tracking wobbles.
It adds a short delay (about 30 ms), which Roomtune compensates on playback and export.
AutoPitch comes from Lyricore, the vocal suite by the same author.

VOICE CLEANER and VOCAL RIDER
-----------------------------
FX > + Add effect > Vocal.
Voice cleaner takes hiss and background noise out of a recording (Noise reduction; raise
Smoothness if it sounds watery), steady room or air-conditioner noise (Room noise), the echo of a
bare room (De-reverb), mains hum (pick 50 or 60 Hz), and quietens the gaps (Gate; depth 0 = off).
Vocal rider evens out a take like a hand on the fader: quiet lines come up, loud ones go down,
towards the Target level, by up to Range dB. "Ignore below" keeps it from lifting breaths.

MASTERING
---------
Menu > "Master the song...", or "Master" on the master strip in the Mixer. This puts Mastering on
the master (the whole mix), after the master's own 6-band EQ.
  Style: Balanced, Warm, Bright, Punchy or Open - the tone curve and how the compression feels.
  Intensity: how much of the style (tone and glue compression).
  Loudness: how hard the limiter is pushed (more = louder, but less punch past about 8 dB).
  Ceiling: the highest peak in the export (-1 dB is safe for streaming).
  Width: narrower or wider stereo.
The master fader comes after mastering; the first time you add Mastering it goes from -3 dB to
0 dB so the Ceiling is the true peak of your export. Leave it at 0 dB when mastering.

AUDIO TO MIDI
-------------
Right-click an audio region > "Turn the melody into MIDI notes". Roomtune listens to the melody
(singing, humming, whistling, a bass line or a lead - one note at a time) and writes it as notes on
a new piano track right below, in time. Change the sound with the track's sound button, or fix
notes in the piano roll. Chords and drums can't be turned into notes this way.

AUTO-MIX
--------
Menu > "Auto-mix". Roomtune listens to each track on its own and sets its fader so drums, bass,
vocals and the other parts sit at usual levels, and spreads the other parts left and right.
Tracks are recognised by their names (drum, beat, bass, vocal, voice...) and vocal effects.
It's a starting balance - adjust by ear. Undo puts the faders back. Fader and pan moves are
now undoable too.

AUDIO SETTINGS, ASIO and RECORDING
----------------------------------
Menu > Audio settings. At the top: what's open right now, a "Test sound" button and an input meter.
  - Type: ASIO (audio interfaces - lowest delay), Windows Audio, or DirectSound.
    With an interface (Focusrite, Behringer, PreSonus...) choose ASIO and its ASIO driver.
  - No sound out: pick your speakers or interface under Output and press Test sound.
  - Input meter not moving: pick the input device and tick its channels. On Windows also check
    Settings > Privacy & security > Microphone > "Let desktop apps access your microphone" = On.
  - Each audio track records from the input set in its right-click menu > Input.
The first time you run Roomtune it offers to put its icon on your desktop and in the Start menu.
Roomtune must be run from the extracted folder (right-click the zip > Extract All), not from inside
the zip, or the Sounds and Loops folders beside "Roomtune Studio Suite.exe" aren't found.

DRAG AND DROP EFFECTS
---------------------
Loops > Effects tab lists every effect. Drag one onto a track (its name or its lane) to add it,
or drop it into a track's effects chain at the place you want. Double-click puts it on the
selected track. In the chain, drag an effect up or down to change the order.

MIC MOD
-------
FX > Vocal > Mic Mod. Set "Your mic" (for example SM7B-type dynamic) and "Sound like" (a bright
studio condenser, a warm tube condenser, a ribbon, a radio voice...). It takes your mic's usual
colour out and puts the other kind's in. Proximity adds or removes the close-up bass, Tube warmth
adds a gentle tube stage, Low cut removes rumble. The curves are Roomtune's own approximations of
how each kind of mic usually sounds, not measurements of any particular microphone.

SPACE MAKER (sidechain, for frequency clashes)
---------------------------------------------
Put it on the track that should step aside (guitars, keys, a pad, the beat) and set
"Make room for" to the track that should come through (usually the vocal). Whenever the vocal
plays, the other track dips only in the frequencies the vocal is using right then, so both stay
clear without turning the backing down. Depth = how far it dips; Sensitivity = how quiet a sound
still makes room; Lowest/Highest limit it to a range (e.g. 40-200 Hz for kick vs bass).
"Whole band (ducking)" dips all frequencies instead, like classic sidechain ducking.

PADS (pocket-sampler style)
---------------------------
+ Track > Pads. 64 pads in 4 banks (A-D) of 16. The track's "Open the pads" button opens them.
  - Sample: pick the input (your mic or interface), press Sample, make the sound, press Stop.
    Silence at both ends is trimmed and the sound goes on the selected pad.
  - Resample song: the song (or its loop range) becomes a sound on the pad.
  - Load sound... or drag sound files onto a pad (several files fill the next pads).
  - Chop...: cut the pad's sound onto the pads from there - at its hits, or 8 or 16 equal parts.
  - Play: tap a pad (higher on the pad = louder), or keys 1-4, Q-R, A-F, Z-V (pad 1 = Z).
  - The selected pad: drag the white lines on its waveform to trim; Pitch, Volume, Pan, Fade in,
    Fade out; Reverse; One-shot (plays to the end), Hold (plays while held) or Loop; choke groups
    (pads in a group cut each other, like open and closed hi-hats).
  - Right-click a pad: load, sample onto it, copy to another pad, clear.
  - Make a beat: double-click the pad track's clip for the step grid (a row per pad), or arm the
    track (R), press Rec and play the pads. Sampled sounds are saved in "Samples" next to the song.

MOVING SONGS BETWEEN iPAD AND PC
--------------------------------
Menu > "Share as one file (for iPad / another PC)..." saves the song and every sound it uses
(recordings, imported audio, loops, pads, sampler sounds) as one .roomtonepack file.
Move that file however is easiest - iCloud Drive (iCloud for Windows), OneDrive, Google Drive,
AirDrop to a Mac, email, or a USB cable - then on the other device: Menu > Open... and pick it.
It's unpacked into its own folder in Documents/Roomtune and opens ready to play.
Blenda instrument sounds come from each device's own Blenda sound library.

BLENDA AND LYRICORE, BUILT IN
-----------------------------
Both apps are inside Roomtune - nothing to install:
  - + Track > "Blenda synth": the full Blenda synth with its own screen (4 layers, all its sounds,
    sound controls, sequencer, effects). The track's "Blenda: ..." button reopens it.
  - Any instrument track: right-click its name > "Edit this sound in Blenda" opens that sound in
    the full Blenda with all its controls.
  - Effects > Vocal > "Lyricore (full suite)": Lyricore's whole vocal suite with its own screen
    (every module, its presets and the Morph Wheel). Its effect row has "Open Lyricore".
  - Effects > Vocal > "Lyricore vocal chain": Lyricore's presets as a simple effect (preset,
    amount, morph, and tuning to the song's key), right in the effects panel.
Their settings are saved in the song.
