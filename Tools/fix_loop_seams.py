# Roomtone Sounds: a looped sample whose seam still jumps (> LIMIT x the typical step) becomes a one-shot
# with a fade at its end, so it never clicks.   python3 Tools/fix_loop_seams.py <file.sfz>...
import re, sys, os
import numpy as np, soundfile as sf
LIMIT = 6.0
for sfz in sys.argv[1:]:
    d = os.path.join(os.path.dirname(sfz), re.search(r"default_path=(.*)/", open(sfz).read()).group(1))
    out, n = [], 0
    for line in open(sfz).read().splitlines():
        m = re.search(r"sample=(\S+).*loop_start=(\d+) loop_end=(\d+)", line)
        if m:
            p = os.path.join(d, m.group(1))
            x, sr = sf.read(p, dtype="float32", always_2d=True)
            s, e = int(m.group(2)), int(m.group(3))
            mm = x.mean(axis=1)
            ratio = abs(mm[s] - mm[e]) / (np.median(np.abs(np.diff(mm[s:s + 2000]))) + 1e-9)
            if ratio > LIMIT:
                fl = min(len(x) // 3, int(0.25 * sr))
                x[-fl:] *= np.cos(np.linspace(0, np.pi / 2, fl, dtype=np.float32))[:, None]
                sf.write(p, x, sr, subtype="PCM_16")
                line = re.sub(r" loop_mode=\S+ loop_start=\d+ loop_end=\d+", "", line)
                n += 1
        out.append(line)
    open(sfz, "w").write("\n".join(out) + "\n")
    print(f"{os.path.basename(sfz)}: {n} loops made one-shots")
