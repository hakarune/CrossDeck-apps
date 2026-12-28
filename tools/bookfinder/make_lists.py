#!/usr/bin/env python3
"""Makes faded.lst and glashan.lst in apps/bookfinder/files, the books of the sites Book Finder searches by itself.

Faded Page keeps programs out of its search and Roy Glashan's Library has none, but both
have lists of all their books. They are read slowly, one page at a time, and kept in
--cache so that a run can go on where another stopped; empty it to read them anew.

A line is the site's letter and the book's place there, its title, its author and its
year, with tabs between them: F20140326 for Faded Page, G and a path for the other.
Where accents or apostrophes are in the way of a search, the words follow without them.
"""

import argparse
import hashlib
import html
import re
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

FADED = "https://www.fadedpage.com/allbooks.php"
GLASHAN = "https://freeread.de/@RGLibrary/"
AGENT = "BookFinder-lists/1.0"
NOT_BOOKS = re.compile(r"(?i)^(html ?\d?|epub|biblio.*|biogr.*|authors?|home|info.*|wiki.*)$")


def read(url: str, cache: Path) -> str:
    kept = cache / (hashlib.sha256(url.encode()).hexdigest()[:24] + ".html")
    if kept.exists():
        data = kept.read_bytes()
    else:
        time.sleep(1)
        request = urllib.request.Request(urllib.parse.quote(url, safe="%/:=&?@+,;!()'"), headers={"User-Agent": AGENT})
        try:
            data = urllib.request.urlopen(request, timeout=60).read()
        except urllib.error.HTTPError as e:
            print(f"{e.code} {url}")
            data = b""
        kept.write_bytes(data)
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        return data.decode("cp1252", "replace")


def plain(s: str) -> str:
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", s))).strip()


def name(s: str) -> str:
    """"Lewis, C. S. (Clive Staples)" as "C. S. Lewis"."""
    s = re.sub(r"\s*\([^)]*\)\s*$", "", plain(s))
    s = re.sub(r"\((\w+)\)", r"\1", s)
    last, _, first = s.partition(",")
    return f"{first.strip()} {last.strip()}".strip()


def line(book) -> str:
    text = "\t".join(part.replace("\t", " ") for part in book)
    words = f"{book[1]} {book[2]}"
    bare = unicodedata.normalize("NFD", re.sub("['\u2018\u2019]", "", words).translate(str.maketrans("øØæÆ", "oOaA")))
    bare = "".join(c for c in bare if not unicodedata.combining(c))
    if bare == words:
        return text
    changed = [b for b in re.findall(r"\w+", bare) if b not in re.findall(r"\w+", words)]
    return text + "\t" + " ".join(changed) if changed else text


def faded(cache: Path):
    books = {}
    first = read(FADED, cache)
    pages = sorted({html.unescape(u) for u in re.findall(r"href='(/allbooks\.php\?range=[^']+)'", first)})
    for url in pages:
        for row in re.findall(r"(?s)<tr>(.*?)</tr>", read(urllib.parse.urljoin(FADED, url), cache)):
            cells = re.findall(r"(?s)<td>(.*?)</td>", row)
            pid = re.search(r"pid=(\w+)", row)
            if len(cells) < 3 or not pid:
                continue
            title, writer, year = plain(cells[1]), name(cells[0]), plain(cells[2])
            if pid[1] in books:
                old = books[pid[1]]
                if writer and writer not in old[1] and len(old[1]) + len(writer) < 66:
                    books[pid[1]] = (old[0], f"{old[1]}, {writer}", old[2])
            else:
                books[pid[1]] = (title, writer, year)
    return [("F" + pid, *book) for pid, book in books.items()]


def glashan(cache: Path):
    books = {}
    seen = set()
    todo = []
    for link, who in re.findall(r'(?s)<a\s+href="([^"#]+)"[^>]*>(.*?)</a>', read(GLASHAN + "authors.html", cache)):
        if not link.startswith(("..", "http")) and "Collective" not in link:
            todo.append((urllib.parse.urljoin(GLASHAN, link), name(who), 0))
    while todo:
        url, who, depth = todo.pop(0)
        url = url.split("#")[0]
        if url in seen:
            continue
        seen.add(url)
        page = re.sub(r"(?s)<!--.*?-->", "", read(url, cache))
        for row in re.split(r"(?i)<tr\b[^>]*>", page):
            links = re.findall(r'(?is)<a\s[^>]*?href\s*=\s*"([^"]+)"[^>]*>(.*?)</a>', row)
            epub = next((u for u, _ in links if u.lower().endswith(".epub")), None)
            cells = [plain(c) for c in re.split(r"(?i)<td\b[^>]*>", row)[1:]]
            if epub and cells:
                at = urllib.parse.urljoin(url, epub.replace(" ", "%20"))
                title = re.sub(r"^\d+[a-z]?[.:]\s+", "", cells[0])
                year = re.search(r"\b1[5-9]\d\d\b", " ".join(cells[1:3]))
                if at.startswith(GLASHAN) and title and not title.startswith("...") and not NOT_BOOKS.match(title):
                    books.setdefault(urllib.parse.unquote(at[len(GLASHAN):]), (title, who, year[0] if year else ""))
                continue
            for u, text in links:
                at = urllib.parse.urljoin(url, u)
                if depth < 3 and at.startswith(url.rsplit("/", 1)[0] + "/") and at.split("#")[0].endswith(".html") and not NOT_BOOKS.match(plain(text)):
                    todo.append((at, who, depth + 1))
    return [("G" + path, *book) for path, book in books.items()]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, default=Path("build/bookfinder-lists"))
    parser.add_argument("--out", type=Path, default=Path("apps/bookfinder/files"))
    args = parser.parse_args()
    args.cache.mkdir(parents=True, exist_ok=True)
    args.out.mkdir(parents=True, exist_ok=True)
    for site in (faded, glashan):
        books = sorted(site(args.cache), key=lambda b: (b[1].casefold(), b[2].casefold()))
        print(f"{site.__name__}: {len(books)} books")
        lines = [line(book) for book in books]
        (args.out / f"{site.__name__}.lst").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
