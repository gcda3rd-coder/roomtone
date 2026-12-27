#!/usr/bin/env python3
"""Roomtone AutoSampler: samples your instruments (VST3s in a standalone host, hardware synths, apps) note by note and
preset by preset, without you playing anything, and turns each preset into a Roomtone instrument (My Instruments).

How it works
  - plays every note (and loudness layer) over MIDI and records what comes back on an audio input
  - changes preset on its own: MIDI program change, a key press (e.g. the right arrow), or a mouse click on the
    plug-in's "next preset" button
  - waits for the instrument to be ready with a simple pixel colour check on the screen (e.g. a "loading" light or
    a preset name area), and for each note to ring out with a silence check
  - writes FLAC samples, an .sfz map and a Roomtone preset for each preset sampled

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
    def __init__(self, cfg, dry=False):
        self.cfg, self.dry = cfg, dry
        self.sr = int(cfg.get("samplerate", 48000))
        self.ch = int(cfg.get("channels", 2))
        self.midi = None
        self.chan = int(cfg.get("midi_channel", 1)) - 1
        if not dry:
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
        self.midi.send(self.mido.Message(kind, channel=self.chan, **kw))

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
        rec = self.sd.rec(int(total * self.sr), samplerate=self.sr, channels=self.ch, dtype="float32")
        time.sleep(0.05)
        self.send("note_on", note=note, velocity=vel)
        time.sleep(hold)
        self.send("note_off", note=note, velocity=0)
        self.sd.wait()
        return rec

    def panic(self):
        if not self.dry:
            self.send("control_change", control=123, value=0)   # all notes off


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


def change_preset(rig, how, index, dry=False):
    """how: {"type": "program", "bank_msb": 0} | {"type": "key", "key": "right"} | {"type": "click", "x": .., "y": ..}"""
    if dry or not how:
        return
    t = how.get("type", "program")
    if t == "program":
        if "bank_msb" in how:
            rig.send("control_change", control=0, value=int(how["bank_msb"]))
        rig.send("program_change", program=int(how.get("first", 0)) + index)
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


def sample_preset(rig, cfg, name, out_root):
    notes = list(range(note_number(cfg["notes"]["low"]), note_number(cfg["notes"]["high"]) + 1, int(cfg["notes"].get("step", 3))))
    vels = [int(v) for v in cfg.get("velocities", [100])]
    hold, release = float(cfg.get("hold", 2.0)), float(cfg.get("release", 1.5))
    takes = {}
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
        print(f"  !! {name}: no sound came in (check the audio input and that the instrument plays). Skipped.")
        return None
    gain = 10 ** (-1 / 20) / peak   # one level for the whole instrument, so soft stays soft
    inst = os.path.join(out_root, "Instruments", "My Instruments")
    wav_dir = os.path.join(inst, name)
    os.makedirs(wav_dir, exist_ok=True)
    for f in os.listdir(wav_dir):
        os.remove(os.path.join(wav_dir, f))
    lines = [f"// {name} - sampled with Roomtone AutoSampler (for your own use)", "<control>", f"default_path={name}/", "<global>",
             f"ampeg_release={min(3.0, max(0.05, release * 0.5)):.2f}", ""]
    regions = []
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
            regions.append({"file": fn, "note": n, "lo": bounds[i], "hi": bounds[i + 1] - 1, "lv": vb[li], "hv": vb[li + 1] - 1, "loop": loop})
    open(os.path.join(inst, name + ".sfz"), "w").write("\n".join(lines) + "\n")
    if cfg.get("decent_sampler", True):
        decent_sampler(os.path.join(inst, name + ".dspreset"), name, regions, min(3.0, max(0.05, release * 0.5)))
    preset = {"name": name, "category": "My Instruments", "author": "Me", "phrase": "keys",
              "params": {"rev.size": 60, "rev.damp": 50, "rev.predelay": 15, "l1.on": 1, "l1.engine": 1, "l1.e1": 0.0, "l1.e2": 50.0,
                         "l1.e3": 50.0, "l1.e4": 0.0, "l1.e5": 0.0, "l1.e6": 100.0, "l1.e7": 50.0, "l1.e8": 100.0, "l1.a.att": 0.001,
                         "l1.a.dec": 1.0, "l1.a.sus": 100, "l1.a.rel": round(min(3.0, max(0.05, release * 0.5)), 2),
                         "l1.velAmp": 40 if len(vels) > 1 else 85, "l1.send1": 0, "l1.voices": 24, "l1.volume": 0.0, "l1.f.type": 0,
                         "l2.on": 0, "l3.on": 0, "l4.on": 0, "master.volume": 0.0},
              "sources": {"l1": name}}
    pdir = os.path.join(out_root, "Presets", "My Instruments")
    os.makedirs(pdir, exist_ok=True)
    json.dump(preset, open(os.path.join(pdir, name + ".json"), "w"), indent=1)
    print(f"  ok {name}: {len(notes) * len(vels)} samples -> {inst}", flush=True)
    return name


STOP = {"now": False}   # the app's Stop button


def run(cfg, dry=False, log=print):
    global print
    print = log
    STOP["now"] = False
    rig = Rig(cfg, dry)
    out_root = os.path.expandvars(os.path.expanduser(cfg.get("output", "~/Documents/Roomtone/My Instruments")))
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
        if i > 0 or (how or {}).get("type") == "program":
            change_preset(rig, how, i, dry)
        wait_for_pixel(cfg.get("ready_pixel"), dry)
        if sample_preset(rig, cfg, name, out_root):
            done.append(name)
    print(f"\nDone: {len(done)} instruments in {out_root}. Open Roomtone: they're under My Instruments (Browse > Instruments).")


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
