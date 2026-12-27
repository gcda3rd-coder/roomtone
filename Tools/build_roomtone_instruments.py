# Builds "Roomtone Instruments", the instruments listed in Roomtone: sample instruments from free recordings that may
# be shipped (CC0 only): the Versilian Chamber Orchestra 2 (VSCO 2 CE) and single-note sets from Freesound.
# Each sample is checked against its note name (pitch detection); a set whose notes don't match is left out.
#   python3 Tools/build_roomtone_instruments.py <sources root> <pack dir> --blenda <Blenda repo> [--only a,b] [--jobs 2]
# <sources root>/VSCO-2-CE (the git clone) and <sources root>/Freesound/<set>/<midi>_v<layer>_rr<take>.flac with
# credits.json (Tools/freesound_fetch.py makes these).
import argparse
import json
import os
import shutil
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument("sources")
ap.add_argument("out")
ap.add_argument("--blenda", required=True)
ap.add_argument("--only", default="")
ap.add_argument("--jobs", type=int, default=2)
ap.add_argument("--finish", action="store_true", help="only rewrite library.json, presets and credits (after build_roomtone_kits.py)")
A = ap.parse_args()
sys.path.insert(0, os.path.join(A.blenda, "Tools"))
sys.path.insert(0, os.path.dirname(__file__))
import build_library as bl  # noqa: E402
import make_roomtone_presets as mrp  # noqa: E402

CC0 = "CC0 1.0 (public domain)"
FS = os.path.join(A.sources, "Freesound")
fs_credits = json.load(open(os.path.join(FS, "credits.json"))) if os.path.isdir(FS) else {}
bl.SOURCES = {"VSCO": ("git", "VSCO-2-CE", "Versilian Studios Chamber Orchestra 2 Community Edition, CC0 1.0"),
              "VCSL": ("git", "VCSL", "Versilian Community Sample Library (VCSL) by Versilian Studios, CC0 1.0")}


def fs_source(folder):
    c = fs_credits.get(folder, {})
    key = "FS:" + folder
    bl.SOURCES[key] = ("dir", os.path.join("Freesound", folder),
                       f"\"{c.get('pack_name', folder)}\" by {c.get('user', '?')} on Freesound ({c.get('url', '')}), CC0 1.0")
    return key


R = bl.R
R.clear()
rec = bl.recipe
# what each kind of instrument is played like in its preset: (phrase, release, reverb send, tags)
KIND = {"Pianos": ("keys", 0.5, 14, ("piano",)), "Keys": ("chords", 0.4, 12, ("keys",)), "Synths": ("lead", 0.4, 14, ("synth",)),
        "Pads": ("pad", 1.2, 22, ("pad",)), "Strings": ("pad", 0.6, 20, ("strings", "orchestral")),
        "Brass": ("lead", 0.4, 16, ("brass", "orchestral")), "Woodwinds": ("lead", 0.35, 16, ("woodwind", "orchestral")),
        "Plucked": ("keys", 0.5, 14, ("plucked",)), "Mallets & Bells": ("keys", 0.8, 16, ("mallet", "bell")),
        "Basses": ("bass", 0.2, 4, ("bass",)), "Drums": ("drums", 0.4, 4, ("drums", "kit"))}

# ---------------------------------------------------------------- VSCO 2 CE (full quality, from its git repository)
rec("Upright Piano", "Pianos", "VSCO", r"Keys/Upright Piano/Player_dyn", maxlen=10, layers=3, rr=1, detect=True)
rec("Pipe Organ", "Keys", "VSCO", r"Keys/Organ/Loud/", loop=True, maxlen=6, layers=1, rr=1, detect=True, rel_ms=60)
rec("Pipe Organ Soft", "Keys", "VSCO", r"Keys/Organ/Quiet/", loop=True, maxlen=6, layers=1, rr=1, detect=True, rel_ms=60)
rec("Violin Section", "Strings", "VSCO", r"Strings/Violin Section/susVib/", loop=True, maxlen=7, layers=2, rr=1)
rec("Viola Section", "Strings", "VSCO", r"Strings/Viola Section/.*sus", loop=True, maxlen=7, layers=2, rr=1)
rec("Cello Section", "Strings", "VSCO", r"Strings/Cello Section/susvib/", loop=True, maxlen=7, layers=2, rr=1)
rec("Solo Violin", "Strings", "VSCO", r"Strings/Solo Violin/.*ArcoVib", loop=True, maxlen=7, layers=2, rr=1)
rec("Solo Contrabass", "Strings", "VSCO", r"Strings/Solo Contrabass/SusVib/", loop=True, maxlen=7, layers=2, rr=1)
rec("Violin Pizzicato", "Strings", "VSCO", r"Strings/Violin Section/Pizz/", maxlen=2.5, layers=2, rr=2)
rec("Cello Pizzicato", "Strings", "VSCO", r"Strings/Cello Section/pizzT/", maxlen=3, layers=2, rr=2)
rec("Violin Spiccato", "Strings", "VSCO", r"Strings/Violin Section/Spic/", maxlen=1.2, layers=2, rr=2)
rec("Violin Tremolo", "Strings", "VSCO", r"Strings/Violin Section/Trem/", loop=True, maxlen=6, layers=1, rr=1)
rec("Harp", "Plucked", "VSCO", r"Strings/Harp/", maxlen=6, layers=1, rr=1)
rec("Contrabass Pizzicato", "Basses", "VSCO", r"Strings/Solo Contrabass/Pizz/", maxlen=3, layers=2, rr=2)
rec("Trumpet", "Brass", "VSCO", r"Brass/Trumpet/sus/", loop=True, maxlen=6, layers=2, rr=1)
rec("Muted Trumpet", "Brass", "VSCO", r"Brass/Trumpet/straightM-sus/", loop=True, maxlen=6, layers=2, rr=1)
rec("French Horn", "Brass", "VSCO", r"Brass/F Horn/sus/", loop=True, maxlen=6, layers=3, rr=1)
rec("Trombone", "Brass", "VSCO", r"Brass/Tenor Trombone/sus/", loop=True, maxlen=6, layers=3, rr=1)
rec("Tuba", "Brass", "VSCO", r"Brass/Tuba/sus/", loop=True, maxlen=6, layers=3, rr=1)
rec("Trumpet Staccato", "Brass", "VSCO", r"Brass/Trumpet/stac/", maxlen=1.5, layers=3, rr=2)
rec("Flute", "Woodwinds", "VSCO", r"Woodwinds/Flute/.*(expvib|susvib)", loop=True, maxlen=6, layers=2, rr=1)
rec("Clarinet", "Woodwinds", "VSCO", r"Woodwinds/Clarinet/.*sus", loop=True, maxlen=6, layers=2, rr=1)
rec("Oboe", "Woodwinds", "VSCO", r"Woodwinds/Oboe/.*(Sus|Vib)", loop=True, maxlen=6, layers=2, rr=1)
rec("Bassoon", "Woodwinds", "VSCO", r"Woodwinds/Bassoon/.*(sus|vib)", loop=True, maxlen=6, layers=2, rr=1)
rec("Marimba", "Mallets & Bells", "VSCO", r"Percussion/Marimba/", maxlen=4, layers=1, rr=1, detect=True)

# ---------------------------------------------------------------- Freesound (CC0 single-note sets)
F = fs_source
rec("Reverb Grand", "Pianos", F("Reverb Grand"), r".", maxlen=10, layers=1, rr=1)
rec("Studio Upright", "Pianos", F("Studio Upright"), r".", maxlen=8, layers=1, rr=1)
rec("Living Room Upright", "Pianos", F("Living Room Upright"), r".", maxlen=8, layers=1, rr=1)
rec("Toy Piano", "Pianos", F("Toy Piano"), r".", maxlen=4, layers=1, rr=3)
rec("Slow Piano", "Keys", F("Slow Piano"), r".", maxlen=8, layers=2, rr=1)
rec("Micro Piano", "Keys", F("Micro Piano"), r".", maxlen=5, layers=1, rr=1)
rec("Petals Piano", "Keys", F("Petals Piano"), r".", maxlen=5, layers=1, rr=1)
rec("DCO Piano", "Keys", F("DCO Piano"), r".", maxlen=5, layers=1, rr=1)
rec("Odd Piano", "Keys", F("Odd Piano"), r".", maxlen=5, layers=1, rr=1)
rec("8 Bit Piano", "Keys", F("8 Bit Piano"), r".", maxlen=5, layers=2, rr=1)
rec("Harmonium", "Keys", F("Harmonium"), r".", loop=True, maxlen=6, layers=1, rr=1)
rec("Rotary Organ", "Keys", F("Rotary Organ"), r".", loop=True, maxlen=6, layers=1, rr=1)
rec("Amble FM", "Synths", F("Amble FM"), r".", maxlen=6, layers=2, rr=1)
rec("Toy Synth Piano", "Synths", F("Toy Synth Piano"), r".", maxlen=4, layers=1, rr=1)
rec("Fake Flute", "Synths", F("Fake Flute"), r".", loop=True, maxlen=5, layers=1, rr=1)
rec("Synth Trumpet", "Synths", F("Synth Trumpet"), r".", loop=True, maxlen=5, layers=1, rr=1)
rec("PWM Lead", "Synths", F("PWM Lead"), r".", loop=True, maxlen=5, layers=1, rr=1)
rec("Saw Oscillator", "Synths", F("Saw Oscillator"), r".", loop=True, maxlen=4, layers=1, rr=1)
rec("Bell Pad", "Pads", F("Bell Pad"), r".", loop=True, maxlen=8, layers=2, rr=1)
rec("Slow Bell", "Pads", F("Slow Bell"), r".", maxlen=8, layers=1, rr=1)
rec("Fuzz Pad", "Pads", F("Fuzz Pad"), r".", maxlen=8, layers=1, rr=1)
rec("FM Strings", "Pads", F("FM Strings"), r".", loop=True, maxlen=7, layers=1, rr=1)
rec("FM Brass", "Brass", F("FM Brass"), r".", loop=True, maxlen=5, layers=1, rr=1)
rec("Warm Horn", "Brass", F("Warm Horn"), r".", loop=True, maxlen=5, layers=1, rr=1)
rec("Synth Cello", "Strings", F("Synth Cello"), r".", loop=True, maxlen=6, layers=1, rr=1)
rec("Dizi Flute", "Woodwinds", F("Dizi Flute"), r".", loop=True, maxlen=5, layers=1, rr=1)
rec("Plucked Guitar", "Plucked", F("Plucked Guitar"), r".", maxlen=5, layers=1, rr=1)
rec("Kalimba", "Plucked", F("Kalimba"), r".", maxlen=4, layers=2, rr=1)
rec("Steel Tongue Drum", "Mallets & Bells", F("Steel Tongue Drum"), r".", maxlen=6, layers=1, rr=1, inharmonic=True)
rec("Tubular Bells", "Mallets & Bells", F("Tubular Bells"), r".", maxlen=8, layers=1, rr=1, inharmonic=True)
rec("Toy Glockenspiel", "Mallets & Bells", F("Toy Glockenspiel"), r".", maxlen=4, layers=1, rr=1, inharmonic=True)
rec("Wine Glass", "Mallets & Bells", F("Wine Glass"), r".", loop=True, maxlen=6, layers=1, rr=1)
rec("Mono-Poly Bass", "Basses", F("Mono-Poly Bass"), r".", maxlen=3, layers=1, rr=1)
rec("Click Bass", "Basses", F("Click Bass"), r".", maxlen=3, layers=1, rr=1)
rec("Double Bass", "Basses", F("Double Bass"), r".", maxlen=4, layers=1, rr=1)


# ---------------------------------------------------------------- VCSL (Versilian Community Sample Library, CC0)
rec("Steinway Grand", "Pianos", "VCSL", r"Grand Piano, Steinway B/.*NoSus_Close", maxlen=12, layers=3, rr=1)
rec("Kawai Grand", "Pianos", "VCSL", r"Grand Piano, Kawai/", exclude=r"_rel_|Rel|Legacy", maxlen=12, layers=4, rr=1)
rec("Yamaha Upright", "Pianos", "VCSL", r"Upright Piano, Yamaha/", exclude=r"_Rel_", maxlen=10, layers=3, rr=1)
rec("FM Piano", "Keys", "VCSL", r"TX81Z/FM Piano/", maxlen=6, layers=3, rr=1)
rec("Clavisynth", "Keys", "VCSL", r"TX81Z/Clavisynth/", maxlen=5, layers=3, rr=1)
rec("Harpsichord", "Keys", "VCSL", r"Harpsichord, Flemish/", exclude=r"Rel", maxlen=6, layers=2, rr=1)
rec("Renaissance Organ", "Keys", "VCSL", r"Renaissance Organ/.*8foot", loop=True, maxlen=6, layers=1, rr=1, rel_ms=80)
rec("Concert Harp", "Plucked", "VCSL", r"Concert Harp/", maxlen=8, layers=2, rr=1)
rec("Folk Harp", "Plucked", "VCSL", r"Folk Harp/.*_Normal_", maxlen=8, layers=2, rr=1)
rec("Strumstick", "Plucked", "VCSL", r"Strumstick/.*Finger", maxlen=6, layers=2, rr=1)
rec("Dan Tranh", "Plucked", "VCSL", r"Dan Tranh/.*/[A-G]#?\d_", exclude=r"FX|Gliss", maxlen=6, layers=2, rr=1)
rec("Plucked Psaltery", "Plucked", "VCSL", r"Psaltery, Bowed and Plucked/.*Pluck", maxlen=5, layers=1, rr=1)
rec("Bowed Psaltery", "Strings", "VCSL", r"Psaltery, Bowed and Plucked/.*LongBow", loop=True, maxlen=6, layers=1, rr=1)
rec("Vibraphone", "Mallets & Bells", "VCSL", r"Struck Idiophones/Vibraphone/", exclude=r"bowed", maxlen=8, layers=3, rr=1, inharmonic=True)
rec("Bowed Vibraphone", "Mallets & Bells", "VCSL", r"Struck Idiophones/Vibraphone/.*bowed", maxlen=8, layers=1, rr=1, inharmonic=True)
rec("Xylophone", "Mallets & Bells", "VCSL", r"Struck Idiophones/Xylophone/.*(near|close|Main|far)", maxlen=3, layers=2, rr=1)
rec("Glockenspiel", "Mallets & Bells", "VCSL", r"Struck Idiophones/Glockenspiel/", maxlen=5, layers=2, rr=1)
rec("Balafon", "Mallets & Bells", "VCSL", r"Struck Idiophones/Balafon/", maxlen=3, layers=2, rr=1)
rec("Hand Chimes", "Mallets & Bells", "VCSL", r"Hand Chimes/", maxlen=8, layers=1, rr=1, inharmonic=True)
rec("Mbira", "Mallets & Bells", "VCSL", r"Mbira dzaVadzimu Nyamaropa", maxlen=5, layers=1, rr=1)
rec("Tenor Saxophone", "Woodwinds", "VCSL", r"Tenor Saxophone/.*_NV_Main_", loop=True, maxlen=6, layers=2, rr=1)
rec("Saxello", "Woodwinds", "VCSL", r"Saxello/.*SusNV_MainSpirit", loop=True, maxlen=6, layers=2, rr=1)
rec("Alto Recorder", "Woodwinds", "VCSL", r"Baroque Alto Recorder/.*_Sus_", loop=True, maxlen=5, layers=1, rr=1)
rec("Ocarina", "Woodwinds", "VCSL", r"Ocarina, Typical/.*_Sus_", exclude=r"_rel", loop=True, maxlen=5, layers=1, rr=1)
rec("Harmonica", "Woodwinds", "VCSL", r"Harmonica-Hohner-Special20-C/.*_Normal_[A-G]", loop=True, maxlen=5, layers=1, rr=1)
rec("Harmonica Vibrato", "Woodwinds", "VCSL", r"Harmonica-Hohner-Special20-C/.*_Vib_[A-G]", loop=True, maxlen=5, layers=1, rr=1)


def check_pitch(r):
    """How many of a set's samples sound at their named note (octave mistakes allowed: the builder fixes those)."""
    src = bl.Source(A.sources, r["source"])
    import re
    inc = re.compile(r["include"])
    files = [f for f in src.files() if inc.search(f)]
    good = bad = 0
    for f in files[:: max(1, len(files) // 24)]:
        n = bl.parse_note(f)
        x, sr = src.read(f)
        p = bl.detect_pitch(x, sr)
        if n is None or p is None:
            continue
        d = (p - n) % 12
        if min(d, 12 - d) < 0.6:
            good += 1
        else:
            bad += 1
    return good, bad


def build(r):
    if r["source"].startswith("FS:"):
        # the file names are right about the octave (pads and basses often sound an octave lower to a detector);
        # sets with every note keep every 2nd or 3rd (the sampler fills the notes between), to keep the download small
        r = dict(r, octave=0)
        notes = {bl.parse_note(f) for f in bl.Source(A.sources, r["source"]).files()}
        r["step"] = 3 if len(notes) >= 72 else 2 if len(notes) >= 36 else 1
    if r["source"].startswith("FS:") and not r["inharmonic"]:
        good, bad = check_pitch(r)
        if good + bad and bad > 0.25 * (good + bad):
            return r["name"], None, f"notes don't match their names ({bad} of {good + bad} checked)"
    return bl.build_one((r, A.sources, os.path.join(A.out, "Instruments"), False))


def main():
    if A.finish:
        return finish([])
    only = set(s.strip() for s in A.only.split(",") if s.strip())
    recs = [r for r in R if not only or r["name"] in only]
    if not only:
        shutil.rmtree(A.out, ignore_errors=True)
    os.makedirs(os.path.join(A.out, "Instruments"), exist_ok=True)
    results = []
    with ProcessPoolExecutor(A.jobs) as ex:
        for name, info, err in ex.map(build, recs):
            if err:
                print(f"!! {name}: {err}", flush=True)
                continue
            p = os.path.join(A.out, "Instruments", info["category"], name + ".sfz")
            s = open(p).read().replace("Blenda sample instrument", "Roomtone instrument").replace(
                "// Edited for Blenda (trimmed, looped, levelled); remains CC0.", "// Edited for Roomtone (trimmed, looped, levelled); CC0 1.0.")
            open(p, "w").write(s)
            print(f"ok {name:24s} {info['zones']:4d} zones, {info['roots']:3d} notes {info['lowest']}-{info['highest']}, "
                  f"{info['layers']} layers, {info['looped']} looped, {info['mb']} MB", flush=True)
            results.append(info)
    finish(results)


def finish(results):
    idx = os.path.join(A.out, "library.json")
    old = json.load(open(idx)) if os.path.exists(idx) else []
    kits = os.path.join(A.out, "kits.json")
    if os.path.exists(kits):   # drum kits (Tools/build_roomtone_kits.py)
        results = results + [k for k in json.load(open(kits)) if k["name"] not in {r["name"] for r in results}]
    allr = sorted([o for o in old if o["name"] not in {r["name"] for r in results}] + results, key=lambda r: (r["category"], r["name"]))
    json.dump(allr, open(idx, "w"), indent=1)
    # a preset per instrument (what the Instruments menu lists)
    mrp.PRESETS.clear()
    for info in allr:
        phrase, rel, rev, tags = KIND[info["category"]]
        mrp.preset(info["category"], info["name"], phrase,
                   [mrp.layer(info["name"], rel=rel, rev=rev, loop=bool(info["looped"]), drums=info["category"] == "Drums",
                              voices=32 if info["category"] in ("Pianos", "Drums") else 24)],
                   tags, rev=(60, 50, 15))
    pdir = os.path.join(A.out, "Presets")
    shutil.rmtree(pdir, ignore_errors=True)
    for p in mrp.PRESETS:
        p["author"] = "Roomtone"
        d = os.path.join(pdir, p["category"])
        os.makedirs(d, exist_ok=True)
        json.dump(p, open(os.path.join(d, p["name"] + ".json"), "w"), indent=1)
    lines = ["# Roomtone Instruments: where the sounds come from", "",
             "Every instrument here is made from recordings released as CC0 (public domain): free to use in anything, "
             "no credit required. Credit is given anyway, with thanks.", ""]
    for info in allr:
        lines.append(f"- **{info['name']}** ({info['category']}): {info['credit']}")
    open(os.path.join(A.out, "CREDITS.md"), "w").write("\n".join(lines) + "\n")
    print(len(allr), "instruments,", round(sum(r["mb"] for r in allr), 1), "MB")


if __name__ == "__main__":
    main()
