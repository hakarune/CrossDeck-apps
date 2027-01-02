#!/usr/bin/env python3
"""Writes the GitHub Pages site in docs/ from each app's manifest.json and about.html.

docs/index.html lists every app; docs/apps/<name>.html is its page, and
docs/guide.html has them all on one page, with what they share. Run by
`make pages` (and `make packages`); commit the result.
"""

import html
import json
import re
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


# The guide's chapters: a heading, and the tag that puts an app there. The
# first that fits wins, and the last takes the rest.
CHAPTERS = [
    ("Apps and tools", ("tool", "app", "wifi")),
    ("Board games", ("board",)),
    ("Card and dice games", ("cards", "dice")),
    ("Puzzles and word games", ("puzzle", "word")),
    ("Party games", ("party",)),
    ("Games that grow as you read", ("reading",)),
    ("Kids and family", ("kids",)),
    ("More games", ()),
]

GUIDE_INTRO = """<h1>Guide to the apps</h1>
<p>How every app works, on one page. Each also has <a href="./">a page of its own</a>.</p>
<h2>What they share</h2>
<h3>Installing and updating</h3>
<p>Open the <b>Store</b> on the reader, pick an app and install it. <b>Updates</b> there lists the apps that have a newer
version. An update keeps your saves and files; removing an app deletes its folder and what is in it.</p>
<h3>Moving about</h3>
<p>Tap what you want, or use the buttons: they move a frame from one thing to the next, and Select chooses. <b>Back</b>
leaves a screen, and on the first screen it leaves the app. Holding Back for a second always leaves.</p>
<h3>Folders on the SD card</h3>
<p>Every app has a folder, <code>/plugins/</code> and its id, where it keeps its saves. The full path is on its page. Some
also use folders at the top of the card. From CrossDeck 1.15.1 an app makes its folder when it saves something there.
Make the folders you want to put files in on a computer:</p>
<table>
<tr><th>Folder</th><th>App</th><th>What goes in it</th></tr>
<tr><td><code>Bible</code> or <code>sword</code></td><td>Bible</td><td>SWORD modules: <code>mods.d</code> and <code>modules</code></td></tr>
<tr><td><code>Books</code>, <code>eBooks</code> or <code>Library</code></td><td>Book Finder</td><td>the books it downloads</td></tr>
<tr><td><code>cards</code></td><td>Cards</td><td>your cards, pictures of them, and Catima's export in <code>cards/catima</code></td></tr>
<tr><td><code>flashcards</code></td><td>Flashcards</td><td>decks as <code>.csv</code>, <code>.tsv</code> or <code>.txt</code></td></tr>
<tr><td><code>Games/fiveletters</code></td><td>Five Letters</td><td>word lists, if you want more words</td></tr>
<tr><td><code>Games/hangman</code></td><td>Hangman</td><td>your own word lists</td></tr>
<tr><td><code>notes</code></td><td>Notes</td><td>your notes, as Markdown files</td></tr>
<tr><td><code>tasks</code></td><td>Tasks</td><td>your tasks, in <code>todo.txt</code></td></tr>
<tr><td><code>sketches</code></td><td>Drawing</td><td>your drawings</td></tr>
<tr><td><code>sleep</code></td><td>Wallpaper Finder</td><td>the pictures it saves</td></tr>
<tr><td><code>study</code></td><td>Study</td><td>converted Anki decks, a folder each</td></tr>
<tr><td><code>wikipedia</code></td><td>Encyclopedia</td><td>the pack of articles</td></tr>
</table>
<h3 id="wallpapers">Wallpapers and the sleep screen</h3>
<p>Set <b>Settings</b>, <b>Display</b>, <b>Sleep Screen</b> to <b>Custom</b>. Each time the reader goes to sleep it shows
the first of these that it finds:</p>
<ol>
<li><code>sleep.bmp</code> at the top of the SD card, outside every folder. Cards puts a card here while it is the sleep
screen, so a card comes before every wallpaper.</li>
<li><code>sleep.bmp</code> inside <code>.sleep</code>, or else inside <code>sleep</code>: the wallpaper you always want to see.
This needs CrossDeck 0.4.1 or later; before that it was one picture among the others.</li>
<li>Any picture in <code>.sleep</code> and <code>sleep</code>, in a shuffled order that shows each one once before any comes back.</li>
</ol>
<p>Pictures must be uncompressed BMP files, best at 480 by 800 with 24-bit color, and no larger than 2,048 by 3,072. One that
the reader cannot use, such as a JPEG renamed to <code>.bmp</code>, is passed over without a message.</p>
"""


def anchors(apps):
    """The apps by chapter, in catalog order."""
    chapters = [(title, []) for title, _ in CHAPTERS]
    for name, manifest in apps:
        tags = manifest.get("tags", [])
        at = len(CHAPTERS) - 1
        if "game" in tags:
            at = next((i for i, (_, wanted) in enumerate(CHAPTERS) if i > 0 and set(wanted) & set(tags)), at)
        else:
            at = 0
        chapters[at][1].append((name, manifest))
    return [c for c in chapters if c[1]]


def guide(apps):
    page = HEAD.format(title="Guide to the apps · CrossDeck Apps", base="") + GUIDE_INTRO
    page += "<h2>The apps</h2>\n"
    chapters = anchors(apps)
    for title, members in chapters:
        links = ", ".join(f'<a href="#{n}">{html.escape(m["title"])}</a>' for n, m in members)
        page += f"<p><b>{title}</b>: {links}.</p>\n"
    for title, members in chapters:
        page += f"<h2>{title}</h2>\n"
        for name, manifest in members:
            body = (ROOT / "apps" / name / "about.html").read_text(encoding="utf-8").strip()
            # Its headings go one step down, below the app's own.
            body = re.sub(r"(</?h)([2-4])", lambda m: m[1] + str(int(m[2]) + 2), body)
            note = needs(manifest)
            page += f'<h3 id="{name}"><a href="apps/{name}.html">{html.escape(manifest["title"])}</a></h3>\n'
            page += (f'<p class="note">{note[0].upper() + note[1:]}.</p>\n' if note else "") + body + "\n"
    write(ROOT / "docs" / "guide.html", page + FOOT.format(repo=REPO))


def main():
    apps = apps_in_order()
    guide(apps)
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
<p>How they all work, on one page: <a href="guide.html">Guide to the apps</a>.</p>
<p>Also here: <a href="fonts/">use your own font</a> on the X4 and X3, <a href="send/">send books by Bluetooth</a>, and
<a href="maps/">make a map</a>.</p>
"""
    index += "\n".join(rows) + "\n"
    index += FOOT.format(repo=REPO)
    write(ROOT / "docs" / "index.html", index)
    print(f"pages: {len(apps)} apps")


if __name__ == "__main__":
    main()
