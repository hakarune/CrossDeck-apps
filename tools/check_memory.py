#!/usr/bin/env python3
"""Checks that every app fits in the memory of a reader without PSRAM.

An X4 has about 130 KB free when an app starts. The app's own memory (app_mem)
and the pages of code kept in memory (app_cache) come out of that, and the
reader needs the rest to draw. An app that goes online shares it with Wi-Fi.
Apps whose manifest asks for PSRAM are left alone.
"""

import argparse
import json
import struct
import sys
from pathlib import Path

PAGE = 1024
PAGED = 0x40000000
CAP = 128 * 1024  # what readers up to 1.6.0 would fill with code
OFFLINE = 88 * 1024
ONLINE = 56 * 1024


def goes_online(app: Path) -> bool:
    words = ("kit::online", "dsn_wifi_connect")
    return any(w in f.read_text(encoding="utf-8") for f in app.glob("*.[ch]*") if f.suffix in (".c", ".cpp", ".h") for w in words)


def problems(app: Path, build: Path) -> list[str]:
    manifest = json.loads((app / "manifest.json").read_text(encoding="utf-8"))
    if "psram" in manifest.get("requires", []):
        return []
    head = struct.unpack("<7I", (build / app.name / "app.bin").read_bytes()[:28])
    mem, api = head[1], head[3]
    paged = bool(api & PAGED)
    code, cache = (head[5], head[6]) if paged else (0, 0)
    limit, why = (ONLINE, "with Wi-Fi on") if goes_online(app) else (OFFLINE, "in all")
    found = []
    if mem + cache > limit:
        found.append(f"takes {mem // 1024} + {cache // 1024} KB, and {limit // 1024} KB is the most {why}")
    if paged and mem + code <= CAP:
        found.append("its code is not padded: readers up to 1.6.0 would load all of it")
    if paged and manifest.get("deck", {}).get("min_runtime", "1.0") == "1.0":
        found.append('its code is paged: the manifest needs "min_runtime": "1.1"')
    return found


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--apps", nargs="*")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent / "apps"
    bad = 0
    names = args.apps or sorted(p.parent.name for p in root.glob("*/manifest.json"))
    for name in names:
        for line in problems(root / name, args.build):
            print(f"{name}: {line}")
            bad += 1
    print(f"memory: {len(names)} apps, {bad} problems")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
