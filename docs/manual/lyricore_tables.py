"""Makes the control tables in the Lyricore manual from Lyricore's parameter reference (Documentation/PARAMETERS.md):
every {{controls: Section, Section}} line in lyricore.src.md becomes a table. Writes lyricore.md."""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
REF = sys.argv[1] if len(sys.argv) > 1 else "/home/claude/Lyricore/Documentation/PARAMETERS.md"
rows, sec = {}, None
for line in open(REF):
    if line.startswith("## "):
        sec = line[3:].strip(); rows.setdefault(sec, [])
    elif sec and line.startswith("| ") and "`" in line:
        c = [x.strip() for x in line.strip().strip("|").split("|")]
        _, pid, name, rng, default, flags, desc = c[:7]
        rows[sec].append((name, rng, default, "D" in flags, desc))

def table(secs):
    out = ["| Control | Range (default) | What it does |", "|---|---|---|"]
    for s in secs:
        for name, rng, default, desk, desc in rows[s]:
            d = desc[0].upper() + desc[1:] if desc else ""
            out.append(f"| **{name}** | {rng} ({default}) | {d}{' (not on the MPC)' if desk else ''} |")
    return "\n".join(out)

src = open(os.path.join(HERE, "lyricore.src.md")).read()
src = re.sub(r"\{\{controls:\s*(.*?)\}\}", lambda m: table([x.strip() for x in m.group(1).split(",")]), src)
open(os.path.join(HERE, "lyricore.md"), "w").write(src)
print("ok", sum(len(v) for v in rows.values()), "controls")
