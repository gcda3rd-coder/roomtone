# find CC0 packs that look like chromatic single-note instruments or one-shot kits
import fsapi, json, re, collections
NOTE = re.compile(r'(?<![A-Za-z])([A-Ga-g])\s?(#|b|sharp|flat|s)?\s?(-?[0-8])(?![0-9])')
queries = ["piano single note", "piano note C4", "multisample", "multi sample instrument", "chromatic samples", "sampled instrument notes",
           "violin note", "cello note", "viola note", "double bass note", "flute note", "clarinet note", "oboe note", "bassoon note",
           "saxophone note", "trumpet note", "trombone note", "french horn note", "tuba note", "guitar note", "acoustic guitar single note",
           "electric guitar note", "bass guitar note", "electric bass note", "upright bass note", "rhodes note", "electric piano note",
           "organ note", "harpsichord note", "marimba note", "vibraphone note", "xylophone note", "glockenspiel note", "harp note",
           "celesta", "music box note", "kalimba note", "synth note", "synth pad note", "analog synth single note", "choir note",
           "voice sustained note", "ukulele note", "banjo note", "mandolin note", "accordion note", "steel drum note", "bell note",
           "toy piano note", "sitar note", "koto note", "pan flute note", "recorder note", "harmonica note", "tubular bells",
           "pizzicato note", "string ensemble note", "808 note", "sub bass note", "wurlitzer note", "clavinet note", "melodica note"]
fields = 'id,name,pack,duration,username,tags'
packs = collections.Counter(); seen = {}
for q in queries:
    for page in (1, 2):
        try: j = fsapi.get('search/text/', query=q, filter=fsapi.CC0 + ' duration:[0.3 TO 20]', fields=fields, page_size=150, page=page)
        except Exception as e: print('ERR', q, e); break
        for s in j['results']:
            if s.get('pack') and NOTE.search(s['name']):
                pid = int(s['pack'].rstrip('/').split('/')[-1]); packs[pid] += 1; seen[pid] = s['username']
        if not j.get('next'): break
print(len(packs), 'candidate packs')
json.dump({'packs': packs.most_common(), 'users': seen}, open('candidates.json', 'w'))
for pid, n in packs.most_common(40): print(pid, n, seen[pid])
