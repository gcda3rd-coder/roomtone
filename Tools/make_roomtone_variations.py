#!/usr/bin/env python3
"""More sounds from the Roomtone Instruments recordings (Freesound CC0 + VSCO-2-CE CC0).

No new recordings: each new sound is one of the existing instruments played a different way by Blenda's engine
(filter, envelope, vibrato, effects, octave and unison layers) or two of them layered. They are written next to the
originals in Presets/<Category>/ and marked "variation" so running this again replaces them.

    python3 make_roomtone_variations.py /path/to/RoomtoneInstruments
"""
import copy, glob, json, os, sys

root = sys.argv[1] if len(sys.argv) > 1 else "/home/claude/RoomtoneInstruments"
P = os.path.join(root, "Presets")

# remove an earlier run's sounds
for f in glob.glob(os.path.join(P, "*", "*.json")):
    if "variation" in json.load(open(f)).get("tags", []):
        os.remove(f)

base = {}
for f in sorted(glob.glob(os.path.join(P, "*", "*.json"))):
    j = json.load(open(f))
    base[j["name"]] = j

looped = set()
for f in glob.glob(os.path.join(root, "Instruments", "*", "*.sfz")):
    if "loop_mode" in open(f, errors="ignore").read():
        looped.add(os.path.splitext(os.path.basename(f))[0])

def layer_params(p, src, dst):
    """copy layer src's parameters (lN.*) to layer dst"""
    out = {}
    for k, v in p.items():
        if k.startswith(src + "."):
            out[dst + k[len(src):]] = v
    return out

def make(src, name, category=None, params=None, extra_layers=(), tags=(), macros=None, phrase=None):
    j = copy.deepcopy(base[src])
    j["name"] = name
    if category: j["category"] = category
    j["tags"] = list(dict.fromkeys(j.get("tags", []) + list(tags) + ["variation"]))
    j["comment"] = f"Made from {src}" + (" + " + " + ".join(s for s, _ in extra_layers) if extra_layers else "")
    if phrase: j["phrase"] = phrase
    p = j["params"]
    p.update(params or {})
    for i, (other, over) in enumerate(extra_layers):
        lay = f"l{i + 2}"
        o = base[other]
        p.update(layer_params(o["params"], "l1", lay))
        p[lay + ".on"] = 1
        p.update({lay + "." + k: v for k, v in over.items()})
        j["sources"][lay] = o["sources"]["l1"]
    if macros is not None: j["macros"] = macros
    out = os.path.join(P, j["category"], name + ".json")
    if os.path.exists(out) or name in base:   # an instrument already has that name: another word for the same idea
        for a, b in ALT.items():
            if name.endswith(" " + a):
                name = name[: -len(a)] + b
                break
        j["name"] = name
        out = os.path.join(P, j["category"], name + ".json")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    assert not os.path.exists(out), out
    json.dump(j, open(out, "w"), indent=1)
    made.append((j["category"], name))

made = []
ALT = {"Vibrato": "Singing", "Soft": "Mellow", "Wide": "Spread", "Lo-Fi": "Dusty", "Octaves": "Doubled", "Swell": "Bloom",
       "Short": "Staccato", "Echo": "Tail", "Tremolo": "Pulse", "Sub Octave": "Deep"}
SHORT = {"Click Bass", "Contrabass Pizzicato", "Cello Pizzicato", "Violin Pizzicato", "Violin Spiccato",
         "Trumpet Staccato", "Harp", "Kalimba", "Plucked Guitar", "Marimba", "Steel Tongue Drum", "Toy Glockenspiel",
         "Tubular Bells"}
BASS = {"Click Bass", "Contrabass Pizzicato", "Double Bass", "Solo Contrabass", "Tuba", "Bassoon"}

for name, j in base.items():
    cat = j["category"]
    if cat == "Drums":
        # kits: a crushed lo-fi one and a big room one
        make(name, name + " Lo-Fi", params={"l1.fx1.type": 12, "l1.fx1.p1": 35, "l1.fx1.mix": 55,
                                            "l1.f.type": 2, "l1.f.cutoff": 6000, "l1.f.key": 0, "l1.f.env": 0,
                                            "l1.f.vel": 0, "l1.f.res": 10})
        make(name, name + " Room", params={"l1.fx1.type": 6, "l1.fx1.p1": 60, "l1.fx1.mix": 100, "l1.send1": 30,
                                           "rev.size": 45})
        continue
    sustains = name in looped and name not in SHORT
    # 1. Soft: darker, gentler start
    make(name, name + (" Mellow" if name + " Soft" in base else " Soft"), params={"l1.f.type": 1, "l1.f.cutoff": 2200 if name not in BASS else 900,
                                       "l1.f.res": 5, "l1.f.key": 60, "l1.f.env": 0, "l1.f.vel": 40,
                                       "l1.a.att": 0.02 if not sustains else 0.08,
                                       "l1.a.rel": max(0.5, j["params"].get("l1.a.rel", 0.3) * 1.5),
                                       "l1.velAmp": 60})
    # 2. Wide: ensemble chorus, a little more room
    make(name, name + " Wide", params={"l1.fx1.type": 2, "l1.fx1.p1": 45, "l1.fx1.p2": 35, "l1.fx1.mix": 45,
                                       "l1.send1": min(100, j["params"].get("l1.send1", 10) + 12)})
    # 3. Lo-Fi: crushed and filtered, wobbly
    make(name, name + " Lo-Fi", params={"l1.fx1.type": 12, "l1.fx1.p1": 30, "l1.fx1.mix": 45,
                                        "l1.f.type": 2, "l1.f.cutoff": 3500, "l1.f.res": 10, "l1.f.key": 0,
                                        "l1.f.env": 0, "l1.f.vel": 0,
                                        "l1.lfo1.shape": 0, "l1.lfo1.rate": 0.6, "l1.lfo1.delay": 0,
                                        "l1.lfo1.pitch": 6})
    # 4. Octave: the same sound an octave up (down for basses) underneath
    up = -12 if name in BASS else 12
    make(name, name + (" Sub Octave" if up < 0 else " Octaves"),
         extra_layers=[(name, {"transpose": up, "volume": -9 if up > 0 else -6})])
    if sustains:
        # 5. Swell: slow fade-in pad
        make(name, name + " Swell", params={"l1.a.att": 1.2, "l1.a.rel": 2.5, "l1.a.sus": 100,
                                            "l1.send1": 45, "l1.send2": 15, "l1.f.type": 1, "l1.f.cutoff": 5000,
                                            "l1.f.res": 5, "l1.f.key": 50, "l1.f.env": 0, "l1.f.vel": 0},
             tags=["pad"])
        # 6. Vibrato: delayed, singing vibrato
        make(name, name + " Vibrato", params={"l1.lfo1.shape": 0, "l1.lfo1.rate": 5.2, "l1.lfo1.delay": 0.5,
                                              "l1.lfo1.pitch": 18})
        # 7. Short: a staccato version of a held instrument
        make(name, name + " Short", params={"l1.a.att": 0.003, "l1.a.dec": 0.5, "l1.a.sus": 35,
                                            "l1.a.rel": 0.15, "l1.send1": 12})
    else:
        # 5. Long Tail: a plucked or struck instrument ringing out into echo and reverb
        make(name, name + " Echo", params={"l1.send1": 35, "l1.send2": 30, "l1.a.rel": 1.6})
        # 6. Tremolo: pulsing
        make(name, name + " Tremolo", params={"l1.lfo1.shape": 0, "l1.lfo1.rate": 6, "l1.lfo1.delay": 0,
                                              "l1.lfo1.amp": 45})

# layered blends of two instruments
BLENDS = [
    ("Upright Piano", "Violin Section", "Piano and Strings", "Pianos", {"volume": -8, "a.att": 0.25, "a.rel": 1.2}),
    ("Reverb Grand", "Bell Pad", "Grand and Pad", "Pianos", {"volume": -10, "a.att": 0.5, "a.rel": 2}),
    ("Studio Upright", "Tubular Bells", "Upright and Bells", "Pianos", {"volume": -12}),
    ("Harp", "Flute", "Harp and Flute", "Plucked", {"volume": -8, "a.att": 0.1}),
    ("Kalimba", "Marimba", "Kalimba and Marimba", "Mallets & Bells", {"volume": -6}),
    ("Toy Glockenspiel", "Wine Glass", "Glass Glockenspiel", "Mallets & Bells", {"volume": -8}),
    ("Cello Section", "Viola Section", "Low Strings", "Strings", {"volume": -4}),
    ("Violin Section", "Cello Section", "String Ensemble", "Strings", {"volume": -5, "transpose": -12}),
    ("Violin Pizzicato", "Cello Pizzicato", "Pizzicato Ensemble", "Strings", {"volume": -4, "transpose": -12}),
    ("French Horn", "Trombone", "Horn Section", "Brass", {"volume": -5}),
    ("Trumpet", "French Horn", "Brass Ensemble", "Brass", {"volume": -6, "transpose": -12}),
    ("Flute", "Clarinet", "Woodwind Duo", "Woodwinds", {"volume": -6, "transpose": -12}),
    ("Oboe", "Bassoon", "Double Reeds", "Woodwinds", {"volume": -6, "transpose": -12}),
    ("Pipe Organ Soft", "Violin Section", "Organ and Strings", "Keys", {"volume": -8, "a.att": 0.3}),
    ("Rotary Organ", "Harmonium", "Gospel Organ", "Keys", {"volume": -8}),
    ("Double Bass", "Click Bass", "Click Upright Bass", "Basses", {"volume": -8}),
    ("Contrabass Pizzicato", "Tuba", "Brass Bass", "Basses", {"volume": -10, "a.dec": 0.4, "a.sus": 0}),
    ("Saw Oscillator", "Violin Section", "Synth Strings", "Synths", {"volume": -7}),
    ("PWM Lead", "Flute", "Breathy Lead", "Synths", {"volume": -8}),
    ("Bell Pad", "FM Strings", "Glass Pad", "Pads", {"volume": -6}),
    ("Fuzz Pad", "Cello Section", "Dark Pad", "Pads", {"volume": -6, "a.att": 0.6, "transpose": -12}),
    ("Plucked Guitar", "Harp", "Guitar and Harp", "Plucked", {"volume": -8}),
    ("Steel Tongue Drum", "Bell Pad", "Tongue Drum Pad", "Mallets & Bells", {"volume": -12, "a.att": 0.4}),
]
for a, b, name, cat, over in BLENDS:
    if a in base and b in base:
        make(a, name, category=cat, extra_layers=[(b, over)], tags=["layered"])

print(len(made), "new sounds")
for c in sorted(set(c for c, _ in made)):
    print(f"  {c}: {sum(1 for x, _ in made if x == c)}")
