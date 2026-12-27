# Drum kits for Roomtone Instruments, from CC0 one-shots: Freesound kit packs and VSCO 2 CE's orchestral percussion.
# Each hit is put on its General MIDI key by what its name says it is (kick, snare, hat...), trimmed and levelled.
#   python3 Tools/build_roomtone_kits.py <kit sources> <VSCO-2-CE> <pack dir>
# <kit sources>/<pack id>/<name> #<id>.flac + credits.json (Tools/freesound_fetch.py)
import json
import os
import re
import sys
from collections import defaultdict

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

src, vsco, out = sys.argv[1], sys.argv[2], sys.argv[3]
SR = 48000
credits = json.load(open(os.path.join(src, "credits.json")))
# role: (pattern on the name, keys to use in order)
ROLES = [
    ("open hat", r"open|hho|\boh\b", [46]),
    ("pedal hat", r"pedal|foot", [44]),
    ("hat", r"hat|\bhh\b|hihat|closedhat", [42, 44]),
    ("kick", r"kick|\bbd\b|bassdrum|bass drum|bdrum", [36, 35]),
    ("rim", r"rim|sidestick|side stick|stick", [37]),
    ("clap", r"clap", [39]),
    ("snare", r"snare|\bsd\b", [38, 40]),
    ("tom", r"tom", [45, 41, 48, 43, 47, 50]),
    ("crash", r"crash", [49, 57]),
    ("ride", r"ride|bell", [51, 53, 59]),
    ("cymbal", r"cymbal|cym", [49, 51]),
    ("cowbell", r"cowbell", [56]),
    ("tamb", r"tamb", [54]),
    ("shaker", r"shak|maraca|cabasa", [70, 69]),
    ("conga", r"conga|bongo|quinto|tumba", [63, 64, 62, 60, 61]),
    ("perc", r"perc|block|clave|triangle|guiro|woop|scratch|fx", [75, 76, 77, 67, 68, 65, 66, 71, 72, 73, 74]),
]
TOM_ORDER = [r"\blow|\blo\b|floor", r"mid", r"high|\bhi\b"]


def role_of(name):
    n = name.lower()
    for r, rx, keys in ROLES:
        if re.search(rx, n):
            return r, keys
    return None, None


def load(path, maxlen=3.0):
    x, sr = sf.read(path, dtype="float32", always_2d=True)
    if sr != SR:
        x = resample_poly(x, SR, sr, axis=0).astype(np.float32)
    if x.shape[1] == 1:
        x = np.repeat(x, 2, axis=1)
    x = x[:, :2]
    m = np.abs(x).max(axis=1)
    peak = m.max() if len(m) else 0
    if peak < 1e-4:
        return None
    on = int(np.argmax(m > peak * 0.02))
    x = x[max(0, on - int(0.001 * SR)):]
    m = np.abs(x).max(axis=1)
    above = np.nonzero(m > peak * 10 ** (-60 / 20))[0]
    end = min(len(x), (above[-1] + int(0.02 * SR)) if len(above) else len(x), int(maxlen * SR))
    x = x[:end].copy()
    f = min(len(x) // 4, int(0.02 * SR))
    if f > 0:
        x[-f:] *= np.linspace(1, 0, f)[:, None]
    return x


def write_kit(name, hits, credit, out_dir):
    """hits: list of (key, audio, label)"""
    if not hits:
        return None
    d = os.path.join(out_dir, "Instruments", "Drums", name)
    os.makedirs(d, exist_ok=True)
    peak = max(float(np.abs(a).max()) for _, a, _ in hits)
    g = 10 ** (-1 / 20) / peak
    by_key = defaultdict(list)
    for k, a, lab in hits:
        by_key[k].append((a, lab))
    lines = [f"// {name} - Roomtone drum kit", f"// Source: {credit}", "// Trimmed and levelled for Roomtone; CC0 1.0.",
             "<control>", f"default_path={name}/", "<global>", "ampeg_release=0.4", ""]
    mb = 0
    for k in sorted(by_key):
        takes = by_key[k]
        for i, (a, lab) in enumerate(takes):
            fn = f"{k:03d}_R{i + 1}.flac"
            sf.write(os.path.join(d, fn), np.clip(a * g, -1, 1), SR, subtype="PCM_16")
            mb += os.path.getsize(os.path.join(d, fn))
            lines.append(f"<region> sample={fn} key={k} pitch_keytrack=0" + (f" seq_length={len(takes)} seq_position={i + 1}" if len(takes) > 1 else "")
                         + f"  // {lab}")
    with open(os.path.join(out_dir, "Instruments", "Drums", name + ".sfz"), "w") as fh:
        fh.write("\n".join(lines) + "\n")
    keys = sorted(by_key)
    return dict(name=name, category="Drums", credit=credit, zones=len(hits), roots=len(keys), layers=1, looped=0,
                mb=round(mb / 1e6, 1), lowest=keys[0], highest=keys[-1], keys=keys)


def assign(files, rr_same=False):
    """files: (path, label). Returns (key, audio, label): the first of a role on its main key, the next on the next key."""
    used = defaultdict(int)
    hits = []
    groups = defaultdict(list)
    for p, lab in files:
        r, keys = role_of(lab)
        if r:
            groups[r].append((p, lab, keys))
    for r, items in groups.items():
        if r == "tom":   # low, mid, high in order
            items.sort(key=lambda it: next((i for i, rx in enumerate(TOM_ORDER) if re.search(rx, it[1].lower())), 1))
        for p, lab, keys in items:
            i = used[r]
            if i >= len(keys):
                continue
            used[r] += 1
            a = load(p, 4.0 if r in ("crash", "ride", "cymbal", "open hat") else 2.0)
            if a is not None:
                hits.append((keys[i], a, lab))
    return hits


def main():
    lib = []
    # Freesound kits: (pack, kit name, filter on the label, or the prefix of each kit inside a pack of several)
    KITS = [("37785", "LM-1 Kit", None), ("39619", "DX Kit", None), ("39611", "CR-78 Kit", None), ("32722", "Acoustic Kit", None),
            ("29082", "Freezing Kit", None), ("35238", "Vintage Kit", r"^(?!.*808)")]
    for pid, name, flt in KITS:
        d = os.path.join(src, pid)
        files = []
        for f in sorted(os.listdir(d)):
            lab = re.sub(r"\s*#\d+\.flac$", "", f)
            if flt and not re.search(flt, lab):
                continue
            files.append((os.path.join(d, f), lab))
        c = credits[pid]
        info = write_kit(name, assign(files), f"\"{c['pack_name']}\" by {c['user']} on Freesound ({c['url']}), CC0 1.0", out)
        if info and {36, 38, 42} <= set(info["keys"]) | {35, 40, 44}:
            lib.append(info)
            print("ok", name, info["keys"])
        else:
            print("!!", name, info and info["keys"])
    # Figure Drum Kits (several kits per pack, named by their first word(s))
    for pid in ("28485", "28518"):
        d = os.path.join(src, pid)
        kits = defaultdict(list)
        for f in sorted(os.listdir(d)):
            lab = re.sub(r"\s*#\d+\.flac$", "", f)
            m = re.match(r"(.+?)\s+(Kick|Snare|HH|Hat|Tom|Cymbal|Clap|Perc|Sidestick|Rim|Crash|Ride|Snareclap)\b", lab, re.I)
            if m:
                kits[m.group(1).replace("GB’s", "GBs").replace("GB's", "GBs").strip()].append((os.path.join(d, f), lab))
        c = credits[pid]
        for kname, files in sorted(kits.items()):
            hits = assign(files)
            keys = {k for k, _, _ in hits}
            if not ({36, 35} & keys and {38, 40} & keys and {42, 46} & keys):
                continue
            name = kname.replace("GBs ", "").title() + " Kit"
            info = write_kit(name, hits, f"\"{c['pack_name']}\" by {c['user']} on Freesound ({c['url']}), CC0 1.0", out)
            lib.append(info)
            print("ok", name, info["keys"])
    # Orchestral percussion from VSCO 2 CE
    P = os.path.join(vsco, "Percussion")
    pick = [(36, r"^BDrumNewhit_v5_rr1"), (35, r"^bassdrum_rub1"), (38, r"^Snare2-HitSN_v7_rr1"), (40, r"^Snare2-HitNS_v5_rr1"),
            (37, r"^Snare2-taps_v3_rr1"), (49, r"^cymbal-crash1_ff_rr1"), (57, r"^cymbal-crash1_mf_rr1"), (51, r"^susCymb1-hitstick_f_rr1"),
            (53, r"^susCymb1-hit-bell_mf"), (55, r"^cymbal-crashshort"), (52, r"^gongHit_f\."), (54, r"^Tamb1-Hit_v2_rr1"),
            (69, r"^Tamb1-Shake_v1_rr1"), (56, r"^Cowbell1_Hit_v3_rr1"), (75, r"^Claves1_Hit_v2_rr1"), (81, r"^Triangle3-Hit_v2_rr1"),
            (80, r"^Triangle3-HitM_v2_rr1"), (63, r"^Conga-HitN_v2_rr1"), (64, r"^Tumba-HitN_v2_rr1"), (62, r"^Quinto-HitN_v2_rr1"),
            (77, r"^LogDrumHi_MedM_v2_rr1"), (76, r"^LogDrumLo_MedM_v2_rr1"), (73, r"^Guiro-Hit_v1_rr1"), (83, r"^Sleighbells_Hit_v1_rr1"),
            (84, r"^BellTree_Stroke1")]
    names = sorted(os.listdir(P))
    hits = []
    for k, rx in pick:
        f = next((n for n in names if re.search(rx, n)), None)
        if f:
            a = load(os.path.join(P, f), 5.0 if k in (49, 52, 55, 57, 84) else 2.5)
            if a is not None:
                hits.append((k, a, f))
    info = write_kit("Orchestral Percussion", hits, "Versilian Studios Chamber Orchestra 2 Community Edition, CC0 1.0", out)
    lib.append(info)
    print("ok Orchestral Percussion", info["keys"])
    json.dump(lib, open(os.path.join(out, "kits.json"), "w"), indent=1)


main()
