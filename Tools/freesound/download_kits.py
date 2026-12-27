import fsapi, json, os, re
from concurrent.futures import ThreadPoolExecutor
import soundfile as sf
K = json.load(open('kits.json'))
PIDS = ['35238', '28485', '28518', '32722', '39619', '37785', '39611', '29082']
root = '/home/claude/fs/kitsrc'
jobs = []; credits = {}
for pid in PIDS:
    d = os.path.join(root, pid); os.makedirs(d, exist_ok=True)
    credits[pid] = dict(pack_name=K[pid]['name'], user=K[pid]['user'], url=f"https://freesound.org/people/{K[pid]['user']}/packs/{pid}/")
    for s in K[pid]['sounds']:
        nm = re.sub(r'[^\w\- ]+', '', re.sub(r'\.(wav|aif|aiff|flac|ogg|mp3)$', '', s['name'], flags=re.I)).strip()
        jobs.append((s['previews']['preview-hq-ogg'], os.path.join(d, f"{nm} #{s['id']}.flac")))
json.dump(credits, open(os.path.join(root, 'credits.json'), 'w'), indent=1)
def one(j):
    url, dest = j
    if os.path.exists(dest): return True
    tmp = dest + '.ogg'
    if not fsapi.fetch(url, tmp): return False
    x, sr = sf.read(tmp, dtype='float32'); sf.write(dest, x, sr, subtype='PCM_16'); os.remove(tmp); return True
with ThreadPoolExecutor(4) as ex: print(sum(ex.map(one, jobs)), 'of', len(jobs))
