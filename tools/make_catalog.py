#!/usr/bin/env python3
"""Build release zips and refresh catalog.json entries with their real size and SHA-256."""

import argparse
import hashlib
import json
import subprocess
import zipfile
from pathlib import Path

REPO_URL = "https://github.com/hakarune/CrossDeck-apps"
# Filled by tools/mirror_packages.py when the site is published.
MIRROR_URL = "https://hakarune.github.io/CrossDeck-apps/packages"


def build_entry(app_dir: Path, build: Path, dist: Path):
    name = app_dir.name
    manifest = json.loads((app_dir / "manifest.json").read_text(encoding="utf-8"))
    binary = build / name / "app.bin"
    if not binary.exists():
        raise SystemExit(f"missing {binary}; run make first")
    version = manifest["version"]
    tag = f"{name}-{version}"
    zip_path = dist / f"{name}.zip"
    files = [(app_dir / "manifest.json", "manifest.json"), (binary, "app.bin")]
    shipped = app_dir / "files"
    files += [(path, path.relative_to(shipped).as_posix()) for path in sorted(shipped.rglob("*")) if path.is_file()]
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for path, arcname in files:
            info = zipfile.ZipInfo(arcname, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            zf.writestr(info, path.read_bytes())
    data = zip_path.read_bytes()
    entry = {
        "id": manifest["id"],
        "title": manifest["title"],
        "description": manifest["description"],
        "version": version,
        "tags": manifest.get("tags", []),
        "requires": manifest.get("requires", []),
        "min_runtime": manifest.get("deck", {}).get("min_runtime", "1.0"),
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "url": f"{REPO_URL}/releases/download/{tag}/{name}.zip",
    }
    for key in ("website", "authors", "changes"):
        if key in manifest:
            entry[key] = manifest[key]
    return entry


def published(root: Path):
    """The committed catalog's entries by id. Their zips are out in the world, so a
    version listed there must keep its size and SHA-256: a rebuild with a newer SDK
    or compiler gives other bytes, and the store would refuse the download."""
    shown = subprocess.run(["git", "show", "HEAD:catalog.json"], cwd=root, capture_output=True, encoding="utf-8")
    if shown.returncode != 0:
        return {}
    return {entry["id"]: entry for entry in json.loads(shown.stdout)["apps"]}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", default="build")
    parser.add_argument("--out", default="dist")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    build = root / args.build
    dist = root / args.out
    dist.mkdir(parents=True, exist_ok=True)
    catalog_path = root / "catalog.json"
    catalog = {"catalog": 1, "name": "CrossDeck Apps", "description": "Games and apps for CrossDeck, ported from CrossRetro.", "homepage": REPO_URL, "apps": []}
    if catalog_path.exists():
        existing = json.loads(catalog_path.read_text(encoding="utf-8"))
        catalog.update({k: v for k, v in existing.items() if k != "apps"})
    entries = {}
    kept = published(root)
    new = []
    for app_dir in sorted(p for p in (root / "apps").iterdir() if p.is_dir()):
        if not (app_dir / "manifest.json").exists():
            continue
        if not (build / app_dir.name / "app.bin").exists():
            raise SystemExit(f"missing build/{app_dir.name}/app.bin; run make first")
        manifest = json.loads((app_dir / "manifest.json").read_text(encoding="utf-8"))
        old = kept.get(manifest["id"])
        if old and old["version"] == manifest["version"]:
            entries[app_dir.name] = old
            continue
        entries[app_dir.name] = build_entry(app_dir, build, dist)
        new.append(f"{app_dir.name}-{manifest['version']}")
    # Roadmap phase 5 order; any other apps follow alphabetically.
    order = ['tictactoe', 'nim', 'dotsandboxes', 'doublingtiles', 'minesweeper', 'sudoku', 'solitaire', 'freecell', 'checkers', 'matchingpairs', 'mazes', 'colouring', 'dottodot', 'lights', 'jigsaw', 'gofish', 'oldmaid', 'war', 'snakes', 'fourinarow', 'mancala', 'flipdiscs', 'knucklebones', 'hangman', 'nonograms', 'hex', 'forehead', 'spectrumguess', 'fiveletters', 'fivedice', 'fleethunt', 'hearts', 'camelmarket', 'insider', 'chess', 'go', 'shogi', 'mahjong', 'mahjongsolitaire', 'seashore', 'whodunit', 'dungeongrid', 'traintracks', 'theintercept', 'artillery', 'ballerburg', 'fourgroups', 'trivia', 'calculator', 'sign', 'notes', 'flashcards', 'bible', 'encyclopedia', 'timer', 'weather', 'rss', 'wallfind', 'readingstats', 'bookfinder', 'calendar', 'cards', 'study', 'drawing', 'pet', 'readingquest', 'quillwild']
    names = [n for n in order if n in entries] + sorted(n for n in entries if n not in order)
    for name in names:
        entry = entries[name]
        entry["mirror"] = f"{MIRROR_URL}/{name}-{entry['version']}.zip"
    catalog["apps"] = [entries[n] for n in names]
    catalog_path.write_text(json.dumps(catalog, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"catalog: {len(catalog['apps'])} apps; to release: {' '.join(new) or 'none'}")


if __name__ == "__main__":
    main()
