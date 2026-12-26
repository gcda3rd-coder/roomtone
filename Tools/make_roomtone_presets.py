# Roomtone Sounds presets: Blenda sounds built on Roomtone's own sample instruments (Tools/build_roomtone_sounds.py).
#   python3 Tools/make_roomtone_presets.py <out_dir>/Presets
# Then level them:  python3 <Blenda>/Tools/presets/level_presets.py <out>/Presets <out>/Instruments <blenda_render>
import json
import os
import sys

FX = {"chorus": 1, "ensemble": 2, "phaser": 3, "flanger": 4, "drive": 5, "comp": 6, "delay": 7, "reverb": 8,
      "rotary": 9, "tremolo": 10, "autopan": 11, "crush": 12, "filter": 13}
FILTER = {"lp24": 1, "lp12": 2, "bp": 3, "hp": 4}


def layer(src, vol=0.0, att=0.001, dec=1.0, sus=100, rel=0.5, rev=15, dly=0, drums=False, loop=True, tone=50,
          width=50, start=0, voices=None, vel=85, veltone=50, fx=(), filt=None, transpose=0, fine=0, pan=0, lfo=None):
    p = {"on": 1, "engine": 1, "e1": float(start), "e2": float(tone), "e3": float(width),
         "e4": 0.0 if drums or not loop else 100.0, "e5": 0.0, "e6": 0.0 if drums else 100.0, "e7": float(veltone),
         "e8": 100.0, "a.att": att, "a.dec": dec, "a.sus": sus, "a.rel": rel, "velAmp": vel, "send1": rev,
         "voices": voices or (32 if drums else 24), "volume": vol}
    if dly:
        p["send2"] = dly
    p["f.type"] = 0
    if filt:
        p["f.type"], p["f.cutoff"], p["f.res"] = FILTER[filt[0]], filt[1], filt[2] if len(filt) > 2 else 10
    for i, f in enumerate(fx[:2]):
        t, p1, p2, p3, mix = f
        p[f"fx{i + 1}.type"], p[f"fx{i + 1}.p1"], p[f"fx{i + 1}.p2"], p[f"fx{i + 1}.p3"], p[f"fx{i + 1}.mix"] = FX[t], p1, p2, p3, mix
    if transpose:
        p["transpose"] = transpose
    if fine:
        p["fine"] = fine
    if pan:
        p["pan"] = pan
    if lfo:   # (rate, amp, dest) dest: pitch / cutoff
        p["lfo1.rate"], p[f"lfo1.{lfo[2]}"] = lfo[0], lfo[1]
        p["lfo1.delay"] = lfo[3] if len(lfo) > 3 else 0.3
    return src, p


PRESETS = []


def preset(cat, name, phrase, layers, tags=(), rev=(55, 45, 20), dly=None, master=3.0, comment=""):
    params = {"rev.size": rev[0], "rev.damp": rev[1], "rev.predelay": rev[2]}
    if dly:
        params["dly.div"], params["dly.fb"], params["dly.level"] = dly
    sources = {}
    for i, (src, p) in enumerate(layers):
        k = f"l{i + 1}"
        sources[k] = src
        for a, b in p.items():
            params[f"{k}.{a}"] = b
    for i in range(len(layers), 4):
        params[f"l{i + 1}.on"] = 0
    params["master.volume"] = master
    n = len(layers)
    macros = [dict(macro=1, param="l1.e2", depth=0.35), dict(macro=2, param="l1.a.att", depth=0.3),
              dict(macro=3, param="l1.a.rel", depth=0.3), dict(macro=4, param="l1.send1", depth=0.5),
              dict(macro=8, param="l1.e3", depth=0.4)]
    if n > 1:
        macros += [dict(macro=1, param="l2.e2", depth=0.35), dict(macro=4, param="l2.send1", depth=0.5),
                   dict(macro=5, param="l1.volume", depth=-0.15), dict(macro=5, param="l2.volume", depth=0.15)]
    macros += [dict(macro=7, param="l1.e7", depth=0.4), dict(macro=6, param="l1.send2", depth=0.4)]
    PRESETS.append(dict(name=name, category=cat, author="Roomtone Sounds", comment=comment, tags=list(tags),
                        phrase=phrase, params=params, sources=sources, macros=macros,
                        macroNames=["Tone", "Attack", "Release", "Space", "Blend", "Echo", "Character", "Width"]))


# ---------------------------------------------------------------- Pianos
S = "Salamander Grand"
preset("Pianos", "Salamander Concert Grand", "keys", [layer(S, rel=0.6, rev=24, voices=32)], ("grand", "concert"), rev=(74, 45, 22))
preset("Pianos", "Salamander Studio Grand", "keys", [layer(S, rel=0.45, rev=10, voices=32, fx=[("comp", 30, 50, 50, 100)])], ("grand", "pop", "close"), rev=(40, 55, 10))
preset("Pianos", "Salamander Bright Pop", "chords", [layer(S, tone=68, rel=0.4, rev=14, voices=32, veltone=65, fx=[("comp", 45, 60, 55, 100)])], ("grand", "bright", "pop"), rev=(45, 40, 12))
preset("Pianos", "Salamander Warm Ballad", "keys", [layer(S, tone=36, rel=0.9, rev=30, voices=32, vel=75)], ("grand", "warm", "ballad"), rev=(80, 60, 30))
preset("Pianos", "Salamander Felt", "keys", [layer(S, tone=22, rel=0.7, rev=26, voices=32, vel=60, filt=("lp12", 1800, 5))], ("felt", "soft", "intimate"), rev=(60, 70, 18))
preset("Pianos", "Salamander Cathedral", "keys", [layer(S, rel=1.6, rev=55, voices=32)], ("grand", "ambient", "hall"), rev=(96, 40, 45))
preset("Pianos", "Salamander Lo-Fi Keys", "chords", [layer(S, tone=40, rel=0.5, rev=18, voices=32, filt=("lp12", 2500, 15), fx=[("crush", 35, 25, 45, 40), ("tremolo", 12, 25, 0, 100)])], ("lofi", "chill", "beat"), rev=(45, 70, 10))
preset("Pianos", "Salamander Echo Keys", "keys", [layer(S, rel=0.6, rev=24, dly=28, voices=32)], ("grand", "delay"), rev=(70, 50, 20), dly=(8, 38, -14))
preset("Pianos", "Grand and Pad", "chords", [layer(S, rel=0.7, rev=26, voices=32), layer("Chamber Organ", vol=-14, att=0.6, rel=1.2, rev=40, tone=40, voices=16)], ("grand", "layer", "worship"), rev=(85, 50, 30))
U = "Upright No 1"
preset("Pianos", "Upright Parlour", "keys", [layer(U, rel=0.5, rev=18)], ("upright", "room"), rev=(40, 55, 10))
preset("Pianos", "Upright Honky Saloon", "chords", [layer(U, rel=0.4, rev=14, tone=62), layer(U, vol=-4, rel=0.4, rev=14, tone=62, fine=12, pan=-20)], ("upright", "honky-tonk", "detuned"), rev=(35, 50, 8))
preset("Pianos", "Upright Tape", "keys", [layer(U, tone=38, rel=0.5, rev=16, filt=("lp12", 3500, 10), fx=[("drive", 25, 20, 40, 60), ("tremolo", 8, 20, 0, 100)])], ("upright", "lofi", "tape"), rev=(40, 70, 8))
preset("Pianos", "Upright Soft Room", "keys", [layer(U, tone=32, rel=0.8, rev=28, vel=65)], ("upright", "soft"), rev=(65, 65, 20))

# ---------------------------------------------------------------- Keys
T = "TX Piano"
preset("Keys", "TX Digital Piano", "keys", [layer(T, rel=0.5, rev=18, fx=[("chorus", 25, 30, 0, 35)])], ("fm", "80s"), rev=(55, 45, 15))
preset("Keys", "TX Ballad EP", "chords", [layer(T, tone=40, rel=0.8, rev=26, fx=[("ensemble", 40, 30, 0, 45)])], ("fm", "ballad", "80s"), rev=(75, 50, 25))
preset("Keys", "TX Stack", "chords", [layer(T, rel=0.5, rev=18), layer(S, vol=-8, rel=0.6, rev=18, voices=32)], ("fm", "layer", "90s"), rev=(60, 45, 15))
O = "Chamber Organ"
OF = "Chamber Organ Full"
preset("Keys", "Chamber Organ 8 Foot", "chords", [layer(O, rel=0.25, rev=30, vel=30)], ("organ", "pipe"), rev=(80, 45, 25))
preset("Keys", "Chamber Organ Full", "chords", [layer(OF, rel=0.3, rev=34, vel=30)], ("organ", "pipe", "full"), rev=(88, 45, 30))
preset("Keys", "Chapel Organ Soft", "pad", [layer(O, tone=35, att=0.08, rel=0.6, rev=40, vel=20, filt=("lp12", 4000, 5))], ("organ", "soft", "worship"), rev=(92, 55, 35))
preset("Keys", "Gospel Swell Organ", "chords", [layer(OF, att=0.04, rel=0.35, rev=26, vel=40, fx=[("rotary", 25, 0, 60, 100)])], ("organ", "gospel", "rotary"), rev=(60, 50, 15))

# ---------------------------------------------------------------- Woodwinds
AS = "Alto Sax"
preset("Woodwinds", "Alto Sax Smooth", "lead", [layer(AS, att=0.02, rel=0.25, rev=22, voices=8)], ("sax", "rnb", "smooth"), rev=(65, 50, 25))
preset("Woodwinds", "Alto Sax Late Night", "lead", [layer(AS, tone=38, att=0.03, rel=0.35, rev=30, dly=18, voices=8)], ("sax", "jazz", "dark"), rev=(78, 60, 30), dly=(8, 30, -11))
preset("Woodwinds", "Alto Sax Bright Pop", "lead", [layer(AS, tone=64, att=0.015, rel=0.2, rev=16, voices=8, fx=[("comp", 40, 60, 55, 100)])], ("sax", "pop", "bright"), rev=(50, 40, 15))
TS = "Tenor Sax"
preset("Woodwinds", "Tenor Sax Vibrato", "lead", [layer(TS, att=0.02, rel=0.3, rev=24, voices=8)], ("sax", "tenor", "jazz"), rev=(65, 50, 25))
preset("Woodwinds", "Tenor Sax Straight", "lead", [layer("Tenor Sax Straight", att=0.02, rel=0.25, rev=20, voices=8)], ("sax", "tenor"), rev=(60, 50, 20))
preset("Woodwinds", "Tenor Sax Stabs", "chords", [layer("Tenor Sax Staccato", rel=0.15, rev=14, loop=False, voices=16, fx=[("comp", 35, 70, 55, 100)])], ("sax", "stabs", "funk"), rev=(45, 45, 10))
preset("Woodwinds", "Sax Section", "chords", [layer(AS, att=0.02, rel=0.25, rev=20, voices=12, pan=-25), layer("Tenor Sax Straight", vol=-2, att=0.02, rel=0.25, rev=20, voices=12, transpose=-12, pan=25)], ("sax", "section", "horns"), rev=(60, 50, 20))
preset("Woodwinds", "Recorder", "lead", [layer("Alto Recorder", att=0.02, rel=0.2, rev=26, voices=8)], ("recorder", "folk", "baroque"), rev=(70, 50, 25))
preset("Woodwinds", "Ocarina", "lead", [layer("Ocarina", att=0.03, rel=0.25, rev=32, voices=8)], ("ocarina", "game", "folk"), rev=(80, 50, 30))
preset("Woodwinds", "Ocarina Echo Valley", "lead", [layer("Ocarina", att=0.04, rel=0.4, rev=44, dly=32, voices=8)], ("ocarina", "ambient"), rev=(94, 45, 40), dly=(6, 45, -13))
preset("Woodwinds", "Harmonica Blues", "lead", [layer("Harmonica", att=0.02, rel=0.2, rev=14, voices=8, fx=[("drive", 20, 15, 45, 50)])], ("harmonica", "blues", "country"), rev=(40, 55, 10))
preset("Woodwinds", "Harmonica Bullet Mic", "lead", [layer("Harmonica", att=0.02, rel=0.2, rev=10, voices=8, filt=("bp", 1500, 20), fx=[("drive", 55, 25, 40, 100)])], ("harmonica", "blues", "amp"), rev=(35, 55, 8))

# ---------------------------------------------------------------- Brass
preset("Brass", "Old Trombone", "lead", [layer("Old Trombone", att=0.02, rel=0.3, rev=24, voices=8)], ("trombone", "jazz"), rev=(68, 50, 25))
preset("Brass", "Old Trombone Vibrato", "lead", [layer("Old Trombone Vibrato", att=0.02, rel=0.3, rev=26, voices=8)], ("trombone", "vibrato"), rev=(70, 50, 25))
preset("Brass", "Muted Trumpet", "lead", [layer("Muted Trumpet", att=0.015, rel=0.25, rev=26, voices=8)], ("trumpet", "mute", "jazz"), rev=(70, 50, 25))
preset("Brass", "Muted Trumpet Noir", "lead", [layer("Muted Trumpet", tone=40, att=0.02, rel=0.4, rev=38, dly=20, voices=8)], ("trumpet", "mute", "noir", "dark"), rev=(85, 60, 35), dly=(8, 35, -11))
preset("Brass", "Muted Horn", "pad", [layer("Muted Horn", att=0.05, rel=0.5, rev=34, voices=12)], ("horn", "mute", "soft"), rev=(82, 55, 30))
preset("Brass", "Jazz Horn Section", "chords", [layer("Muted Trumpet", att=0.02, rel=0.25, rev=22, voices=10, pan=-30), layer(AS, vol=-3, att=0.02, rel=0.25, rev=22, voices=10), layer("Old Trombone", vol=-2, att=0.02, rel=0.25, rev=22, voices=10, transpose=-12, pan=30)], ("horns", "section", "jazz", "soul"), rev=(62, 50, 20))

# ---------------------------------------------------------------- Basses
UB = "Upright Bass"
preset("Basses", "Upright Bass", "bass", [layer(UB, rel=0.25, rev=8, loop=False, voices=6)], ("upright", "jazz", "acoustic"), rev=(40, 55, 10))
preset("Basses", "Upright Bass Jazz Club", "bass", [layer(UB, tone=44, rel=0.3, rev=16, loop=False, voices=6, fx=[("comp", 30, 50, 50, 100)])], ("upright", "jazz", "warm"), rev=(55, 60, 15))
preset("Basses", "Upright Bass Bowed", "bass", [layer("Upright Bass Bowed", att=0.08, rel=0.4, rev=24, voices=6)], ("upright", "arco", "cinematic"), rev=(75, 55, 25))
EU = "Electric Upright"
preset("Basses", "Electric Upright", "bass", [layer(EU, rel=0.2, rev=6, loop=False, voices=6)], ("electric upright", "pop"), rev=(35, 55, 8))
preset("Basses", "Electric Upright Deep", "bass", [layer(EU, tone=34, rel=0.25, rev=4, loop=False, voices=6, filt=("lp24", 1200, 10), fx=[("comp", 45, 55, 55, 100)])], ("electric upright", "rnb", "deep"), rev=(30, 60, 5))
preset("Basses", "Electric Upright Bowed", "bass", [layer("Electric Upright Bowed", att=0.1, rel=0.45, rev=26, voices=6)], ("bowed", "drone", "cinematic"), rev=(80, 55, 25))
preset("Basses", "Fettuccine Bass", "bass", [layer("Fettuccine Bass", rel=0.2, rev=4, loop=False, voices=6)], ("electric", "fingers"), rev=(30, 55, 5))
preset("Basses", "Linguine Bass", "bass", [layer("Linguine Bass", rel=0.2, rev=4, loop=False, voices=6)], ("electric", "pick"), rev=(30, 55, 5))
preset("Basses", "Spaghetti Bass", "bass", [layer("Spaghetti Bass", rel=0.2, rev=4, loop=False, voices=6)], ("electric", "round"), rev=(30, 55, 5))
preset("Basses", "Pasta Bass Punch", "bass", [layer("Linguine Bass", tone=58, rel=0.15, rev=2, loop=False, voices=6, fx=[("comp", 60, 70, 60, 100), ("drive", 20, 20, 50, 40)])], ("electric", "rock", "punchy"), rev=(25, 55, 5))
preset("Basses", "Pasta Bass Motown", "bass", [layer("Fettuccine Bass", tone=34, rel=0.18, rev=6, loop=False, voices=6, filt=("lp12", 1500, 5), fx=[("comp", 40, 45, 55, 100)])], ("electric", "soul", "vintage"), rev=(35, 60, 8))
preset("Basses", "Swag Bass", "bass", [layer("Swag Bass", rel=0.2, rev=4, loop=False, voices=6)], ("electric",), rev=(30, 55, 5))
preset("Basses", "Swag Bass Grit", "bass", [layer("Swag Bass", rel=0.15, rev=2, loop=False, voices=6, fx=[("drive", 45, 30, 45, 70), ("comp", 50, 60, 55, 100)])], ("electric", "drive", "rock"), rev=(25, 55, 5))
preset("Basses", "Bass and Sub", "bass", [layer("Spaghetti Bass", rel=0.2, rev=2, loop=False, voices=6), layer(UB, vol=-9, rel=0.2, rev=0, loop=False, voices=6, transpose=-12, filt=("lp24", 220, 5))], ("electric", "sub", "hip-hop"), rev=(25, 55, 5))

# ---------------------------------------------------------------- Plucked
preset("Plucked", "Folk Harp", "keys", [layer("Folk Harp", rel=0.8, rev=30, voices=32)], ("harp", "folk", "celtic"), rev=(78, 50, 25))
preset("Plucked", "Folk Harp Dream", "keys", [layer("Folk Harp", tone=40, rel=1.4, rev=48, dly=24, voices=32)], ("harp", "ambient", "dream"), rev=(95, 45, 40), dly=(6, 40, -13))
preset("Plucked", "Strumstick", "keys", [layer("Strumstick", rel=0.6, rev=20, voices=16)], ("folk", "dulcimer", "plucked"), rev=(55, 50, 15))
preset("Plucked", "Strumstick Porch", "chords", [layer("Strumstick", tone=56, rel=0.5, rev=14, voices=16, fx=[("comp", 30, 55, 50, 100)])], ("folk", "country", "plucked"), rev=(40, 55, 10))
preset("Plucked", "Mbira", "keys", [layer("Mbira", rel=0.8, rev=26, voices=16)], ("mbira", "african", "thumb piano"), rev=(65, 50, 20))
preset("Plucked", "Mbira Night Echo", "keys", [layer("Mbira", tone=42, rel=1.0, rev=36, dly=34, voices=16)], ("mbira", "ambient"), rev=(85, 50, 30), dly=(6, 45, -13))

# ---------------------------------------------------------------- Drums (General MIDI layout)
J, RK, MK = "Jazz Kit", "Rock Kit", "Metal Kit"
preset("Drums", "Jazz Kit", "drums", [layer(J, drums=True, rel=1.5, rev=12)], ("jazz", "acoustic", "kit"), rev=(45, 50, 10))
preset("Drums", "Jazz Kit Brushy Room", "drums", [layer(J, drums=True, tone=42, rel=1.5, rev=24, vel=70)], ("jazz", "soft", "room"), rev=(60, 60, 15))
preset("Drums", "Jazz Kit Boom Bap", "drums", [layer(J, drums=True, rel=1.0, rev=6, fx=[("comp", 70, 70, 60, 100), ("crush", 25, 20, 40, 45)])], ("hip-hop", "boom bap", "lofi"), rev=(30, 60, 5))
preset("Drums", "Rock Kit", "drums", [layer(RK, drums=True, rel=1.5, rev=10)], ("rock", "acoustic", "kit"), rev=(45, 50, 10))
preset("Drums", "Rock Kit Big Room", "drums", [layer(RK, drums=True, rel=1.8, rev=30, fx=[("comp", 55, 60, 55, 100)])], ("rock", "arena", "room"), rev=(70, 45, 12))
preset("Drums", "Rock Kit Smash", "drums", [layer(RK, drums=True, rel=1.2, rev=8, fx=[("comp", 85, 80, 60, 55), ("drive", 30, 15, 55, 35)])], ("rock", "parallel", "compressed"), rev=(35, 50, 8))
preset("Drums", "Rock Kit Dry", "drums", [layer(RK, drums=True, rel=0.8, rev=0)], ("rock", "dry"), rev=(30, 50, 5))
preset("Drums", "Metal Kit", "drums", [layer(MK, drums=True, rel=1.5, rev=10, fx=[("comp", 50, 70, 55, 100)])], ("metal", "rock", "kit"), rev=(45, 50, 10))
preset("Drums", "Metal Kit Tight", "drums", [layer(MK, drums=True, tone=60, dec=0.5, sus=60, rel=0.3, rev=4, fx=[("comp", 70, 85, 60, 100)])], ("metal", "tight", "modern"), rev=(30, 50, 5))
preset("Drums", "Metal Kit Live Room", "drums", [layer(MK, drums=True, rel=1.8, rev=28)], ("metal", "live", "room"), rev=(65, 45, 12))
preset("Drums", "Telephone Jazz Kit", "drums", [layer(J, drums=True, rel=1.0, rev=6, filt=("bp", 1800, 20), fx=[("drive", 35, 20, 50, 60)])], ("lofi", "fx", "filtered"), rev=(30, 60, 5))

# ---------------------------------------------------------------- Layers (ensembles of the above)
preset("Layers", "Jazz Trio Piano", "keys", [layer(S, tone=44, rel=0.6, rev=22, voices=32)], ("jazz", "grand"), rev=(55, 55, 15))
preset("Layers", "Harp and Grand", "keys", [layer(S, rel=0.7, rev=26, voices=32), layer("Folk Harp", vol=-6, rel=1.0, rev=30, voices=24)], ("grand", "harp", "cinematic"), rev=(85, 50, 30))
preset("Layers", "Organ and Sax", "chords", [layer(O, rel=0.3, rev=26, vel=30), layer(AS, vol=-4, att=0.03, rel=0.3, rev=26, voices=8)], ("gospel", "soul"), rev=(70, 50, 25))
preset("Layers", "Mbira and Harp", "keys", [layer("Mbira", rel=0.9, rev=30, voices=16), layer("Folk Harp", vol=-5, rel=1.0, rev=30, voices=24)], ("world", "plucked"), rev=(78, 50, 25))
preset("Layers", "Recorder and Ocarina", "lead", [layer("Alto Recorder", att=0.02, rel=0.25, rev=28, voices=8), layer("Ocarina", vol=-4, att=0.03, rel=0.3, rev=28, voices=8, transpose=12)], ("folk", "flute", "game"), rev=(78, 50, 25))


def main():
    out = sys.argv[1]
    names = set()
    for p in PRESETS:
        assert p["name"] not in names, p["name"]
        names.add(p["name"])
        d = os.path.join(out, p["category"])
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, p["name"] + ".json"), "w") as fh:
            json.dump(p, fh, indent=1)
    print(len(PRESETS), "presets")


if __name__ == "__main__":
    main()
