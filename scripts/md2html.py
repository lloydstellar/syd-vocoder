#!/usr/bin/env python3
"""Convert docs/manual.md (the Markdown subset it uses) to an HTML page for printing to PDF
(scripts/build-manual.sh). Standard library only. Images keep their relative paths.

Usage: python3 scripts/md2html.py docs/manual.md OUT.html
Supports headings, paragraphs, raw HTML blocks (lines starting with '<'), bullet and
numbered lists, pipe tables, fenced code, **bold**, `code` and [links](url).
Headings get GitHub-style ids; internal links are checked.
"""
import html
import re
import sys

src, dst = sys.argv[1], sys.argv[2]
lines = open(src, encoding="utf-8").read().split("\n")


def slug(text):
    t = re.sub(r"[`*]", "", text).strip().lower()
    t = re.sub(r"[^\w\- ]", "", t)
    return t.replace(" ", "-")


def inline(t):
    parts = re.split(r"(`[^`]+`)", t)
    out = []
    for p in parts:
        if p.startswith("`") and p.endswith("`") and len(p) > 1:
            out.append("<code>" + html.escape(p[1:-1]) + "</code>")
            continue
        p = html.escape(p, quote=False)
        p = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", p)
        p = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", lambda m: '<a href="%s">%s</a>' % (m.group(2), m.group(1)), p)
        out.append(p)
    return "".join(out)


body, ids, links = [], set(), []
title = "Syd Vocoder manual"
i = 0
while i < len(lines):
    line = lines[i]
    if not line.strip():
        i += 1
        continue
    if line.startswith("```"):
        j = i + 1
        code = []
        while not lines[j].startswith("```"):
            code.append(lines[j])
            j += 1
        body.append("<pre><code>" + html.escape("\n".join(code)) + "</code></pre>")
        i = j + 1
        continue
    m = re.match(r"(#{1,4}) (.*)", line)
    if m:
        level, text = len(m.group(1)), m.group(2)
        if level == 1:
            title = text
        sid = slug(text)
        ids.add(sid)
        body.append('<h%d id="%s">%s</h%d>' % (level, sid, inline(text), level))
        i += 1
        continue
    if line.startswith("<"):
        body.append(line)
        i += 1
        continue
    if line.startswith("|"):
        rows = []
        while i < len(lines) and lines[i].startswith("|"):
            rows.append([c.strip() for c in lines[i].strip().strip("|").split("|")])
            i += 1
        head, rest = rows[0], rows[2:]
        t = ["<table>", "<thead><tr>" + "".join("<th>%s</th>" % inline(c) for c in head) + "</tr></thead>", "<tbody>"]
        for r in rest:
            t.append("<tr>" + "".join("<td>%s</td>" % inline(c) for c in r) + "</tr>")
        t.append("</tbody></table>")
        body.append("\n".join(t))
        continue
    if re.match(r"(- |\d+\. )", line):
        ordered = not line.startswith("- ")
        items = []
        while i < len(lines) and re.match(r"(- |\d+\. )", lines[i]):
            items.append(re.sub(r"^(- |\d+\. )", "", lines[i]))
            i += 1
        tag = "ol" if ordered else "ul"
        body.append("<%s>%s</%s>" % (tag, "".join("<li>%s</li>" % inline(x) for x in items), tag))
        continue
    para = []
    while i < len(lines) and lines[i].strip() and not re.match(r"(#|\||- |\d+\. |```|<)", lines[i]):
        para.append(lines[i])
        i += 1
    body.append("<p>%s</p>" % inline(" ".join(para)))

text = "\n".join(body)
for target in re.findall(r'href="#([^"]+)"', text):
    if target not in ids:
        print("broken internal link: #" + target, file=sys.stderr)
        sys.exit(1)

css = """
:root { --red: #a3161f; --ink: #1d1b1c; --muted: #5d5759; --rule: #ddd6d4; --bg: #fff; --code: #f4f0ef; }
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--ink);
  font: 16px/1.55 -apple-system, "Segoe UI", "Noto Sans", Roboto, "Helvetica Neue", Arial, sans-serif; }
main { max-width: 940px; margin: 0 auto; padding: 32px 20px 64px; }
h1 { font-size: 2em; margin: 0 0 .4em; border-bottom: 4px solid var(--red); padding-bottom: .25em; }
h2 { font-size: 1.5em; margin: 2em 0 .6em; border-bottom: 1px solid var(--rule); padding-bottom: .2em; }
h3 { font-size: 1.2em; margin: 1.6em 0 .5em; }
h4 { font-size: 1em; margin: 1.4em 0 .4em; }
p, ul, ol { margin: 0 0 1em; }
li { margin: .2em 0; }
a { color: var(--red); }
code { font: .9em/1.4 "Noto Sans Mono", Menlo, Consolas, monospace; background: var(--code); padding: .1em .3em; border-radius: 3px; }
pre { background: var(--code); padding: 12px 14px; overflow-x: auto; border-radius: 4px; }
pre code { background: none; padding: 0; }
table { border-collapse: collapse; width: 100%; margin: 0 0 1.2em; font-size: .93em; }
th, td { border: 1px solid var(--rule); padding: 6px 8px; text-align: left; vertical-align: top; }
th { background: #f7f2f1; }
img { max-width: 100%; height: auto; }
p[align=center] { text-align: center; }
@media print {
  body { font-size: 10.5pt; }
  main { max-width: none; padding: 0; }
  h2 { break-before: page; }
  h2#contents { break-before: auto; }
  h1 + p + p img { width: 78%; }
  h2, h3, h4 { break-after: avoid; }
  tr, img, pre { break-inside: avoid; }
  a { color: var(--ink); }
}
@page { size: A4; margin: 16mm 15mm; }
"""
page = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>%s</title>
<style>%s</style>
</head>
<body>
<main>
%s
</main>
</body>
</html>
""" % (html.escape(title), css, text)
open(dst, "w", encoding="utf-8").write(page)
print("wrote", dst, len(page), "bytes")
