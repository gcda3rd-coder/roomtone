import fsapi, json, re, collections
qs = ["drum kit one shot", "drum kit samples", "acoustic drum kit", "808 drum kit", "909 drum kit", "drum machine kit", "lofi drums one shot",
      "hip hop drum kit", "trap drum kit", "kick snare hihat", "vinyl drum kit", "electronic drum kit", "linn drum", "breakbeat one shots",
      "boom bap drums", "house drum kit", "techno drum kit", "jazz drum kit", "rock drum kit"]
ROLE = {'kick': r'kick|bd\b|bassdrum|bass drum', 'snare': r'snare|sd\b', 'hat': r'hat|hh\b|hihat', 'clap': r'clap', 'tom': r'\btom', 'cym': r'crash|ride|cymbal'}
packs = collections.Counter()
for q in qs:
    try: j = fsapi.get('search/text/', query=q, filter=fsapi.CC0 + ' duration:[0.05 TO 4]', fields='id,name,pack', page_size=150)
    except Exception as e: print('ERR', q, e); continue
    for s in j['results']:
        if s.get('pack'): packs[int(s['pack'].rstrip('/').split('/')[-1])] += 1
print(len(packs))
out = {}
for pid, n in packs.most_common(60):
    try:
        p = fsapi.get(f'packs/{pid}/'); sounds=[]; page=1
        while page < 5:
            j = fsapi.get(f'packs/{pid}/sounds/', fields='id,name,duration,license,previews,username', page_size=150, page=page)
            sounds += j['results']
            if not j.get('next'): break
            page += 1
    except Exception as e: print('ERR', pid, e); continue
    cc0 = [s for s in sounds if 'publicdomain/zero' in s['license'] and s['duration'] < 4]
    roles = collections.Counter()
    for s in cc0:
        for r, rx in ROLE.items():
            if re.search(rx, s['name'], re.I): roles[r] += 1; break
    out[pid] = dict(name=p['name'], user=p['username'], roles=dict(roles), sounds=cc0)
    if roles['kick'] and roles['snare'] and roles['hat']:
        print(pid, p['username'], repr(p['name'])[:50], dict(roles), len(cc0))
json.dump(out, open('kits.json', 'w'))
