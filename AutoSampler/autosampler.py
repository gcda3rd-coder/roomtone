#!/usr/bin/env python3
"""AutoSampler: samples your instruments note by note and preset by preset without you playing anything, and saves each
preset as a multisampled instrument (FLAC samples + SFZ + Decent Sampler) in a folder you choose.

Two ways in:
  - a VST3 instrument loaded right in AutoSampler (no other software: notes are rendered offline, faster than real time)
  - anything else over MIDI + an audio input (hardware synths, standalone apps)

How it works
  - plays every note (and loudness layer) over MIDI and records what comes back on an audio input
  - changes preset on its own: MIDI program change, a key press (e.g. the right arrow), or a mouse click on the
    plug-in's "next preset" button
  - waits for the instrument to be ready with a simple pixel colour check on the screen (e.g. a "loading" light or
    a preset name area), and for each note to ring out with a silence check
  - writes FLAC samples, an .sfz map and a Decent Sampler preset for each preset sampled

Commands
  python autosampler.py pick                  shows the mouse position and the pixel colour under it (to set up clicks
                                              and pixel checks); Ctrl+C to stop
  python autosampler.py devices               lists MIDI outputs and audio inputs
  python autosampler.py run config.json       samples everything the config describes
  python autosampler.py test                  a dry run with a built-in test tone (no MIDI, audio or screen needed)

Sounds made from paid instruments stay under their makers' licences: for your own music.
"""
import json
import math
import os
import re
import sys
import time

import numpy as np
import soundfile as sf

NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def note_number(n):
    """'C4' / 'F#2' / 60 -> MIDI note (C4 = 60)"""
    if isinstance(n, int):
        return n
    m = re.fullmatch(r"([A-Ga-g])([#b]?)(-?\d)", str(n).strip())
    if not m:
        raise ValueError(f"not a note: {n}")
    i = NOTE_NAMES.index(m.group(1).upper()) + (1 if m.group(2) == "#" else -1 if m.group(2) == "b" else 0)
    return (int(m.group(3)) + 1) * 12 + i


def note_name(n):
    return NOTE_NAMES[n % 12] + str(n // 12 - 1)


def legal(name):
    return re.sub(r'[<>:"/\\|?*]', "", name).strip() or "Sampled"


# ---------------------------------------------------------------- the outside world (MIDI, audio, screen)

class Rig:
    def __init__(self, cfg, dry=False, plugin=None):
        self.cfg, self.dry = cfg, dry
        self.sr = int(cfg.get("samplerate", 48000))
        self.ch = int(cfg.get("channels", 2))
        self.midi = None
        self.chan = int(cfg.get("midi_channel", 1)) - 1
        self.plugin = plugin
        self.pending = []   # MIDI to send with the next note (a plug-in's program change)
        self.listen = cfg.get("listen")          # None, -1 (default speakers) or an output device index
        self.realtime = bool(cfg.get("realtime", True)) or self.listen is not None
        if plugin is None and cfg.get("plugin") and not dry:
            self.plugin = load_plugin(cfg["plugin"], cfg.get("plugin_name"))
        if self.plugin is not None:
            print(f"Plug-in: {self.plugin.name} ({getattr(self.plugin, 'manufacturer_name', '')})")
        elif not dry:
            import mido
            import sounddevice as sd
            self.sd = sd
            want = cfg.get("midi_out", "")
            outs = mido.get_output_names()
            port = next((o for o in outs if want.lower() in o.lower()), None) if want else (outs[0] if outs else None)
            if not port:
                raise SystemExit(f"MIDI output '{want}' not found. Have: {outs}")
            self.midi = mido.open_output(port)
            self.mido = mido
            dev = cfg.get("audio_in")
            if dev is not None:
                sd.default.device = (dev, sd.default.device[1])
            print(f"MIDI out: {port}   audio in: {sd.query_devices(kind='input')['name']}")

    def send(self, kind, **kw):
        if self.dry:
            return
        if self.plugin is not None:
            import mido
            self.pending.append(mido.Message(kind, channel=self.chan, **kw).bytes())
            return
        self.midi.send(self.mido.Message(kind, channel=self.chan, **kw))

    def settle(self, seconds):
        """after a preset change: let it load (sample-based instruments stream their samples in the background)"""
        if self.plugin is not None and not self.dry:
            msgs, self.pending = [(b, 0.0) for b in self.pending], []
            if self.realtime:   # the plug-in runs while it loads the new sound (no need to wait twice)
                self._render(msgs, max(0.5, seconds), False, listen=False)
                return
            self.plugin(msgs, duration=max(0.2, seconds), sample_rate=self.sr, num_channels=self.ch, reset=False)
        time.sleep(max(0.0, seconds))

    def _render(self, msgs, duration, reset, listen=True):
        dev = self.listen if listen else None
        if self.realtime and hasattr(self.plugin, "render_live"):
            return self.plugin.render_live(msgs, duration, self.sr, self.ch, reset, dev)
        if self.realtime:
            return render_live(self.plugin, msgs, duration, self.sr, self.ch, reset, dev)
        return self.plugin(msgs, duration=duration, sample_rate=self.sr, num_channels=self.ch, reset=reset)

    def record_note(self, note, vel, hold, release):
        """plays one note and records it: hold seconds pressed, then up to `release` more until it's quiet"""
        total = hold + release + 0.3
        if self.dry:   # a test tone that decays, so the trimming and maps can be checked
            t = np.arange(int(total * self.sr)) / self.sr
            f = 440.0 * 2 ** ((note - 69) / 12)
            env = np.minimum(1, t / 0.005) * np.where(t < hold, 1.0, np.exp(-(t - hold) / 0.25)) * (vel / 127)
            x = (0.5 * np.sin(2 * np.pi * f * t) * env).astype(np.float32)
            x = np.concatenate([np.zeros(int(0.012 * self.sr), np.float32), x])[: len(t)]   # some latency
            return np.stack([x] * self.ch, 1)
        if self.plugin is not None:   # rendered by the plug-in itself, offline
            on = [0x90 | self.chan, note, vel]
            off = [0x80 | self.chan, note, 0]
            msgs = [(b, 0.0) for b in self.pending] + [(on, 0.01), (off, 0.01 + hold)]
            self.pending = []
            y = self._render(msgs, total, False)
            if self.realtime:   # let the tail die away with every note off, without resetting (a reset can make streaming instruments reload)
                self._render([([0xB0 | self.chan, 123, 0], 0.0)], 0.25, False, listen=False)
            else:
                self.plugin([], duration=0.05, sample_rate=self.sr, num_channels=self.ch, reset=True)   # nothing carried into the next note
            return np.asarray(y, dtype=np.float32).T
        rec = self.sd.rec(int(total * self.sr), samplerate=self.sr, channels=self.ch, dtype="float32")
        time.sleep(0.05)
        self.send("note_on", note=note, velocity=vel)
        time.sleep(hold)
        self.send("note_off", note=note, velocity=0)
        self.sd.wait()
        return rec

    def panic(self):
        if not self.dry and self.plugin is None:
            self.send("control_change", control=123, value=0)   # all notes off


def load_plugin(path, name=None):
    import pedalboard
    p = pedalboard.load_plugin(path, plugin_name=name) if name else pedalboard.load_plugin(path)
    if not getattr(p, "is_instrument", True):
        raise SystemExit(f"{path} is an effect, not an instrument.")
    return p


def render_live(plugin, msgs, duration, sample_rate, num_channels, reset=False, out_device=None, block=0.04):
    """renders the plug-in in real time, a small block at a time: instruments that stream their samples from disk
    (Arturia, Kontakt and the like) only make sound when they're given time to load them. With out_device set
    (an index, or -1 for the default speakers) each block is also played, so you can listen while it samples."""
    import numpy as _np
    sr, n = int(sample_rate), int(round(duration * sample_rate))
    bs = max(64, int(block * sr))
    stream = None
    if out_device is not None:
        try:
            import sounddevice as sd
            stream = sd.OutputStream(samplerate=sr, channels=num_channels, dtype="float32",
                                     device=None if int(out_device) < 0 else int(out_device))
            stream.start()
        except Exception as e:
            print(f"  (can't play to that output: {e})", flush=True)
            stream = None
    out, pos, t0 = [], 0, time.perf_counter()
    msgs = sorted(msgs, key=lambda m: m[1])
    try:
        while pos < n:
            k = min(bs, n - pos)
            a, b = pos / sr, (pos + k) / sr
            last = pos + k >= n
            part = [(m, max(0.0, t - a)) for m, t in msgs if a <= t < b or (last and t >= b)]
            y = _np.asarray(plugin(part, duration=k / sr, sample_rate=sr, num_channels=num_channels,
                                   reset=bool(reset and pos == 0)), dtype=_np.float32)
            if y.ndim == 1:
                y = y[None, :]
            y = y[:, :k] if y.shape[1] >= k else _np.pad(y, ((0, 0), (0, k - y.shape[1])))
            out.append(y)
            pos += k
            if stream is not None:
                stream.write(_np.ascontiguousarray(y.T))      # the sound card keeps the time
            else:
                wait = t0 + pos / sr - time.perf_counter()
                if wait > 0:
                    time.sleep(wait)
    finally:
        if stream is not None:
            try:
                stream.stop(); stream.close()
            except Exception:
                pass
    return _np.concatenate(out, 1) if out else _np.zeros((num_channels, 0), _np.float32)


def plugin_names(path):
    import pedalboard
    try:
        return pedalboard.VST3Plugin.get_plugin_names_for_file(path)
    except Exception:
        return []


def pixel(x, y):
    import pyautogui
    return pyautogui.pixel(int(x), int(y))


def close(c1, c2, tol):
    return all(abs(int(a) - int(b)) <= tol for a, b in zip(c1, c2))


def wait_for_pixel(check, dry=False):
    """waits until the pixel at (x, y) is (or, with "changes": true, stops being) the given colour"""
    if not check or dry:
        return True
    x, y, tol = check["x"], check["y"], int(check.get("tolerance", 30))
    timeout = float(check.get("timeout", 20))
    start_colour = pixel(x, y)
    t0 = time.time()
    while time.time() - t0 < timeout:
        c = pixel(x, y)
        if check.get("changes"):
            if not close(c, start_colour, tol):
                time.sleep(float(check.get("settle", 0.5)))
                return True
        elif close(c, check["color"], tol):
            time.sleep(float(check.get("settle", 0.5)))
            return True
        time.sleep(0.1)
    print(f"  (pixel check timed out after {timeout:.0f} s: going on)")
    return False


def change_preset(rig, how, index, dry=False, preset=None):
    """how: {"type": "program", "bank_msb": 0} | {"type": "key", "key": "right"} | {"type": "click", "x": .., "y": ..};
    with a plug-in, a preset may also carry its saved state ("state", base64) or a .vstpreset file ("file")"""
    if dry:
        return
    if rig.plugin is not None and isinstance(preset, dict) and (preset.get("state") or preset.get("file")):
        if preset.get("file"):
            rig.plugin.load_preset(preset["file"])
        else:
            import base64
            rig.plugin.raw_state = base64.b64decode(preset["state"])
        try:   # a reset after a new sound: some instruments only play again after one
            rig.plugin([], duration=0.05, sample_rate=rig.sr, num_channels=rig.ch, reset=True)
        except Exception:
            pass
        rig.settle(float((how or {}).get("wait", 1.0)))
        return
    if not how or how.get("type") == "state":
        return
    t = how.get("type", "program")
    if t == "program":
        if "bank_msb" in how:
            rig.send("control_change", control=0, value=int(how["bank_msb"]))
        rig.send("program_change", program=int(how.get("first", 0)) + index)
        if rig.plugin is not None:
            rig.settle(float(how.get("wait", 1.0)))
            return
    else:
        import pyautogui
        if how.get("focus"):   # click the instrument's window first so it gets the key / click
            pyautogui.click(how["focus"]["x"], how["focus"]["y"])
            time.sleep(0.2)
        if t == "key":
            pyautogui.press(how["key"]) if "+" not in how["key"] else pyautogui.hotkey(*how["key"].split("+"))
        elif t == "click":
            pyautogui.click(how["x"], how["y"])
    time.sleep(float(how.get("wait", 1.0)))


# ---------------------------------------------------------------- the samples

MONO_WORDS = ("bass", "808", "sub", "kick", "guitar", "mono", "lead", "flute", "sax", "trumpet", "violin solo", "cello solo")


def want_mono(cfg, name, takes):
    """mono for sounds that are really mono (bass guitars, most leads and single instruments): the two sides are the
    same, or the side signal is tiny. channels_mode: auto (default) / mono / stereo."""
    mode = cfg.get("channels_mode", "auto")
    if mode in ("mono", "stereo"):
        return mode == "mono"
    x = np.concatenate([t for t in takes if t.shape[1] > 1] or [np.zeros((1, 2), np.float32)])
    if x.shape[1] < 2 or not x.any():
        return True
    l, r = x[:, 0].astype(np.float64), x[:, 1].astype(np.float64)
    mid, side = (l + r) / 2, (l - r) / 2
    side_db = 10 * math.log10((side ** 2).sum() / max(1e-12, (mid ** 2).sum()) + 1e-12)
    corr = float(np.dot(l, r) / (np.linalg.norm(l) * np.linalg.norm(r) + 1e-12))
    hint = any(w in (name + " " + cfg.get("name", "")).lower() for w in MONO_WORDS)
    # clearly mono, or a kind of sound that's usually mono and only a little wide (a touch of chorus or reverb)
    return side_db < -30 or corr > 0.995 or (hint and side_db < -14)


def trim(x, sr, floor_db=-60.0):
    """from just before the sound starts to where it has died away"""
    mono = np.abs(x).max(1)
    thr = 10 ** (floor_db / 20) * max(1e-9, mono.max())
    idx = np.nonzero(mono > thr)[0]
    if len(idx) == 0:
        return None
    a = max(0, idx[0] - int(0.002 * sr))
    b = min(len(x), idx[-1] + int(0.02 * sr))
    y = x[a:b].copy()
    f = min(len(y) // 4, int(0.03 * sr))
    if f > 0:
        y[-f:] *= np.linspace(1, 0, f)[:, None]
    return y


def find_loop(y, sr, hold):
    """a seamless loop inside the held part of a sustained note: (start, end) in samples, or None"""
    mono = y.mean(1)
    end = int((hold - 0.1) * sr)
    if end > len(mono) or hold < 0.8:
        return None
    w = int(0.02 * sr)
    tail = mono[end - w:end]
    if np.abs(tail).max() < 1e-4:
        return None
    lo, hi = int(0.3 * hold * sr), int(0.75 * hold * sr)
    best, best_s = -2.0, None
    for s0 in range(lo, max(lo + 1, hi - w), max(1, sr // 4000)):   # every 0.25 ms
        seg = mono[s0 - w:s0]
        if len(seg) < w:
            continue
        c = float(np.dot(seg, tail) / (np.linalg.norm(seg) * np.linalg.norm(tail) + 1e-12))
        if c > best:
            best, best_s = c, s0
    if best_s is None or best < 0.9:
        return None
    xf = min(int(0.05 * sr), (end - best_s) // 4)   # crossfade the loop's end into its start, so it doesn't click
    a = np.linspace(0, 1, xf)[:, None]
    y[end - xf:end] = y[end - xf:end] * (1 - a) + y[best_s - xf:best_s] * a
    return best_s, end


def _xml(t):
    return str(t).replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def mpc_program(folder, name, regions, release, sr, samples):
    """Akai MPC keygroup program: <folder>/<name>.xpm next to its .WAV samples (the MPC wants the upper-case .WAV).
    Format as the MPC itself writes it (file version 2.1); one keygroup per key range, velocity layers stacked in it."""
    os.makedirs(folder, exist_ok=True)
    for f in os.listdir(folder):
        if f.upper().endswith((".WAV", ".XPM")):
            os.remove(os.path.join(folder, f))
    env = lambda sec: math.log(min(100.0, max(0.001, sec)) / 0.001) / math.log(100.0 / 0.001)
    groups = {}
    for r in regions:
        groups.setdefault((r["lo"], r["hi"]), []).append(r)
    keygroups = sorted(groups.items())[:128]
    L = ['<?xml version="1.0" encoding="UTF-8"?>', "<MPCVObject>", "  <Version>", "    <File_Version>2.1</File_Version>",
         "    <Platform>Windows</Platform>", "  </Version>", '  <Program type="Keygroup">', f"    <ProgramName>{_xml(name)}</ProgramName>",
         "    <ProgramPads-v2.11.6.6/>", "    <KeygroupPitchBendRange>0.160</KeygroupPitchBendRange>",
         "    <KeygroupWheelToLfo>1.000000</KeygroupWheelToLfo>", "    <Instruments>"]
    for k, ((lo, hi), layers) in enumerate(keygroups, 1):
        layers = sorted(layers, key=lambda r: r["lv"])[:4]
        L += [f'      <Instrument number="{k}">', f"        <LowNote>{lo}</LowNote>", f"        <HighNote>{hi}</HighNote>",
              "        <IgnoreBaseNote>False</IgnoreBaseNote>",
              f"        <VolumeAttack>{env(0):.6f}</VolumeAttack>", f"        <VolumeHold>{env(0):.6f}</VolumeHold>",
              f"        <VolumeDecay>{env(0.0022861319686154):.6f}</VolumeDecay>", "        <VolumeSustain>1.000000</VolumeSustain>",
              f"        <VolumeRelease>{env(release):.6f}</VolumeRelease>",
              "        <ZonePlay>1</ZonePlay>", "        <TriggerMode>2</TriggerMode>",
              '        <LFO LfoNum="0">', "          <Type>Sine</Type>", "          <Rate>0.700000</Rate>", "          <LfoPitch>0.044000</LfoPitch>",
              "        </LFO>", "        <Layers>"]
        for j, r in enumerate(layers, 1):
            stem = f"{name}_{r['note']:03d}_v{r['layer']}"
            y = samples[r["file"]]
            sf.write(os.path.join(folder, stem + ".WAV"), y, sr, subtype="PCM_24")
            L += [f'          <Layer number="{j}">', "            <Active>True</Active>", "            <Volume>0.784333</Volume>",
                  "            <Pan>0.500000</Pan>", "            <Pitch>0.0</Pitch>", "            <TuneCoarse>0</TuneCoarse>",
                  "            <TuneFine>0</TuneFine>", f"            <VelStart>{r['lv']}</VelStart>", f"            <VelEnd>{r['hv']}</VelEnd>",
                  "            <SampleStart>0</SampleStart>", "            <SampleEnd>0</SampleEnd>", "            <LoopStart>0</LoopStart>",
                  "            <LoopEnd>0</LoopEnd>", "            <LoopCrossfadeLength>0</LoopCrossfadeLength>", "            <LoopTune>0</LoopTune>",
                  f"            <RootNote>{r['note'] + 1}</RootNote>", "            <KeyTrack>True</KeyTrack>",
                  f"            <SampleName>{_xml(stem)}</SampleName>", "            <PitchRandom>0.000000</PitchRandom>",
                  "            <VolumeRandom>0.000000</VolumeRandom>", "            <PanRandom>0.000000</PanRandom>",
                  "            <OffsetRandom>0.000000</OffsetRandom>", "            <SampleFile></SampleFile>", "            <SliceIndex>129</SliceIndex>",
                  "            <Direction>0</Direction>", "            <Offset>0</Offset>", "            <SliceStart>0</SliceStart>"]
            if r.get("loop"):
                a, b = r["loop"]
                L += [f"            <SliceLoopStart>{a}</SliceLoopStart>", f"            <SliceEnd>{b}</SliceEnd>", "            <SliceLoop>1</SliceLoop>",
                      f"            <SliceLoopCrossFadeLength>{int(0.05 * sr)}</SliceLoopCrossFadeLength>",
                      "            <SliceTailPosition>0.500000</SliceTailPosition>", "            <SliceTailLength>0.000000</SliceTailLength>"]
            else:
                L += [f"            <SliceEnd>{len(y)}</SliceEnd>", "            <SliceLoop>0</SliceLoop>"]
            L.append("          </Layer>")
        L += ["        </Layers>", "      </Instrument>"]
    L += ["    </Instruments>", f"    <KeygroupNumKeygroups>{len(keygroups)}</KeygroupNumKeygroups>", "  </Program>", "</MPCVObject>"]
    open(os.path.join(folder, name + ".xpm"), "w", encoding="utf-8", newline="\n").write("\n".join(L) + "\n")


def find_convertwithmoss(cfg=None):
    """ConvertWithMoss (free, open source, mossgrabers.de) writes Maschine sounds (.mxsnd); we call its command-line app"""
    import shutil
    own = (cfg or {}).get("convertwithmoss", "")
    cands = [own] if own else []
    for base in (os.environ.get("ProgramFiles", r"C:\Program Files"), os.environ.get("LOCALAPPDATA", ""), r"C:\Program Files (x86)"):
        if base:
            cands += [os.path.join(base, "ConvertWithMoss", "ConvertWithMossCLI.exe"), os.path.join(base, "Programs", "ConvertWithMoss", "ConvertWithMossCLI.exe")]
    cands += [shutil.which("ConvertWithMossCLI") or "", shutil.which("ConvertWithMoss") or ""]
    return next((c for c in cands if c and os.path.isfile(c)), "")


def maschine_sound(cfg, inst, name):
    """a Maschine 3 sound (.mxsnd + samples) for Maschine / Maschine+, made from the .sfz by ConvertWithMoss"""
    import subprocess
    cli = find_convertwithmoss(cfg)
    if not cli:
        print("     (Maschine: install ConvertWithMoss from mossgrabers.de, or set its ConvertWithMossCLI.exe in settings)")
        return
    dst = os.path.join(inst, "Maschine")
    os.makedirs(dst, exist_ok=True)
    cmd = [cli, "-s", "sfz", "-d", "maschine", "-p", "MaschineOutputFormat=2", os.path.join(inst, name + ".sfz"), dst]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=600,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        made = [f for _, _, fs in os.walk(dst) for f in fs if f.lower().endswith(".mxsnd")]
        if r.returncode == 0 and made:
            print(f"     + Maschine sound ({dst})")
        else:
            print("     Maschine: ConvertWithMoss didn't make a sound: " + ((r.stderr or r.stdout or "").strip().splitlines() or ["no output"])[-1])
    except Exception as e:
        print(f"     Maschine: couldn't run ConvertWithMoss ({e})")


def decent_sampler(path, name, regions, release):
    """a Decent Sampler preset (.dspreset) beside the samples, for other samplers"""
    rows = "\n".join(
        f'      <sample path="{name}/{r["file"]}" rootNote="{r["note"]}" loNote="{r["lo"]}" hiNote="{r["hi"]}" '
        f'loVel="{r["lv"]}" hiVel="{r["hv"]}"' + (f' loopEnabled="true" loopStart="{r["loop"][0]}" loopEnd="{r["loop"][1]}"' if r.get("loop") else "") + "/>"
        for r in regions)
    open(path, "w").write(f"""<?xml version="1.0" encoding="UTF-8"?>
<DecentSampler minVersion="1.0.0">
  <groups attack="0.001" decay="1" sustain="1" release="{release:.2f}">
    <group>
{rows}
    </group>
  </groups>
</DecentSampler>
""")


def fill_notes(takes, notes, n_layers, sr, extra=12, log=print):
    """Makes a sample for every key from an octave below the lowest recorded note to an octave above the highest,
    each one pitch-shifted from the nearest recorded note with its length kept. A sampler then never has to speed a
    sample up or slow it down, so high notes don't come out short and low notes long."""
    import pedalboard
    lo, hi = max(0, notes[0] - extra), min(127, notes[-1] + extra)
    out = {}
    made = 0
    for li in range(n_layers):
        for k in range(lo, hi + 1):
            if (k, li) in takes:
                out[(k, li)] = takes[(k, li)]
                continue
            src = min(notes, key=lambda n: (abs(n - k), n < k))   # nearest; on a tie the one above (shifting down sounds better)
            x = takes.get((src, li))
            if x is None:
                continue
            y = pedalboard.time_stretch(np.ascontiguousarray(x.T, dtype=np.float32), sr, stretch_factor=1.0,
                                        pitch_shift_in_semitones=float(k - src), high_quality=True, preserve_formants=True)
            y = np.asarray(y, dtype=np.float32).T
            n = x.shape[0]
            y = y[:n] if y.shape[0] >= n else np.pad(y, ((0, n - y.shape[0]), (0, 0)))
            # same start and end as the note it came from, so every key is the same length
            mono = np.abs(x).max(1)
            idx = np.nonzero(mono > 10 ** (-60 / 20) * max(1e-9, mono.max()))[0]
            if len(idx):
                a, b = max(0, idx[0] - int(0.002 * sr)), min(n, idx[-1] + int(0.02 * sr))
                f = min(max(1, (b - a) // 4), int(0.03 * sr))
                y[:a] = 0
                y[b:] = 0
                y[max(a, b - f):b] *= np.linspace(1, 0, b - max(a, b - f))[:, None]
            out[(k, li)] = y
            made += 1
    if made:
        log(f"  filled in {made} notes (pitch-shifted, same length): every key from {note_name(lo)} to {note_name(hi)} has its own sample")
    return out, list(range(lo, hi + 1))


def sample_preset(rig, cfg, name, out_root):
    notes = list(range(note_number(cfg["notes"]["low"]), note_number(cfg["notes"]["high"]) + 1, int(cfg["notes"].get("step", 3))))
    vels = [int(v) for v in cfg.get("velocities", [100])]
    hold, release = float(cfg.get("hold", 2.0)), float(cfg.get("release", 1.5))
    takes = {}
    if rig.plugin is not None and not rig.dry:
        # one test note first: big instruments can take a while to load a new sound, and would record silence
        mid, v = notes[len(notes) // 2], vels[-1]
        for attempt in range(8):
            if STOP["now"]:
                return None
            x = rig.record_note(mid, v, min(hold, 0.6), 0.2)
            if x.size and float(np.abs(x).max()) >= 1e-4:
                break
            if attempt == 0:
                print(f"    waiting for {name} to load (no sound yet)...", flush=True)
            if attempt == 3:
                try:
                    rig.plugin([], duration=0.05, sample_rate=rig.sr, num_channels=rig.ch, reset=True)
                except Exception:
                    pass
            rig.settle(2.0)
        else:
            print(f"    (still no sound after about 20 s; recording anyway)", flush=True)
    for li, v in enumerate(vels):
        for n in notes:
            if STOP["now"]:
                rig.panic()
                return None
            x = rig.record_note(n, v, hold, release)
            takes[(n, li)] = x
            pk = float(np.abs(x).max()) if x.size else 0.0
            print(f"    {note_name(n):4s} vel {v:3d}  peak {20 * math.log10(pk + 1e-9):6.1f} dB", flush=True)
            time.sleep(float(cfg.get("gap", 0.15)))
    rig.panic()
    peak = max(float(np.abs(x).max()) for x in takes.values())
    if peak < 1e-4:
        print(f"  !! {name}: no sound came out. Skipped. Check: 'Play in real time' is ticked, the sound plays when you click its keyboard in 'Open its window', and (hardware synth) the audio input.")
        return None
    gain = 10 ** (-1 / 20) / peak   # one level for the whole instrument, so soft stays soft
    mono = want_mono(cfg, name, list(takes.values()))
    if mono:
        takes = {k: x.mean(1, keepdims=True) if x.shape[1] > 1 else x for k, x in takes.items()}
        print(f"  {name}: mono (" + ("the sound has no stereo width" if cfg.get("channels_mode", "auto") == "auto" else "as set") + ")")
    recorded = len(notes) * len(vels)
    if cfg.get("fill_notes", True):
        try:
            takes, notes = fill_notes(takes, notes, len(vels), rig.sr)
        except Exception as e:
            print(f"  (couldn't fill in the notes between: {e}; using the recorded ones)", flush=True)
    inst = os.path.join(out_root, legal(cfg.get("name", "Sampled")))
    wav_dir = os.path.join(inst, name)
    os.makedirs(wav_dir, exist_ok=True)
    for f in os.listdir(wav_dir):
        os.remove(os.path.join(wav_dir, f))
    lines = [f"// {name} - sampled with AutoSampler (for your own use)", "<control>", f"default_path={name}/", "<global>",
             f"ampeg_release={min(3.0, max(0.05, release * 0.5)):.2f}", ""]
    regions, samples = [], {}
    bounds = [0] + [(notes[i] + notes[i + 1]) // 2 + 1 for i in range(len(notes) - 1)] + [128]
    vb = [1] + [(vels[i] + vels[i + 1]) // 2 + 1 for i in range(len(vels) - 1)] + [128]
    for li in range(len(vels)):
        for i, n in enumerate(notes):
            y = trim(takes[(n, li)] * gain, rig.sr)
            if y is None:
                continue
            fn = f"{n:03d}_v{li + 1}.flac"
            loop = find_loop(y, rig.sr, hold) if cfg.get("auto_loop", True) else None
            sf.write(os.path.join(wav_dir, fn), y, rig.sr, subtype="PCM_24")
            lp = f" loop_mode=loop_continuous loop_start={loop[0]} loop_end={loop[1]}" if loop else ""
            lines.append(f"<region> sample={fn} pitch_keycenter={n} lokey={bounds[i]} hikey={bounds[i + 1] - 1} "
                         f"lovel={vb[li]} hivel={vb[li + 1] - 1}{lp}")
            regions.append({"file": fn, "note": n, "layer": li + 1, "lo": bounds[i], "hi": bounds[i + 1] - 1, "lv": vb[li], "hv": vb[li + 1] - 1, "loop": loop})
            if cfg.get("mpc", True):
                samples[fn] = y
    open(os.path.join(inst, name + ".sfz"), "w").write("\n".join(lines) + "\n")
    if cfg.get("decent_sampler", True):
        decent_sampler(os.path.join(inst, name + ".dspreset"), name, regions, min(3.0, max(0.05, release * 0.5)))
    if cfg.get("mpc", True):
        mpc_program(os.path.join(inst, "MPC", name), name, regions, min(3.0, max(0.05, release * 0.5)), rig.sr, samples)
    if cfg.get("maschine"):
        maschine_sound(cfg, inst, name)
    print(f"  ok {name}: {recorded} recorded, {len(notes) * len(vels)} samples in all -> {inst}", flush=True)
    if cfg.get("roomtone"):
        add_to_roomtone(cfg, name, inst, release, len(vels))
    return name


STOP = {"now": False}   # the app's Stop button


def roomtone_folder():
    return os.path.join(os.path.expanduser("~"), "Documents", "Roomtone", "My Instruments")


def add_to_roomtone(cfg, name, inst, release, layers):
    """also a Roomtone sound: the samples and map in Roomtone's My Instruments, with a preset (Browse > Instruments)"""
    import shutil
    rt = roomtone_folder()
    full = legal(f"{cfg.get('name', 'Sampled')} {name}") if legal(cfg.get("name", "")) not in name else name
    idir = os.path.join(rt, "Instruments", "My Instruments")
    os.makedirs(idir, exist_ok=True)
    dst = os.path.join(idir, full)
    shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(os.path.join(inst, name), dst)
    sfz = open(os.path.join(inst, name + ".sfz")).read().replace(f"default_path={name}/", f"default_path={full}/")
    open(os.path.join(idir, full + ".sfz"), "w").write(sfz)
    rel = round(min(3.0, max(0.05, release * 0.5)), 2)
    preset = {"name": full, "category": "My Instruments", "author": "Me", "phrase": "keys",
              "params": {"rev.size": 60, "rev.damp": 50, "rev.predelay": 15, "l1.on": 1, "l1.engine": 1, "l1.e1": 0.0, "l1.e2": 50.0,
                         "l1.e3": 50.0, "l1.e4": 0.0, "l1.e5": 0.0, "l1.e6": 100.0, "l1.e7": 50.0, "l1.e8": 100.0, "l1.a.att": 0.001,
                         "l1.a.dec": 1.0, "l1.a.sus": 100, "l1.a.rel": rel, "l1.velAmp": 40 if layers > 1 else 85, "l1.send1": 0,
                         "l1.voices": 24, "l1.volume": 0.0, "l1.f.type": 0, "l2.on": 0, "l3.on": 0, "l4.on": 0, "master.volume": 0.0},
              "sources": {"l1": full}}
    if cfg.get("type"):
        preset["type"] = cfg["type"]   # Roomtone lists it under this kind (else it goes by the name)
    pdir = os.path.join(rt, "Presets", "My Instruments")
    os.makedirs(pdir, exist_ok=True)
    json.dump(preset, open(os.path.join(pdir, full + ".json"), "w"), indent=1)
    print(f"     + in Roomtune as '{full}' (My Instruments)")


def vstpresets(folder):
    out = []
    for d, _, fs in os.walk(os.path.expanduser(folder)):
        for f in sorted(fs):
            if f.lower().endswith(".vstpreset"):
                out.append({"name": os.path.splitext(f)[0], "file": os.path.join(d, f)})
    return out


def run(cfg, dry=False, log=print, plugin=None):
    global print
    print = log
    STOP["now"] = False
    rig = Rig(cfg, dry, plugin)
    out_root = os.path.expandvars(os.path.expanduser(cfg.get("output", "~/Documents/AutoSampler")))
    if cfg.get("preset_folder"):
        cfg = dict(cfg, presets=vstpresets(cfg["preset_folder"]))
        if not cfg["presets"]:
            print(f"No .vstpreset files in {cfg['preset_folder']}.")
            return
    presets = cfg.get("presets")
    if not presets:
        count = int(cfg.get("preset_count", 1))
        presets = [{"name": f"{cfg.get('name', 'Sampled')} {i + 1:02d}"} for i in range(count)]
    how = cfg.get("next_preset")
    done = []
    for i, p in enumerate(presets):
        if STOP["now"]:
            print("Stopped.")
            break
        name = legal(p["name"] if isinstance(p, dict) else str(p))
        print(f"[{i + 1}/{len(presets)}] {name}", flush=True)
        if i > 0 or (how or {}).get("type") == "program" or (isinstance(p, dict) and (p.get("state") or p.get("file"))):
            change_preset(rig, how, i, dry, p)
        wait_for_pixel(cfg.get("ready_pixel"), dry)
        if sample_preset(rig, cfg, name, out_root):
            done.append(name)
    print(f"\nDone: {len(done)} instruments in {os.path.join(out_root, legal(cfg.get('name', 'Sampled')))}")


def pick():
    import pyautogui
    print("Move the mouse over the spot to watch or click. Ctrl+C to stop.")
    try:
        while True:
            x, y = pyautogui.position()
            print(f"\r  x={x:5d}  y={y:5d}  colour={pyautogui.pixel(x, y)}      ", end="", flush=True)
            time.sleep(0.3)
    except KeyboardInterrupt:
        print()


def devices():
    import mido
    import sounddevice as sd
    print("MIDI outputs:")
    for o in mido.get_output_names():
        print("  ", o)
    print("Audio inputs:")
    for i, d in enumerate(sd.query_devices()):
        if d["max_input_channels"] > 0:
            print(f"   {i}: {d['name']}  ({d['max_input_channels']} ch)")


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if "--roomtone" in sys.argv:
        sys.argv.remove("--roomtone")
    if cmd == "pick":
        pick()
    elif cmd == "devices":
        devices()
    elif cmd == "run" and len(sys.argv) > 2:
        run(json.load(open(sys.argv[2])))
    elif cmd == "test":
        out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "test-output")
        run({"output": out, "presets": [{"name": "Test Tone A"}, {"name": "Test Tone B"}],
             "notes": {"low": "C3", "high": "C5", "step": 12}, "velocities": [64, 120], "hold": 0.5, "release": 0.5, "gap": 0}, dry=True)
    else:
        print(__doc__)
