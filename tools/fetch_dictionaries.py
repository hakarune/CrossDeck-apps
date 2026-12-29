#!/usr/bin/env python3
"""Put the dictionaries the reader can download into docs/dictionaries/.

    python tools/fetch_dictionaries.py [folder with the archives]

The Pages workflow runs this. The files are not committed. Each dictionary is a
StarDict release of its makers, a fixed version whose checksum is checked, and is
published unchanged with its licence next to it. index.json is the list that
CrossDeck reads (src/activities/settings/DictionaryDownloadActivity.cpp there)."""

import json
import io
import sys
import zipfile
from pathlib import Path

from fetch_font_tools import checked
from mirror_packages import fetch

DICTIONARIES = [
    {
        "id": "open-english-wordnet",
        "name": "Open English WordNet",
        "note": "English, 136,000 words",
        "url": "https://github.com/globalwordnet/english-wordnet/releases/download/2026-edition/english-wordnet-2026-stardict.zip",
        "sha256": "be640eb3eec7beae5f33347d0e771a5ce84ba7327564c7b8842265d831f22538",
        "licences": {
            "LICENSE.txt": "https://raw.githubusercontent.com/globalwordnet/english-wordnet/2026-edition/LICENSE.md",
            "WNDB_License.txt": "https://raw.githubusercontent.com/globalwordnet/english-wordnet/2026-edition/WNDB_License.txt",
        },
    },
]
# The reader wants one index, uncompressed, and the data next to it.
SUFFIXES = (".ifo", ".idx", ".syn", ".dict")


def main():
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    out = Path(__file__).resolve().parents[1] / "docs" / "dictionaries"
    listed = []
    for entry in DICTIONARIES:
        home = out / entry["id"]
        home.mkdir(parents=True, exist_ok=True)
        files = []
        with zipfile.ZipFile(io.BytesIO(checked(entry["url"], entry["sha256"], folder))) as archive:
            for member in archive.infolist():
                suffix = Path(member.filename).suffix
                if suffix in SUFFIXES:
                    files.append((entry["id"] + suffix, archive.read(member)))
        if not {".idx", ".dict"} <= {Path(name).suffix for name, _ in files}:
            raise SystemExit(f"{entry['name']}: no .idx or .dict in the archive")
        for name, url in entry["licences"].items():
            files.append((name, fetch(url)))
        # The index last: a folder without one is no dictionary to the reader,
        # so a download that stops half way never looks finished.
        files.sort(key=lambda item: (item[0].endswith(".idx"), -len(item[1])))
        for name, data in files:
            (home / name).write_bytes(data)
        listed.append({
            "id": entry["id"],
            "name": entry["name"],
            "note": entry["note"],
            "files": [{"name": name, "size": len(data)} for name, data in files],
        })
        print(f"{entry['name']}: {len(files)} files, {sum(len(data) for _, data in files)} bytes")
    (out / "index.json").write_text(json.dumps({"version": 1, "dictionaries": listed}, indent=1) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
