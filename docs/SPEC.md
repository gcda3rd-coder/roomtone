# Roomtone Studio — specification (working name)

A music-making studio laid out and working like BandLab's Studio, with its own look, name, sounds and code, plus
improvements. A stand-alone app for Windows, macOS and iPad (no plug-in versions: the effects live inside the studio).
No BandLab logos, artwork, sounds, loops, presets or code are copied; the layout and workflow are the model.

## Platforms
- Desktop app: Windows x64, macOS (Apple silicon + Intel). Built on GitHub Actions (no MSVC / Apple SDK here).
- iPad app (stand-alone, downloadable .ipa). Built unsigned on GitHub's macOS runners; installing needs signing
  with the owner's Apple ID (free: re-sign every 7 days; paid developer account: a year, or TestFlight / App Store).
- No AUv3 / VST3 / AU plug-in builds of Roomtone itself (owner's decision, 2026-12-24).

## Donationware
- Free, with an optional "Support Roomtone" button (Help menu and About box) linking to
  https://buymeacoffee.com/gcda3rd. Nothing is locked behind donations.

## Engine
- Tracktion Engine 3.x (GPLv3 or commercial) on JUCE 9: tracks, clips, MIDI, plug-in hosting, automation, rendering,
  time-stretch, recording. Personal use under GPLv3 is fine; selling a closed-source product needs Tracktion and JUCE
  commercial licences (noted in README).
- Own DSP for the effects (shared with the plug-ins), instruments from Blenda's engines and CC0 library, pitch
  correction from Lyricore's pitch engine.

## Studio layout (BandLab-style, own colours)
- Top bar: project name, undo/redo, transport (record, play/stop, loop, metronome, count-in), time/bars display,
  tempo, key, time signature, tuner, save/export/share.
- Left: track headers (name, colour, instrument/audio icon, mute/solo/record-arm, volume, pan, FX button).
- Centre: timeline (bars ruler, regions, loop brace, playhead, zoom, snap/grid, region fades, split/trim/duplicate/
  loop-drag, region gain, transpose, reverse, time-stretch).
- Bottom editor: piano roll (velocity lane, quantize, humanize, randomise velocities), drum sequencer, audio editor
  (fades, gain, pitch/stretch), automation lanes (volume, pan, FX blend and any effect parameter).
- Right browser: loops & sounds (CC0 packs, search by key/tempo/genre, preview in project tempo/key), instruments,
  FX presets, samples.
- Mixer view: channel strips, sends, buses, master, meters, FX chains.
- "+ Add track": Voice/Audio, Instrument (virtual keyboard/MIDI), Drums (drum machine), Sampler, Looper, Guitar/Bass
  (amp sims), Import file.

## Features — everything in BandLab's free and paid tiers, as our own versions
Free tier equivalents:
- Multitrack (unlimited tracks; BandLab has 16 on mobile), unlimited projects, autosave, version history.
- 300+ instrument presets (Blenda engines: analog, sample, granular, FM, organ, choir, pluck, mallet) + drum kits.
- 300+ audio FX presets (vocal, guitar, bass, master) built from the effects below.
- Drum machine, Sampler (record or import, chop, pads), Looper (loop packs as a starting point), Beat maker.
- Metronome, tuner, count-in, punch-in, comping takes.
- AutoPitch-style pitch correction (key/scale, speed dial, 6 free styles) — Lyricore pitch engine.
- Mastering: 4 presets, export WAV/MP3/FLAC.
- Splitter: stem separation (vocals, drums, bass, other) — open model (Demucs/HTDemucs, MIT) via ONNX Runtime.
- Voice cleaner / noise removal (RNNoise-style, BSD) and room-tone removal.
- MIDI import/export, audio-to-MIDI conversion (basic-pitch model, Apache-2.0).
- Song-idea generator (SongStarter-style): chord progressions, drum patterns, bass lines and melodies from rules +
  small models, all royalty-free and generated locally.
- AudioStretch-style practice: slow down / pitch shift any file, loop sections.
Paid tier equivalents (included, no subscription):
- Extra AutoPitch styles (18: essentials, hip-hop, hyperpop, sci-fi) with harmony mix, 3 algorithms, custom scales.
- Mastering: 4 more presets, 11-step intensity, 3-band mastering EQ, loudness targets per streaming service.
- Splitter up to 7 stems (vocals, drums, bass, guitar, piano, strings, other), MIDI conversion of stems.
- AutoMix (gain staging, EQ/compression suggestions), FX preset generator (describe a sound -> chain), voice changer
  (formant/pitch/timbre presets), Visual EQ, one-knob chains ("Vocal shine", "Punch", "Air"...).
- Retune (note-by-note pitch editing, like a basic Melodyne).
Online (needs a server; later phase):
- Account, cloud sync of projects across devices, real-time collaboration (invite, presence, comments, version
  merge), sharing links, social feed (posts, likes, comments, follows, playlists), profiles.
- Distribution to streaming services requires a distributor partner (e.g. an API-based distributor); planned as an
  export package + partner integration, not built-in licensing.

## Effects — 6-band visual design (user requirement)
Every tone/dynamics effect is 6-band with one interactive display in the style of a modern pro EQ (own look):
live spectrum behind the curve, draggable band nodes and crossover points, per-band solo/bypass, gain-reduction
shown per band, mid/side and stereo modes.
- 6-band parametric EQ (bell, shelves, cuts with slopes 6-96 dB/oct, notch, tilt, band-pass), dynamic EQ per band.
- Multiband compressor (6 bands), gate/expander, de-esser, saturation/distortion (per-band drive and type),
  stereo imager, transient shaper, multiband limiter.
- Time effects keep their own controls plus a 6-band EQ on the wet signal: reverb (room/hall/plate/spring),
  delay (tape/ping-pong/tempo-sync), chorus, flanger, phaser, tremolo, auto-pan, pitch shifter, vocoder,
  tape stop, lo-fi/bit-crusher, filter with LFO/envelope, amp and cab sims for guitar and bass.

## Improvements over BandLab
- Works offline; projects are plain files you own (plus optional sync).
- No track limit; per-track freeze; sidechain; buses and sends; plug-in hosting (VST3/AU) on desktop.
- Everything in the paid tier included.
- 6-band visual effects throughout; A/B compare on every effect; undo history panel.
- Matching EQ (match your mix to a reference), loudness meter (LUFS) and streaming-loudness preview.
- Built-in Lyricore vocal chain and Blenda instruments.

## Phases
1. Spec, architecture, engine skeleton (Tracktion Engine builds; headless create/record/play/render test), CI.
2. Effects suite with the 6-band visual display (built into the studio) and tests.
3. Studio UI: layout above, tracks, regions, editors, mixer, browser, transport, project files, undo.
4. Instruments and content: Blenda engines, drum machine, sampler, looper, CC0 loop packs, FX presets.
5. Vocal and AI tools: AutoPitch, Retune, mastering, Splitter, voice cleaner, audio-to-MIDI, song ideas, AutoMix.
6. iPad build (stand-alone app, .ipa download), touch layout. (From phase 2 on, everything is also compiled for iPad
   on every build, so the iPad app never falls behind.)
7. Online: server, accounts, sync, collaboration, sharing, feed; distribution partner integration.
8. Testing, optimisation, releases (one-click downloads from GitHub releases).
