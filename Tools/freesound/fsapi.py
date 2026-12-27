import json, os, ssl, time, urllib.request, urllib.parse, hashlib
CTX = ssl.create_default_context(cafile=os.path.expanduser('~/.ccr/ca-bundle.crt'))
KEY = dict(l.strip().split('=', 1) for l in open(os.environ.get('FREESOUND_FILE', os.path.expanduser('~/freesound.txt')), encoding='utf-8-sig') if '=' in l)['api_key'].strip()
CACHE = os.environ.get('FREESOUND_CACHE', 'cache'); os.makedirs(CACHE, exist_ok=True)
_last = [0.0]
def get(path, **params):
    params['token'] = KEY
    url = 'https://freesound.org/apiv2/' + path + '?' + urllib.parse.urlencode(params)
    h = hashlib.sha1(url.replace(KEY, 'K').encode()).hexdigest()
    cf = os.path.join(CACHE, h + '.json')
    if os.path.exists(cf): return json.load(open(cf))
    for attempt in range(4):
        wait = 1.6 - (time.time() - _last[0])
        if wait > 0: time.sleep(wait)
        _last[0] = time.time()
        try:
            j = json.load(urllib.request.urlopen(url, context=CTX, timeout=30))
            json.dump(j, open(cf, 'w')); return j
        except urllib.error.HTTPError as e:
            if e.code == 429: time.sleep(30); continue
            raise RuntimeError(f'{e.code} {path}')
        except Exception as e:
            time.sleep(3)
    raise RuntimeError('failed ' + path)
def fetch(url, dest):
    if os.path.exists(dest) and os.path.getsize(dest) > 0: return dest
    for attempt in range(3):
        try:
            data = urllib.request.urlopen(url, context=CTX, timeout=60).read()
            open(dest, 'wb').write(data); return dest
        except Exception: time.sleep(3)
    return None
CC0 = 'license:"Creative Commons 0"'
