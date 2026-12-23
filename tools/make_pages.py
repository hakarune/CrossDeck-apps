#!/usr/bin/env python3
"""Writes the GitHub Pages site in docs/ from each app's manifest.json and about.html.

docs/index.html lists every app; docs/apps/<name>.html is its page. Run by
`make pages` (and `make packages`); commit the result.
"""

import html
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REPO = "https://github.com/hakarune/CrossDeck-apps"

HEAD = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<link rel="icon" type="image/svg+xml" href="{base}favicon.svg">
<link rel="stylesheet" href="{base}style.css">
</head>
<body>
<header class="top"><a href="{base}">CrossDeck Apps</a></header>
<main>
"""

FOOT = """<footer>CrossDeck Apps, GPL-3.0-or-later. Mostly ported from CrossRetro.
<a href="{repo}">Source on GitHub</a>.</footer>
</main>
</body>
</html>
"""


def apps_in_order():
    """Catalog order (tools/make_catalog.py), then any app not listed yet."""
    names = sorted(p.name for p in (ROOT / "apps").iterdir() if (p / "manifest.json").exists())
    catalog = json.loads((ROOT / "catalog.json").read_text(encoding="utf-8"))
    listed = [a["id"] for a in catalog.get("apps", [])]
    by_id = {}
    for name in names:
        manifest = json.loads((ROOT / "apps" / name / "manifest.json").read_text(encoding="utf-8"))
        by_id[manifest["id"]] = (name, manifest)
    ordered = [by_id[i] for i in listed if i in by_id]
    ordered += [v for i, v in by_id.items() if i not in listed]
    return ordered


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def needs(manifest):
    """What a reader must have for the app, for its page and the index."""
    notes = []
    if "psram" in manifest.get("requires", []):
        notes.append("X4 Pro only")
    if manifest["deck"]["min_runtime"] != "1.0":
        notes.append("needs CrossDeck 0.2.0 or later")
    return html.escape(", ".join(notes))


def main():
    apps = apps_in_order()
    rows = []
    for name, manifest in apps:
        title = html.escape(manifest["title"])
        about = ROOT / "apps" / name / "about.html"
        body = about.read_text(encoding="utf-8") if about.exists() else f"<p>{html.escape(manifest['description'])}</p>"
        folder = f"/plugins/{manifest['id']}/"
        page = HEAD.format(title=f"{title} · CrossDeck Apps", base="../")
        page += f"<h1>{title}</h1>\n{body}\n"
        page += "<h2>Where it lives</h2>\n"
        page += (f"<p>The store installs it in <code>{html.escape(folder)}</code> on the SD card: "
                 "<code>app.bin</code> and <code>manifest.json</code>, and any files listed above, which "
                 "the app writes there itself. Updating the app keeps them; removing it deletes the folder.</p>\n")
        note = needs(manifest)
        page += (f"<p class=\"note\">Version {html.escape(manifest['version'])}{', ' if note else ''}{note}. "
                 f"<a href=\"{REPO}/tree/main/apps/{name}\">Source</a>.</p>\n")
        page += FOOT.format(repo=REPO)
        write(ROOT / "docs" / "apps" / f"{name}.html", page)
        tags = ", ".join(manifest.get("tags", []))
        meta = html.escape(tags) + (f" · <b>{note}</b>" if note else "")
        rows.append(f'<div class="app"><h3><a href="apps/{name}.html">{title}</a></h3>\n'
                    f'<p>{html.escape(manifest["description"])}</p>\n'
                    f'<p class="meta">{meta} · <code>{html.escape(folder)}</code></p></div>')

    index = HEAD.format(title="CrossDeck Apps", base="")
    index += """<h1>CrossDeck Apps</h1>
<p>Games and small apps for <a href="https://github.com/hakarune/CrossDeck">CrossDeck</a>, the e-reader firmware
for the Xteink X4 and X4 Pro. They run in CrossDeck's app runtime, a sandbox that keeps them away from the reader's own
settings and passwords and from each other's code. Most are ported from CrossRetro; the others were made here.</p>
<h2>Installing</h2>
<p>On the reader, open the <b>Store</b>. Its catalog list starts with this one, CrossDeck Apps, read from
<code>catalog.json</code> in this repository only when you open it. Pick an app and install it. Every download is
checked against the size and SHA-256 in the catalog, and the catalog, the packages and every line of source are in
the repository for anyone to audit.</p>
<p>The store keeps its own files in <code>/.crossdeck/store/</code> on the card: the catalog links, a cache of what
it last read, and downloads in progress. Apps cannot read that folder.</p>
<h2>The apps</h2>
"""
    index += "\n".join(rows) + "\n"
    index += FOOT.format(repo=REPO)
    write(ROOT / "docs" / "index.html", index)
    print(f"pages: {len(apps)} apps")


if __name__ == "__main__":
    main()
