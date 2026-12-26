# Builds "Roomtone Sounds": Roomtone's own sample instruments and presets, from free recordings whose licenses
# allow them to be shipped (CC0 / public domain, CC-BY with credit). Uses Blenda's library builder for the
# pitched instruments (tuned, trimmed, looped, levelled) and renders the drum kits through their own SFZ
# programs with sfizz (so every microphone is mixed the way the kit's authors set it up).
#
#   python3 Tools/build_roomtone_sounds.py <sources_dir> <out_dir> --blenda <Blenda repo> --sfizz <sfizz_render>
#       [--only name,name] [--jobs 2]
# <sources_dir> holds the clones (folder names as in SOURCES below).
# Output: <out_dir>/Instruments/<Category>/<Name>.sfz + <Name>/*.flac, <out_dir>/CREDITS.md, library.json
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor

import numpy as np
import soundfile as sf

ap = argparse.ArgumentParser()
ap.add_argument("sources")
ap.add_argument("out")
ap.add_argument("--blenda", required=True)
ap.add_argument("--sfizz", default="sfizz_render")
ap.add_argument("--only", default="")
ap.add_argument("--jobs", type=int, default=2)
A = ap.parse_args()
sys.path.insert(0, os.path.join(A.blenda, "Tools"))
import build_library as bl  # noqa: E402

CC0 = "CC0 1.0 (public domain)"
SOURCES = {
    "SALAMANDER": ("dir", "SalamanderGrandPiano", "Salamander Grand Piano V3 by Alexander Holm, CC-BY 3.0", "CC-BY 3.0"),
    "VCSL": ("git", "VCSL", "Versilian Community Sample Library (VCSL) by Versilian Studios, CC0 1.0", CC0),
    "VSCO": ("git", "VSCO-2-CE", "Versilian Studios Chamber Orchestra 2 Community Edition, CC0 1.0", CC0),
    "WERE": ("dir", "karoryfer.weresax", "Weresax by Karoryfer Samples, CC0 1.0", CC0),
    "MEAT": ("dir", "karoryfer.meatbass", "Meatbass by Karoryfer Samples, CC0 1.0", CC0),
    "ERGO": ("dir", "karoryfer.ergo", "Ergo by Karoryfer Samples, CC0 1.0", CC0),
    "PASTA": ("dir", "karoryfer.pastabass", "Pastabass by Karoryfer Samples, CC0 1.0", CC0),
    "SWAG": ("dir", "karoryfer.swagbass", "Swagbass by Karoryfer Samples, CC0 1.0", CC0),
    "VIRT": ("dir", "virtuosity_drums", "Virtuosity Drums by Versilian Studios, CC0 1.0", CC0),
    "DRS": ("dir", "drumgizmo.drskit", "DRSKit by the DrumGizmo team and Jes Eiler of DRSDrums, SFZ by kinwie, CC-BY 4.0", "CC-BY 4.0"),
    "MULD": ("dir", "drumgizmo.muldjordkit", "MuldjordKit by Lars Muldjord (DrumGizmo), SFZ by kinwie, CC-BY 4.0", "CC-BY 4.0"),
}
bl.SOURCES = {k: v[:3] for k, v in SOURCES.items()}
LICENSE_OF = {v[2]: v[3] for v in SOURCES.values()}

# Salamander names its layers A4v15: the velocity is the number after "v" at the end
_orig_dyn = bl.parse_dyn


def parse_dyn(fname):
    base = os.path.splitext(os.path.basename(fname))[0]
    m = re.fullmatch(r"[A-G]#?\d+v(\d+)", base)
    if m:
        return int(m.group(1)) * 10
    # Karoryfer names start with the note (f2_p_rr1): don't read "f2" as forte
    return _orig_dyn(re.sub(r"^[a-g]b?\d_", "", base) + ".wav")


bl.parse_dyn = parse_dyn

R = bl.R
R.clear()
rec = bl.recipe
# Pianos
rec("Salamander Grand", "Pianos", "SALAMANDER", r"^Samples/[A-G]#?\d+v\d+\.flac$", maxlen=10, layers=4, rr=1)
rec("Upright No 1", "Pianos", "VSCO", r"Keys/Upright Nr1/UR1_", maxlen=8, layers=3, rr=2)
# Keys
rec("TX Piano", "Keys", "VCSL", r"TX81Z/Piano 1/", maxlen=6, layers=3, rr=1)
rec("Chamber Organ", "Keys", "VCSL", r"Renaissance Organ/8'/", loop=True, maxlen=6, layers=1, rr=1, rel_ms=80)
rec("Chamber Organ Full", "Keys", "VCSL", r"Renaissance Organ/Full/", loop=True, maxlen=6, layers=1, rr=1, rel_ms=80)
# Woodwinds
rec("Alto Sax", "Woodwinds", "WERE", r"Samples/alto/.*_cnd", loop=True, maxlen=6, layers=2, rr=2)
rec("Tenor Sax", "Woodwinds", "VCSL", r"Tenor Saxophone/Vibrato/", loop=True, maxlen=6, layers=2, rr=1)
rec("Tenor Sax Straight", "Woodwinds", "VCSL", r"Tenor Saxophone/Non-Vibrato/", loop=True, maxlen=6, layers=2, rr=1)
rec("Tenor Sax Staccato", "Woodwinds", "VCSL", r"Tenor Saxophone/Staccato/", maxlen=1.5, layers=2, rr=2)
rec("Alto Recorder", "Woodwinds", "VCSL", r"Baroque Alto Recorder/SusVib/", loop=True, maxlen=5, layers=1, rr=1)
rec("Ocarina", "Woodwinds", "VCSL", r"Ocarina, Typical/Sustains/SusVib/", loop=True, maxlen=5, layers=1, rr=1)
rec("Harmonica", "Woodwinds", "VCSL", r"Harmonica-Hohner-Special20-C/Sustains/Normal/", loop=True, maxlen=5, layers=1, rr=1)
# Brass
rec("Old Trombone", "Brass", "VSCO", r"Brass/OldTrombone/Sustain/", loop=True, maxlen=6, layers=3, rr=1)
rec("Old Trombone Vibrato", "Brass", "VSCO", r"Brass/OldTrombone/Vibrato/", loop=True, maxlen=6, layers=2, rr=1)
rec("Muted Horn", "Brass", "VSCO", r"Brass/F Horn/mute/", loop=True, maxlen=6, layers=2, rr=1)
rec("Muted Trumpet", "Brass", "VSCO", r"Brass/Trumpet/straightM-sus/", loop=True, maxlen=6, layers=2, rr=1)
# Basses
rec("Upright Bass", "Basses", "MEAT", r"Samples/pizz/", maxlen=4, layers=3, rr=2)
rec("Upright Bass Bowed", "Basses", "MEAT", r"Samples/arco_looped/", loop=True, maxlen=6, layers=2, rr=1)
rec("Electric Upright", "Basses", "ERGO", r"ergo/pizz/", maxlen=4, layers=3, rr=2)
rec("Electric Upright Bowed", "Basses", "ERGO", r"ergo/arco/", loop=True, maxlen=6, layers=2, rr=1)
rec("Fettuccine Bass", "Basses", "PASTA", r"samples/fetuccine/", maxlen=4, layers=3, rr=2)
rec("Linguine Bass", "Basses", "PASTA", r"samples/linguine/", maxlen=4, layers=3, rr=2)
rec("Spaghetti Bass", "Basses", "PASTA", r"samples/spaghetti/", maxlen=4, layers=3, rr=2)
rec("Swag Bass", "Basses", "SWAG", r"^notes/[a-g]b?\d_", maxlen=4, layers=3, rr=2)
# Plucked
rec("Folk Harp", "Plucked", "VCSL", r"Folk Harp/EWHarp_Normal", maxlen=6, layers=2, rr=1)
rec("Strumstick", "Plucked", "VCSL", r"Strumstick/Finger/", maxlen=5, layers=3, rr=1)
rec("Mbira", "Plucked", "VCSL", r"Mbira dzaVadzimu Nyamaropa", maxlen=5, layers=1, rr=2, inharmonic=True)

# Drum kits, rendered through each kit's own SFZ program: (name, source, program, keys, velocities, takes)
KITS = [
    ("Jazz Kit", "VIRT", "Programs/02-full-kit.sfz", None, (45, 80, 110, 127), 3),
    ("Rock Kit", "DRS", "DrumGizmo/DRSKit/Stereo/DrumGizmo DRSKit.sfz", None, (45, 80, 110, 127), 3),
    ("Metal Kit", "MULD", "DrumGizmo/MuldjordKit/Stereo/DrumGizmo MuldjordKit.sfz", None, (45, 80, 110, 127), 3),
]
GAP = 7.0          # seconds between rendered hits
HIT_LEN = {49: 6.0, 51: 6.0, 52: 6.0, 53: 5.0, 55: 6.0, 57: 6.0, 59: 6.0, 46: 3.0, 54: 6.0}


def write_midi(path, events, tempo_us=500000, tpq=480):
    """events: (seconds, note, velocity, duration)"""
    def vlq(n):
        out = [n & 0x7F]
        n >>= 7
        while n:
            out.insert(0, (n & 0x7F) | 0x80)
            n >>= 7
        return bytes(out)
    ticks = lambda s: int(round(s * 1e6 / tempo_us * tpq))  # noqa: E731
    msgs = []
    for t, n, v, d in events:
        msgs.append((ticks(t), bytes([0x99, n, v])))       # channel 10
        msgs.append((ticks(t + d), bytes([0x89, n, 0])))
    msgs.sort(key=lambda m: (m[0], m[1][0] == 0x99))
    trk, last = bytearray(b"\x00\xFF\x51\x03" + tempo_us.to_bytes(3, "big")), 0
    for tk, m in msgs:
        trk += vlq(tk - last) + m
        last = tk
    trk += b"\x00\xFF\x2F\x00"
    with open(path, "wb") as fh:
        fh.write(b"MThd" + (6).to_bytes(4, "big") + (0).to_bytes(2, "big") + (1).to_bytes(2, "big") + tpq.to_bytes(2, "big"))
        fh.write(b"MTrk" + len(trk).to_bytes(4, "big") + trk)


def render(sfz, events, total):
    with tempfile.TemporaryDirectory() as td:
        mid, wav = os.path.join(td, "in.mid"), os.path.join(td, "out.wav")
        write_midi(mid, events)
        subprocess.run([A.sfizz, "--sfz", sfz, "--midi", mid, "--wav", wav, "--samplerate", str(bl.SR),
                        "--blocksize", "512"], check=True, capture_output=True)
        x, sr = sf.read(wav, dtype="float32", always_2d=True)
    assert sr == bl.SR
    return x


def build_rendered_kit(args):
    (name, skey, prog, keys, vels, takes), src_root, out_dir = args
    _, sub, credit, _ = SOURCES[skey]
    sfz = os.path.join(src_root, sub, prog)
    # which keys sound at all (one loud hit each)
    cand = keys or list(range(27, 90))
    ev = [(i * 2.0, k, 110, 0.5) for i, k in enumerate(cand)]
    x = render(sfz, ev, len(cand) * 2.0)
    sounding = []
    for i, k in enumerate(cand):
        seg = x[int(i * 2.0 * bl.SR): int((i * 2.0 + 1.5) * bl.SR)]
        if len(seg) and float(np.abs(seg).max()) > 10 ** (-50 / 20):
            sounding.append(k)
    # the hits: each key x velocity x take, apart
    ev, slots = [], []
    t = 0.5
    for k in sounding:
        for li, v in enumerate(vels):
            for ti in range(takes):
                ev.append((t, k, v, 0.4))
                slots.append((k, li, ti, t))
                t += GAP if k in HIT_LEN else 3.0
    x = render(sfz, ev, t)
    zones = []
    for k, li, ti, t0 in slots:
        n0 = int((t0 - 0.002) * bl.SR)
        seg = x[n0: n0 + int(HIT_LEN.get(k, 2.5) * bl.SR)]
        z, _ = bl.process(seg, bl.SR, k, False, HIT_LEN.get(k, 2.5), 120, 1, mono=False)
        if len(z) >= 256 and float(np.abs(z).max()) > 1e-4:
            zones.append(dict(key=k, layer=li, nl=len(vels), take=ti, ntakes=takes, audio=z))
    if not zones:
        return name, None, "no hits"
    peak = max(float(np.abs(z["audio"]).max()) for z in zones)
    g = 10 ** (-1 / 20) / peak
    cat_dir = os.path.join(out_dir, "Drums")
    inst_dir = os.path.join(cat_dir, name)
    os.makedirs(inst_dir, exist_ok=True)
    lines = [f"// {name} - Roomtone drum kit", f"// Source: {credit}",
             f"// Rendered from the kit's own SFZ program for Roomtone (trimmed, levelled); license: {LICENSE_OF[credit]}.",
             "<control>", f"default_path={name}/", "<global>", "ampeg_release=0.5", ""]
    for z in sorted(zones, key=lambda q: (q["key"], q["layer"], q["take"])):
        fname = f"{z['key']:03d}_L{z['layer'] + 1}_R{z['take'] + 1}.flac"
        sf.write(os.path.join(inst_dir, fname), np.clip(z["audio"] * g, -1, 1), bl.SR, subtype="PCM_16")
        lovel = 1 + (127 * z["layer"]) // z["nl"]
        hivel = (127 * (z["layer"] + 1)) // z["nl"]
        lines.append(f"<region> sample={fname} key={z['key']} lovel={lovel} hivel={hivel}"
                     + (f" seq_length={z['ntakes']} seq_position={z['take'] + 1}" if z["ntakes"] > 1 else ""))
    with open(os.path.join(cat_dir, name + ".sfz"), "w") as fh:
        fh.write("\n".join(lines) + "\n")
    size = sum(os.path.getsize(os.path.join(inst_dir, f)) for f in os.listdir(inst_dir))
    return name, dict(name=name, category="Drums", credit=credit, zones=len(zones), roots=len(sounding),
                      layers=len(vels), looped=0, mb=round(size / 1e6, 1), lowest=sounding[0], highest=sounding[-1],
                      keys=sounding), None


def fix_header(path, credit):
    """Blenda's builder says 'remains CC0'; say the real license."""
    with open(path) as fh:
        s = fh.read()
    s = s.replace("// Edited for Blenda (trimmed, looped, levelled); remains CC0.",
                  f"// Edited for Roomtone (trimmed, looped, levelled); license: {LICENSE_OF[credit]}.")
    s = s.replace("Blenda sample instrument", "Roomtone sample instrument")
    with open(path, "w") as fh:
        fh.write(s)


def main():
    only = set(s.strip() for s in A.only.split(",") if s.strip())
    recs = [r for r in R if not only or r["name"] in only]
    kits = [k for k in KITS if not only or k[0] in only]
    inst_out = os.path.join(A.out, "Instruments")
    os.makedirs(inst_out, exist_ok=True)
    results = []
    with ProcessPoolExecutor(A.jobs) as ex:
        for name, info, err in ex.map(bl.build_one, [(r, A.sources, inst_out, False) for r in recs]):
            if err:
                print(f"!! {name}: {err}", flush=True)
                continue
            fix_header(os.path.join(inst_out, info["category"], name + ".sfz"), info["credit"])
            print(f"ok {name:24s} {info['zones']:4d} zones, {info['roots']:3d} notes {info['lowest']}-{info['highest']}, "
                  f"{info['layers']} layers, {info['looped']} looped, {info['mb']} MB", flush=True)
            results.append(info)
        for name, info, err in ex.map(build_rendered_kit, [(k, A.sources, inst_out) for k in kits]):
            if err:
                print(f"!! {name}: {err}", flush=True)
                continue
            print(f"ok {name:24s} {info['zones']:4d} hits, keys {info['keys']}, {info['mb']} MB", flush=True)
            results.append(info)
    idx = os.path.join(A.out, "library.json")
    old = []
    if os.path.exists(idx):
        with open(idx) as fh:
            old = [o for o in json.load(fh) if o["name"] not in {r["name"] for r in results}]
    allr = sorted(old + results, key=lambda r: (r["category"], r["name"]))
    with open(idx, "w") as fh:
        json.dump(allr, fh, indent=1)
    write_credits(allr)


def write_credits(allr):
    lines = ["# Roomtone Sounds: credits and licenses", "",
             "Roomtone Sounds are made from free recordings that their authors released for anyone to use and share.",
             "Roomtone's edits (trimming, tuning, loop points, levels, kit mixes) are released under the same terms",
             "as each recording. Thank you to the original authors.", "",
             "Recordings under CC0 1.0 or public domain can be used for anything, with no credit needed.",
             "Recordings under CC-BY need credit when you share the samples themselves (not your songs):",
             "keep this file with them. Music you make with any of these sounds is yours.", "",
             "License texts: CC0 1.0 https://creativecommons.org/publicdomain/zero/1.0/ ;",
             "CC-BY 3.0 https://creativecommons.org/licenses/by/3.0/ ; CC-BY 4.0 https://creativecommons.org/licenses/by/4.0/", "",
             "## Sources", ""]
    for c in sorted(set(r["credit"] for r in allr)):
        lines.append(f"- {c}")
    lines += ["", "## Instruments", "", "| Instrument | Category | Source | License |", "|---|---|---|---|"]
    lines += [f"| {r['name']} | {r['category']} | {r['credit']} | {LICENSE_OF[r['credit']]} |" for r in allr]
    lines += ["", "Changes: the recordings were trimmed, faded, tuned, looped, levelled, reduced to fewer velocity",
              "layers and takes, converted to 48 kHz 16-bit FLAC; drum kits were rendered to stereo from their SFZ programs."]
    with open(os.path.join(A.out, "CREDITS.md"), "w") as fh:
        fh.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
