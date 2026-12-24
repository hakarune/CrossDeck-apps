#!/usr/bin/env python3
"""Copy every package in catalog.json from its release into docs/packages/.

The Pages workflow runs this, so the site carries the catalog's `mirror` links:
the store tries them when a release download fails, and a browser emulator can
only use them, because GitHub's release server does not answer other web pages.
The copies are not committed."""

import hashlib
import json
import time
import urllib.request
from pathlib import Path


def fetch(url: str) -> bytes:
    for attempt in range(4):
        try:
            with urllib.request.urlopen(url, timeout=60) as response:
                return response.read()
        except OSError:
            if attempt == 3:
                raise
            time.sleep(5 * (attempt + 1))
    raise AssertionError("unreachable")


def main():
    root = Path(__file__).resolve().parents[1]
    out = root / "docs" / "packages"
    out.mkdir(parents=True, exist_ok=True)
    total = 0
    apps = json.loads((root / "catalog.json").read_text(encoding="utf-8"))["apps"]
    for app in apps:
        data = fetch(app["url"])
        if len(data) != app["size"] or hashlib.sha256(data).hexdigest() != app["sha256"]:
            raise SystemExit(f"{app['title']}: the release does not match the catalog")
        (out / app["mirror"].rsplit("/", 1)[1]).write_bytes(data)
        total += len(data)
    print(f"mirrored {len(apps)} packages, {total} bytes")


if __name__ == "__main__":
    main()
