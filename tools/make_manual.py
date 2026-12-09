#!/usr/bin/env python3
"""Builds an app's user manual from Markdown: one self-contained HTML file (images embedded,
works offline) and a PDF printed by a headless Chromium browser (Edge or Chrome).

    python make_manual.py <manual.md> --title "NMM Console User Manual"
                          [--html out.html] [--pdf out.pdf]
                          [--accent "#c28a1c"] [--ink "#2d3439"]

Images are referenced relative to the Markdown file (e.g. ![Main window](images/main.png)).
Shared by the ATIJ TOOLS apps; each app keeps its manual in docs/ and calls this from its
build / release scripts, so the PDF attached to every release matches that release.
Needs Python 3 with the "markdown" package.
"""
import argparse
import base64
import mimetypes
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

import markdown

ap = argparse.ArgumentParser()
ap.add_argument("source")
ap.add_argument("--title", required=True)
ap.add_argument("--html")
ap.add_argument("--pdf")
ap.add_argument("--accent", default="#b5651d", help="headings and links (the app's accent colour)")
ap.add_argument("--ink", default="#2b2d31", help="title band background (the app's faceplate colour)")
args = ap.parse_args()

src = Path(args.source).resolve()
text = src.read_text(encoding="utf-8")
body = markdown.markdown(text, extensions=["tables", "toc", "fenced_code", "attr_list", "sane_lists"],
                         extension_configs={"toc": {"permalink": False, "toc_depth": "2-3"}})


def embed(m):
    path = (src.parent / m.group(1)).resolve()
    mime = mimetypes.guess_type(path.name)[0] or "image/png"
    return f'src="data:{mime};base64,{base64.b64encode(path.read_bytes()).decode("ascii")}"'


body = re.sub(r'src="((?!data:|https?:)[^"]+\.(?:png|jpg|jpeg|webp|svg))"', embed, body)

# The first <h1> becomes the title band
m = re.search(r"<h1[^>]*>(.*?)</h1>", body, re.S)
band = ""
if m:
    band = f'<header class="band"><div class="band-in"><h1>{m.group(1)}</h1></div></header>'
    body = body[:m.start()] + body[m.end():]

css = f"""
:root {{ --accent:{args.accent}; --ink:{args.ink}; --text:#1f2125; --sub:#5d6068; --rule:#dcd8cf;
        --panel:#f6f4ef; --paper:#fffdf9; }}
* {{ box-sizing: border-box; }}
html {{ -webkit-print-color-adjust: exact; print-color-adjust: exact; }}
body {{ margin:0; background:var(--paper); color:var(--text);
        font:16px/1.6 "Segoe UI", -apple-system, "Helvetica Neue", Arial, sans-serif; }}
.band {{ background:var(--ink); color:#f4efe4; }}
.band-in {{ max-width:900px; margin:0 auto; padding:34px 28px 30px; }}
.band h1 {{ margin:0; font:700 italic 2.4em/1.1 Georgia, "Times New Roman", serif; }}
main {{ max-width:900px; margin:0 auto; padding:18px 28px 70px; }}
h2 {{ margin:2.1em 0 .5em; padding-top:.7em; border-top:2px solid var(--rule); color:var(--accent);
      font-size:1.55em; break-after:avoid; }}
h3 {{ margin:1.6em 0 .4em; font-size:1.15em; break-after:avoid; }}
a {{ color:var(--accent); }}
p, li {{ max-width:72ch; }}
img {{ max-width:100%; height:auto; border-radius:6px; border:1px solid var(--rule); margin:8px 0; break-inside:avoid; }}
table {{ border-collapse:collapse; width:100%; margin:1em 0; font-size:.94em; break-inside:auto; }}
th, td {{ border:1px solid var(--rule); padding:6px 10px; text-align:left; vertical-align:top; }}
th {{ background:var(--panel); }}
tr {{ break-inside:avoid; }}
code {{ background:var(--panel); border:1px solid var(--rule); border-radius:4px; padding:1px 5px; font-size:.9em; }}
pre {{ background:var(--panel); border:1px solid var(--rule); border-radius:6px; padding:12px; overflow-x:auto; }}
blockquote {{ margin:1em 0; padding:10px 16px; background:var(--panel); border-left:4px solid var(--accent);
              border-radius:4px; break-inside:avoid; }}
blockquote p {{ margin:.3em 0; }}
hr {{ border:0; border-top:1px solid var(--rule); margin:2em 0; }}
.toc ul {{ list-style:none; padding-left:1.1em; }} .toc > ul {{ padding-left:0; columns:2; column-gap:2em; }}
@page {{ margin:16mm 14mm; }}
@media print {{ body {{ font-size:11pt; }} main {{ padding-top:8px; }} .toc > ul {{ columns:2; }} }}
"""

page = f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{args.title}</title><style>{css}</style></head>
<body>{band}<main>
{body}
</main></body></html>
"""

html_out = Path(args.html) if args.html else src.with_suffix(".html")
html_out.parent.mkdir(parents=True, exist_ok=True)
html_out.write_text(page, encoding="utf-8")
print(f"wrote {html_out} ({html_out.stat().st_size // 1024} KB)")

if args.pdf:
    candidates = [shutil.which("msedge"), shutil.which("chrome"), shutil.which("google-chrome"),
                  shutil.which("chromium"), shutil.which("chromium-browser"),
                  r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
                  r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
                  r"C:\Program Files\Google\Chrome\Application\chrome.exe",
                  "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
                  "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge"]
    browser = next((c for c in candidates if c and Path(c).exists()), None)
    if not browser:
        raise SystemExit("no Edge/Chrome found: can't print the PDF")
    pdf = Path(args.pdf).resolve()
    pdf.parent.mkdir(parents=True, exist_ok=True)
    # its own profile, so it works while the browser is open for normal use. Headless Chromium
    # sometimes returns before the file is written, or not at all: wait for it, retry a few times.
    import time
    for attempt in range(4):
        if pdf.exists():
            pdf.unlink()
        with tempfile.TemporaryDirectory() as profile:
            subprocess.run([browser, "--headless", "--disable-gpu", "--no-pdf-header-footer",
                            f"--user-data-dir={profile}", "--virtual-time-budget=8000",
                            f"--print-to-pdf={pdf}", html_out.resolve().as_uri()], timeout=300)
            for _ in range(60):
                if pdf.exists() and pdf.stat().st_size > 0:
                    break
                time.sleep(0.5)
        if pdf.exists() and pdf.stat().st_size > 0:
            break
    else:
        raise SystemExit(f"the browser didn't write {pdf}")
    print(f"wrote {pdf} ({pdf.stat().st_size // 1024} KB)")
