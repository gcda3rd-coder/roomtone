"""Builds the PDF manuals: Markdown -> HTML (pandoc) -> PDF (Chrome, headless). Run: python3 build.py [name ...]"""
import os, re, subprocess, sys, tempfile, html
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "pdf")
NAMES = {"roomtone": "Roomtune Studio Suite Manual", "lyricore": "Lyricore Manual", "blenda": "Blenda Manual",
         "master-session": "Master Session Manual", "autosampler": "AutoSampler Manual"}
CHROME = next(c for c in ("google-chrome", "chromium", "chromium-browser") if subprocess.run(["which", c], capture_output=True).returncode == 0)

def build(name):
    src = os.path.join(HERE, name + ".md")
    meta = open(src).read().split("---")[1]
    get = lambda k: (re.search(rf'^{k}:\s*"?(.*?)"?\s*$', meta, re.M) or [None, ""])[1]
    body = subprocess.run(["pandoc", src, "-s", "-f", "markdown", "-t", "html5", "--toc", "--toc-depth=2",
                           "--metadata", "toc-title=Contents"], capture_output=True, text=True, check=True, cwd=HERE).stdout
    body = body.split("<body>", 1)[1].rsplit("</body>", 1)[0]
    body = re.sub(r'<header id="title-block-header">.*?</header>', '', body, flags=re.S)
    page = f"""<!DOCTYPE html><html><head><meta charset="utf-8"><title>{html.escape(NAMES[name])}</title>
<link rel="stylesheet" href="manual.css"></head><body>
<div class="cover"><h1 class="t">{html.escape(get('title'))}</h1><div class="s">{html.escape(get('subtitle'))}</div>
<div class="v">{html.escape(get('version'))}</div></div>
{body}
</body></html>"""
    h = os.path.join(HERE, f".{name}.html")
    open(h, "w").write(page)
    os.makedirs(OUT, exist_ok=True)
    pdf = os.path.join(OUT, NAMES[name] + ".pdf")
    subprocess.run([CHROME, "--headless=new", "--no-sandbox", "--disable-gpu", "--no-pdf-header-footer",
                    f"--print-to-pdf={pdf}", "file://" + h], check=True, capture_output=True)
    os.remove(h)
    print(pdf, os.path.getsize(pdf) // 1024, "KB")

for n in (sys.argv[1:] or [n for n in NAMES if os.path.exists(os.path.join(HERE, n + ".md"))]):
    build(n)
