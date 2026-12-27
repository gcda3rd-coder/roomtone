import fsapi, json, re, os, sys, collections, subprocess
from concurrent.futures import ThreadPoolExecutor
import soundfile as sf
NOTE = re.compile(r'(?<![A-Za-z])([A-Ga-g])(#|b|s)?(-?[0-8])(?![0-9])')
OFF = {'c':0,'d':2,'e':4,'f':5,'g':7,'a':9,'b':11}
def note(name):
    m = re.search(r'-(\d{2,3})-(\d{1,3})\.\w+\)\s*$', name)          # modularsamples: (Name-<midi>-<vel>.wav)
    if m: return int(m.group(1)), int(m.group(2))
    base = re.sub(r'\.(wav|aif|aiff|flac|ogg|mp3|m4a)$', '', name, flags=re.I)
    ms = list(NOTE.finditer(base))
    if not ms: return None
    g = ms[-1]
    acc = (g.group(2) or '')
    n = OFF[g.group(1).lower()] + (1 if acc in ('#', 's') else -1 if acc == 'b' else 0)
    v = 40 if re.search(r'\bsoft\b', name, re.I) else 110 if re.search(r'\bhard\b', name, re.I) else 100
    return 12 * (int(g.group(3)) + 1) + n, v
# (pack, folder, include regex on the name)
PICK = [("25405", "Reverb Grand", None), ("17088", "Studio Upright", None), ("43099", "Living Room Upright", None),
        ("17395", "Bell Pad", None), ("17419", "Slow Bell", None), ("17394", "Amble FM", None), ("17420", "Slow Piano", None),
        ("17244", "Micro Piano", None), ("17509", "Petals Piano", None), ("17542", "DCO Piano", None), ("17217", "Odd Piano", None),
        ("17677", "Toy Synth Piano", None), ("17393", "8 Bit Piano", None), ("17494", "Fake Flute", None), ("17252", "Synth Trumpet", None),
        ("17600", "PWM Lead", None), ("23456", "Saw Oscillator", None), ("39353", "Fuzz Pad", None), ("19378", "FM Strings", None),
        ("21486", "FM Brass", None), ("19268", "Warm Horn", None), ("18672", "Synth Cello", None), ("17384", "Mono-Poly Bass", None),
        ("1082", "Click Bass", None), ("21521", "Double Bass", r"Normal"), ("22511", "Plucked Guitar", None), ("38696", "Kalimba", None),
        ("38732", "Steel Tongue Drum", None), ("29512", "Harmonium", None), ("15120", "Rotary Organ", None), ("45857", "Tubular Bells", None),
        ("38756", "Toy Glockenspiel", None), ("15770", "Wine Glass", None), ("31571", "Toy Piano", None), ("21613", "Dizi Flute", None)]
P = json.load(open('packs.json'))
root = '/home/claude/fs/src'
credits = {}
def one(job):
    url, dest = job
    tmp = dest + '.ogg'
    if os.path.exists(dest): return True
    if not fsapi.fetch(url, tmp): return False
    try:
        x, sr = sf.read(tmp, dtype='float32')
        sf.write(dest, x, sr, subtype='PCM_16')
        os.remove(tmp); return True
    except Exception as e:
        print('bad', dest, e); return False
jobs = []
for pid, folder, inc in PICK:
    p = P[pid]; d = os.path.join(root, folder); os.makedirs(d, exist_ok=True)
    groups = collections.defaultdict(list)
    for s in p['sounds']:
        if inc and not re.search(inc, s['name']): continue
        nv = note(s['name'])
        if not nv: continue
        groups[nv].append(s)
    vels = sorted({v for (_, v) in groups})
    for (n, v), ss in groups.items():
        for i, s in enumerate(ss):
            dest = os.path.join(d, f"{n:03d}_v{vels.index(v) + 1}_rr{i + 1}.flac")
            jobs.append((s['previews']['preview-hq-ogg'], dest))
            credits[f"{folder}/{os.path.basename(dest)}"] = dict(id=s['id'], name=s['name'], user=s['username'])
    credits[folder] = dict(pack=pid, pack_name=p['name'], user=p['user'], url=f"https://freesound.org/people/{p['user']}/packs/{pid}/")
json.dump(credits, open(os.path.join(root, 'credits.json'), 'w'), indent=0)
print(len(jobs), 'files')
with ThreadPoolExecutor(4) as ex:
    ok = sum(ex.map(one, jobs))
print('ok', ok, 'of', len(jobs))
