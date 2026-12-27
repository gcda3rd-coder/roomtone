#!/usr/bin/env python3
"""Roomtone Transitions: risers, downlifters, builds, reverse cymbals, impacts, sub drops and whooshes.

Every sound is synthesised here from scratch (noise, oscillators, filters, reverb), so they are Roomtone's own and
free to ship (CC0). Tempo-synced ones are made at 120 BPM in 1, 2, 4 and 8-bar lengths and follow the song's tempo
when placed; one-shots (impacts, drops, whooshes) play as they are.

    python3 make_transitions.py <out folder>        (needs libtrdsp.so built from dsp.c)
"""
import ctypes, json, os, sys
import numpy as np
import soundfile as sf

SR = 48000
BPM = 120.0
BAR = 4 * 60.0 / BPM
out = sys.argv[1] if len(sys.argv) > 1 else "Transitions"
lib = ctypes.CDLL(os.environ.get("TRDSP", "/home/claude/tools/libtrdsp.so"))
fp = ctypes.POINTER(ctypes.c_float)
rng = np.random.default_rng(20261227)

def f32(a): return np.ascontiguousarray(a, dtype=np.float32)
def ptr(a): return a.ctypes.data_as(fp)

def svf(x, cutoff, res=0.3, mode=0):
    x = f32(x); y = np.zeros_like(x); c = f32(np.broadcast_to(cutoff, x.shape))
    lib.svf(ptr(x), ptr(y), len(x), ptr(c), ctypes.c_float(res), mode, ctypes.c_float(SR))
    return y

def reverb(x, size=0.8, damp=0.4):
    x = f32(x); l = np.zeros_like(x); r = np.zeros_like(x)
    lib.reverb(ptr(x), ptr(l), ptr(r), len(x), ctypes.c_float(size), ctypes.c_float(damp), ctypes.c_float(SR))
    return np.stack([l, r], 1)

def t_axis(sec): return np.arange(int(sec * SR)) / SR
def expcurve(a, b, u, shape=1.0): return a * (b / a) ** (u ** shape)          # exponential sweep a -> b
def db(x): return 10 ** (x / 20)
def noise(n): return rng.standard_normal(n).astype(np.float32)

def saw(freq):   # band-limited-ish saw from a varying frequency (polyBLEP)
    ph = np.cumsum(freq / SR) % 1.0
    dt = freq / SR
    y = 2 * ph - 1
    m = ph < dt; t = ph[m] / dt[m]; y[m] -= t + t - t * t - 1
    m = ph > 1 - dt; t = (ph[m] - 1) / dt[m]; y[m] -= t * t + t + t + 1
    return y

def stereo(l, r=None): return np.stack([l, l if r is None else r], 1)

def finish(x, tail_fade=0.01, head_fade=0.002, peak=-1.0, hp=30.0):
    x = np.asarray(x, dtype=np.float64)
    if x.ndim == 1: x = stereo(x)
    if hp:   # no rumble below the music (reverb tails, DC)
        x = np.stack([svf(x[:, 0], hp, 0.0, 2), svf(x[:, 1], hp, 0.0, 2)], 1).astype(np.float64)
    n = len(x)
    h = int(head_fade * SR); x[:h] *= np.linspace(0, 1, h)[:, None]
    f = int(tail_fade * SR); x[n - f:] *= np.linspace(1, 0, f)[:, None]
    x -= x.mean(0)
    pk = np.abs(x).max()
    return (x * db(peak) / pk).astype(np.float32) if pk > 0 else x.astype(np.float32)

def mix_reverb(dry, amount, size=0.85, damp=0.35, tail=0.0):
    if dry.ndim == 1: dry = stereo(dry)
    pad = int(tail * SR)
    d = np.concatenate([dry, np.zeros((pad, 2), np.float32)])
    w = reverb(d.mean(1), size, damp)
    return d * (1 - amount * 0.5) + w * amount

# ---------------------------------------------------------------- the sounds

def noise_riser(sec):
    t = t_axis(sec); u = t / sec
    l, r = noise(len(t)), noise(len(t))
    cut = expcurve(300, 11000, u, 1.3)
    a = svf(l, cut, 0.55, 1) + 0.35 * svf(l, cut * 1.8, 0.2, 2)
    b = svf(r, cut * 1.03, 0.55, 1) + 0.35 * svf(r, cut * 1.85, 0.2, 2)
    width = u ** 1.5                       # narrow at the start, wide at the top
    m, s = (a + b) / 2, (a - b) / 2
    x = stereo(m + s * width, m - s * width) * (db(-30) + (1 - db(-30)) * u[:, None] ** 2.2)
    return mix_reverb(x, 0.3)[:len(t)]

def supersaw_riser(sec, base=110.0):
    t = t_axis(sec); u = t / sec
    f = expcurve(base, base * 4, u, 1.4)
    det = [-25, -15, -7, 0, 7, 15, 25]
    l = sum(saw(f * 2 ** (c / 1200)) * (1 if i % 2 else 0.8) for i, c in enumerate(det))
    r = sum(saw(f * 2 ** ((c + 3) / 1200)) * (0.8 if i % 2 else 1) for i, c in enumerate(det))
    cut = expcurve(250, 14000, u, 1.2)
    l, r = svf(l, cut, 0.35), svf(r, cut, 0.35)
    x = stereo(l, r) * (db(-28) + (1 - db(-28)) * u[:, None] ** 1.8)
    x += stereo(svf(noise(len(t)), cut, 0.2, 2)) * 0.15 * u[:, None] ** 3
    return mix_reverb(x, 0.35)[:len(t)]

def tension_riser(sec):   # Shepard-style: tones that keep rising (endless tension)
    t = t_axis(sec); u = t / sec
    x = np.zeros(len(t))
    octs = 7
    for k in range(octs):
        pos = (k + 1.5 * u) % octs                         # each partial climbs 1.5 octaves over the length
        f = 40 * 2 ** pos
        env = np.exp(-((pos - octs / 2) ** 2) / 2.5)        # bell over the octaves: no start or end is heard
        ph = np.cumsum(f / SR) * 2 * np.pi
        x += np.sin(ph) * env
    x = svf(x, expcurve(800, 9000, u), 0.2)
    trem = 1 + 0.35 * np.sin(2 * np.pi * expcurve(2, 16, u) * t)
    x = x * trem * (db(-24) + (1 - db(-24)) * u ** 1.6)
    return mix_reverb(stereo(x), 0.45)[:len(t)]

def snare_hit(vel=1.0, pitch=1.0, n=int(0.18 * SR)):
    t = np.arange(n) / SR
    body = np.sin(2 * np.pi * 190 * pitch * t * (1 - 0.25 * t / t[-1])) * np.exp(-t / 0.045)
    rattle = svf(noise(n), 4500 * pitch, 0.1, 1) * np.exp(-t / 0.09)
    return (0.7 * body + 1.2 * rattle) * vel

def snare_build(sec):
    n = int(sec * SR); x = np.zeros(n)
    bars = sec / BAR
    # steps per beat: quarter notes, then eighths, sixteenths, thirty-seconds in the last part
    plan = [(0.0, 1), (0.25, 2), (0.5, 4), (0.75, 8)] if bars >= 2 else [(0.0, 2), (0.5, 4), (0.75, 8)]
    beat = 60.0 / BPM; tpos = 0.0
    while tpos < sec - 1e-6:
        u = tpos / sec
        per = [p for s, p in plan if u >= s - 1e-9][-1]
        hit = snare_hit(0.35 + 0.65 * u ** 1.4, 1 + 0.5 * u)
        i = int(tpos * SR); m = min(len(hit), n - i)
        x[i:i + m] += hit[:m]
        tpos += beat / per
    u = np.arange(n) / n
    x = svf(x, expcurve(120, 3000, u), 0.1, 2)
    return mix_reverb(stereo(x), 0.25)[:n]

def cymbal(sec):
    n = int(sec * SR); t = np.arange(n) / SR
    parts = sum(np.sign(np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28))) for f in [205.3, 304.4, 369.6, 522.7, 540.0, 800.0])
    metal = svf(parts / 6, 7000, 0.3, 2)
    hiss = svf(noise(n), 9000, 0.1, 2)
    env = np.exp(-t / (sec * 0.32))
    x = (0.5 * metal + hiss) * env
    return mix_reverb(stereo(svf(x, 6000, 0.2, 2) + 0.4 * x), 0.3)[:n]

def reverse_cymbal(sec):
    x = cymbal(sec)[::-1].copy()
    return x * np.linspace(0.2, 1, len(x))[:, None]

def reverse_swell(sec):   # a chord into a big reverb, played backwards: swells into the downbeat
    stab = int(0.25 * SR); t = np.arange(stab) / SR
    chord = sum(saw(np.full(stab, f)) for f in [220.0, 261.6, 329.6, 440.0, 523.3])
    chord = svf(chord, 3000, 0.2) * np.exp(-t / 0.08)
    n = int(sec * SR)
    d = np.zeros(n, np.float32); d[:stab] = chord
    w = reverb(d, 0.97, 0.3)
    x = w[::-1].copy()
    return x * np.linspace(0, 1, n)[:, None] ** 1.5

def noise_down(sec):
    t = t_axis(sec); u = t / sec
    l, r = noise(len(t)), noise(len(t))
    cut = expcurve(10000, 250, u, 0.7)
    x = stereo(svf(l, cut, 0.5, 1), svf(r, cut * 1.02, 0.5, 1)) * (1 - u[:, None]) ** 1.8
    return mix_reverb(x, 0.35)[:len(t)]

def synth_down(sec, base=440.0):
    t = t_axis(sec); u = t / sec
    f = expcurve(base, base / 4, u, 0.7)
    l = sum(saw(f * 2 ** (c / 1200)) for c in (-18, -6, 6, 18))
    r = sum(saw(f * 2 ** ((c + 4) / 1200)) for c in (-18, -6, 6, 18))
    cut = expcurve(12000, 300, u, 0.8)
    x = stereo(svf(l, cut, 0.3), svf(r, cut, 0.3)) * (1 - u[:, None]) ** 1.4
    return mix_reverb(x, 0.35)[:len(t)]

def sub_drop(sec=2.5, f0=72, f1=30):
    t = t_axis(sec)
    f = f1 + (f0 - f1) * np.exp(-t / 0.35)
    x = np.sin(np.cumsum(f / SR) * 2 * np.pi) * np.exp(-t / (sec * 0.45))
    x = np.tanh(1.6 * x) / np.tanh(1.6)
    return stereo(x)

def impact(sec=4.0, big=False):
    t = t_axis(sec)
    f = 38 + 90 * np.exp(-t / 0.12)
    boom = np.tanh(2.5 * np.sin(np.cumsum(f / SR) * 2 * np.pi) * np.exp(-t / (1.4 if big else 0.8)))
    crack = svf(noise(len(t)), 2500, 0.1, 1) * np.exp(-t / 0.03)
    body = svf(noise(len(t)), 300, 0.4, 1) * np.exp(-t / 0.25)
    x = 0.9 * boom + 0.8 * crack + 0.6 * body
    if big:
        metal = cymbal(sec)[:, 0] * 0.35
        x = x + metal
    return mix_reverb(stereo(x), 0.5 if big else 0.35, size=0.92)[:len(t)]

def whoosh(sec, up=True, pan=False):
    t = t_axis(sec); u = t / sec
    shape = np.sin(np.pi * u) ** 1.5 if not up else u ** 2 * np.exp(-((u - 0.85) / 0.25) ** 2) * 2.5
    cut = expcurve(400, 8000, u) if up else 400 + 7600 * np.sin(np.pi * u)
    x = svf(noise(len(t)), cut, 0.6, 1) * shape
    if pan:
        p = u * np.pi / 2
        return mix_reverb(np.stack([x * np.cos(p), x * np.sin(p)], 1), 0.3)[:len(t)]
    return mix_reverb(stereo(x), 0.3)[:len(t)]

def crash(sec=5.0):
    x = cymbal(sec)
    t = t_axis(sec)
    x[:, 0] += svf(noise(len(t)), 3000, 0.1, 2) * np.exp(-t / 0.05) * 0.6
    x[:, 1] += svf(noise(len(t)), 3000, 0.1, 2) * np.exp(-t / 0.05) * 0.6
    return x

# ---------------------------------------------------------------- the set

entries = []
def save(cat, name, x, bars=None, drop=False, tail=0.01, peak=-1.0, hp=30.0):
    os.makedirs(os.path.join(out, cat), exist_ok=True)
    fn = f"{cat}/{name}.flac"
    sf.write(os.path.join(out, fn), finish(x, tail_fade=tail, peak=peak, hp=hp), SR, subtype="PCM_24")
    e = {"file": fn, "name": name, "category": cat}
    if bars: e.update({"bpm": BPM, "beats": bars * 4.0})   # follows the song's tempo
    else: e.update({"oneShot": True, "seconds": round(len(x) / SR, 2)})
    if drop: e["endsOnDrop"] = True                         # placed so it ends on the next bar
    entries.append(e)
    print(fn, flush=True)

LEN = {1: "1 bar", 2: "2 bars", 4: "4 bars", 8: "8 bars"}
for bars in (1, 2, 4, 8):
    sec = bars * BAR
    save("Risers", f"Noise Riser {LEN[bars]}", noise_riser(sec), bars, True)
    save("Risers", f"Supersaw Riser {LEN[bars]}", supersaw_riser(sec), bars, True)
    save("Risers", f"Tension Riser {LEN[bars]}", tension_riser(sec), bars, True)
    save("Builds", f"Snare Build {LEN[bars]}", snare_build(sec), bars, True)
    save("Reverse", f"Reverse Cymbal {LEN[bars]}", reverse_cymbal(sec), bars, True)
    if bars <= 4:
        save("Reverse", f"Reverse Swell {LEN[bars]}", reverse_swell(sec), bars, True)
        save("Downlifters", f"Noise Downlifter {LEN[bars]}", noise_down(sec), bars, tail=0.05)
        save("Downlifters", f"Synth Downlifter {LEN[bars]}", synth_down(sec), bars, tail=0.05)
save("Impacts", "Impact Boom", impact(4.0), tail=0.3)
save("Impacts", "Cinematic Impact", impact(6.0, True), tail=0.5)
save("Impacts", "Drop Crash", crash(5.0), tail=0.5)
save("Impacts", "Sub Drop", sub_drop(2.5), tail=0.2, peak=-3.0, hp=18.0)
save("Impacts", "Deep Sub Drop", sub_drop(4.0, 60, 24), tail=0.3, peak=-3.0, hp=18.0)
save("Whooshes", "Whoosh Up", whoosh(1.0, True), tail=0.05)
save("Whooshes", "Whoosh Long", whoosh(2.0, True), tail=0.05)
save("Whooshes", "Swoosh Pass", whoosh(1.2, False, pan=True), tail=0.05)
save("Whooshes", "Swoosh Short", whoosh(0.6, False), tail=0.03)

ORDER = ["Risers", "Builds", "Reverse", "Downlifters", "Impacts", "Whooshes"]
entries.sort(key=lambda e: (ORDER.index(e["category"]), e["name"].split(" ")[0:2], e.get("beats", 0)))
json.dump(entries, open(os.path.join(out, "transitions.json"), "w"), indent=1)
open(os.path.join(out, "LICENSE.txt"), "w").write(
    "Roomtone Transitions: synthesised from scratch by Roomtone's own tools (Tools/transitions).\n"
    "CC0 1.0 Universal (public domain): use them in anything, no credit needed.\n")
print(len(entries), "transitions")
