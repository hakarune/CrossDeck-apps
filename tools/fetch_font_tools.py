#!/usr/bin/env python3
"""Put what the font page runs on into docs/fonts/lib/.

    python tools/fetch_font_tools.py [folder with the two archives]

The Pages workflow runs this. The files are not committed: Python for the
browser (Pyodide), fontTools, and CrossDeck's font converter, each a fixed
version whose checksum is checked. With a folder, the two archives are taken
from there when it has them, and only the converter is downloaded."""

import hashlib
import io
import sys
import tarfile
from pathlib import Path

from mirror_packages import fetch

PYODIDE = ("https://github.com/pyodide/pyodide/releases/download/314.0.8/pyodide-core-314.0.8.tar.bz2",
           "ff3e5f9d9bc8e98ff30b99515535fc24d375994f47a978c61975d653e162ca37")
PYODIDE_FILES = ("pyodide.mjs", "pyodide.asm.mjs", "pyodide.asm.wasm", "python_stdlib.zip", "pyodide-lock.json")

FONTTOOLS = ("https://files.pythonhosted.org/packages/py3/f/fonttools/fonttools-4.69.1-py3-none-any.whl",
             "20e9dfac71694d9eeae48bb53c877bdf43b914794d69a769940728a1929cc835")

# The commit must be one whose .cpfont version released firmware reads.
CROSSDECK = "https://raw.githubusercontent.com/hakarune/CrossDeck/9caf11328440f99ee04eabd7dc7f0f6f4faf4a3d/lib/EpdFont/scripts/"
SCRIPTS = {
    "fontconvert_sdcard.py": "0a0a4b2afeaf5f9797292b48e9caaf3d04dfbedd9cf261d7fba58f3638d67e4e",
    "shaping_blob.py": "b7cc8f8541c83593786241e81b306b17be74059defbbcdf117b4400159eaff47",
    "cpfont_version.py": "97181fc45b1c06fa7781c6a5bf9040978b68a79533855628fe4081d2fa730171",
}


def checked(url: str, sha256: str, folder: Path | None = None) -> bytes:
    name = url.rsplit("/", 1)[1]
    local = folder / name if folder else None
    data = local.read_bytes() if local and local.is_file() else fetch(url)
    if hashlib.sha256(data).hexdigest() != sha256:
        raise SystemExit(f"{name}: wrong checksum")
    return data


def main():
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    out = Path(__file__).resolve().parents[1] / "docs" / "fonts" / "lib"
    out.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(checked(*PYODIDE, folder))) as archive:
        for name in PYODIDE_FILES:
            (out / name).write_bytes(archive.extractfile(f"pyodide/{name}").read())
    (out / "fonttools.whl").write_bytes(checked(*FONTTOOLS, folder))
    for name, sha256 in SCRIPTS.items():
        (out / name).write_bytes(checked(CROSSDECK + name, sha256))
    print(f"{len(list(out.iterdir()))} files, {sum(f.stat().st_size for f in out.iterdir())} bytes in {out}")


if __name__ == "__main__":
    main()
