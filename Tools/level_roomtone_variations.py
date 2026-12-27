#!/usr/bin/env python3
"""Levels the sounds made by make_roomtone_variations.py to the instrument they're made from (same loudness, so
switching sounds doesn't jump), using Blenda's offline renderer. Sounds that still can't be matched are removed.

    python3 level_roomtone_variations.py <RoomtoneInstruments> <blenda_render>
"""
import glob, json, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
root, render = sys.argv[1], sys.argv[2]
P = os.path.join(root, "Presets")
PH = ("chords", "pad", "bass", "lead", "keys", "drums")

def loud(f):
    j = json.load(open(f))
    ph = j.get("phrase", "chords")
    o = subprocess.run([render, "-", "--preset", f, "--library", os.path.join(root, "Instruments"),
                        "--phrase", ph if ph in PH else "chords", "--measure"], capture_output=True, text=True)
    w = o.stdout.split()
    return float(w[1]), float(w[4])

files = sorted(glob.glob(os.path.join(P, "*", "*.json")))
info = {f: json.load(open(f)) for f in files}
src_file = {j["name"]: f for f, j in info.items() if "variation" not in j.get("tags", [])}
var = [f for f, j in info.items() if "variation" in j.get("tags", [])]
pool = ThreadPoolExecutor(os.cpu_count() or 2)
ref = dict(zip(src_file, pool.map(lambda n: loud(src_file[n])[0], src_file)))

def target(j):
    src = j["comment"].replace("Made from ", "").split(" + ")[0]
    return ref[src]

def adjust(f, db):
    j = json.load(open(f))
    p = j["params"]
    # the master first (room up to +6), then the layers
    m = p.get("master.volume", 0.0)
    nm = max(-60.0, min(6.0, m + db))
    p["master.volume"] = round(nm, 2)
    rest = db - (nm - m)
    if abs(rest) > 0.05:
        for l in ("l1", "l2", "l3", "l4"):
            if p.get(l + ".on", 0):
                p[l + ".volume"] = round(max(-60.0, min(6.0, p.get(l + ".volume", -6.0) + rest)), 2)
    json.dump(j, open(f, "w"), indent=1)

for rnd in range(3):
    res = list(pool.map(loud, var))
    off = []
    for f, (l, pk) in zip(var, res):
        d = target(info[f]) - l
        if abs(d) > 1.0: off.append((f, d))
    print(f"pass {rnd + 1}: {len(off)} of {len(var)} more than 1 dB off", flush=True)
    if not off: break
    for f, d in off: adjust(f, d)

res = list(pool.map(loud, var))
removed = []
for f, (l, pk) in zip(var, res):
    if abs(target(info[f]) - l) > 3.0 or l < -40:
        removed.append(os.path.relpath(f, P)); os.remove(f)
print(len(var) - len(removed), "sounds kept;", len(removed), "removed:", ", ".join(removed))
