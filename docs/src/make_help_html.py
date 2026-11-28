#!/usr/bin/env python3
"""Build Qt QTextBrowser-friendly HTML for the PiDroid Help window from the Markdown sources."""
import re, subprocess, sys, os
here = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(here, "src") if os.path.isdir(os.path.join(here, "src")) else here
out = os.path.join(here, "html") if not os.path.isdir(os.path.join(os.path.dirname(here), "images")) else os.path.dirname(here)
for name in ("QuickStart", "UsersManual"):
    md = os.path.join(src, name + ".md")
    h = subprocess.run(["pandoc", md, "-f", "markdown+pipe_tables", "-t", "html", "--no-highlight", "--wrap=none"],
                       capture_output=True, text=True, check=True).stdout
    h = re.sub(r'style="width:([0-9.]+)in"', lambda m: 'width="%d"' % round(float(m.group(1)) * 96 * 1.1), h)
    h = re.sub(r'</?figure>', '', h)
    h = h.replace("<figcaption aria-hidden=\"true\">", "<p><i>").replace("</figcaption>", "</i></p>")
    h = h.replace("<table>", '<table border="1" cellspacing="0" cellpadding="4" width="100%">')
    h = re.sub(r'<colgroup>.*?</colgroup>', '', h, flags=re.S)
    h = re.sub(r' style="[^"]*"', '', h)           # Qt ignores most inline CSS
    h = h.replace("<th", '<th bgcolor="#d9eef0"')
    h = h.replace("<blockquote>", '<blockquote><table width="100%" bgcolor="#fff4d6" cellpadding="6"><tr><td>')
    h = h.replace("</blockquote>", "</td></tr></table></blockquote>")
    title = {"QuickStart": "PiDroid Quick Start Guide", "UsersManual": "PiDroid Users Manual"}[name]
    doc = ('<html><head><meta charset="utf-8"><title>%s</title></head>'
           '<body style="font-family:sans-serif">\n<h1>%s</h1>\n%s\n</body></html>\n') % (title, title, h)
    open(os.path.join(out, name + ".html"), "w", encoding="utf-8").write(doc)
    print("wrote", os.path.join(out, name + ".html"))
