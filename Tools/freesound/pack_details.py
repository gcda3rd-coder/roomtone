import fsapi, json, re
NOTE = re.compile(r'(?<![A-Za-z])([A-Ga-g])\s?(#|b|sharp|flat|s)?\s?(-?[0-8])(?![0-9])')
OFF = {'c':0,'d':2,'e':4,'f':5,'g':7,'a':9,'b':11}
def midi(name):
    ms = list(NOTE.finditer(name))
    if not ms: return None
    m = ms[-1]
    acc = (m.group(2) or '').lower()
    n = OFF[m.group(1).lower()] + (1 if acc in ('#','sharp','s') else -1 if acc in ('b','flat') else 0)
    return 12 * (int(m.group(3)) + 1) + n
c = json.load(open('candidates.json'))
out = {}
for pid, _ in c['packs']:
    try:
        p = fsapi.get(f'packs/{pid}/')
        sounds = []
        page = 1
        while True:
            j = fsapi.get(f'packs/{pid}/sounds/', fields='id,name,duration,license,previews,username,tags', page_size=150, page=page)
            sounds += j['results']
            if not j.get('next'): break
            page += 1
    except Exception as e:
        print('ERR', pid, e); continue
    cc0 = [s for s in sounds if 'publicdomain/zero' in s['license']]
    notes = [s for s in cc0 if midi(s['name']) is not None]
    keys = sorted({midi(s['name']) for s in notes})
    out[pid] = dict(name=p['name'], user=p['username'], n=len(sounds), cc0=len(cc0), notes=len(notes), keys=keys, sounds=cc0)
    print(pid, repr(p['name'])[:50], 'cc0', len(cc0), '/', len(sounds), 'notes', len(notes), 'range', (keys[0], keys[-1]) if keys else '')
json.dump(out, open('packs.json', 'w'))
