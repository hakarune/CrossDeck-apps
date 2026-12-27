#!/usr/bin/env python3
"""Draws every app's icon from art/icons/<app>.svg, at the sizes it is used in:

    apps/<app>/icon.bmp   96 x 96, black and white: shipped in the package, for
                          the reader's shelves
    apps/<app>/app_icon.h     160, 96 and 48 pixels, for the app's own screens
                          (common/emblem.h draws them)
    icons.bin             every app's 96 pixel icon in one file, named by the
                          catalog, so the store shows apps that are not
                          installed (make_catalog.py)

    python tools/make_icons.py [app ...]

Only needed after changing the art. Needs Inkscape and Pillow.
"""

import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SIZES = (160, 96, 48)
INK = 140  # darker than this is ink


def inkscape():
    for name in ("inkscape", r"C:\Program Files\Inkscape\bin\inkscape.com"):
        found = shutil.which(name)
        if found and not found.lower().endswith("bin\\inkscape.exe"):
            return found
    sys.exit("Inkscape not found")


def drawing(tool, svg, folder):
    """The SVG's ink, centred on a white square that it just fits."""
    png = Path(folder) / f"{svg.stem}.png"
    subprocess.run([tool, str(svg), "--export-type=png", f"--export-filename={png}", "-h", "960",
                    "--export-background=white", "--export-background-opacity=1"], capture_output=True, check=True)
    image = Image.open(png).convert("L")
    image = image.crop(image.point(lambda v: 255 if v < 200 else 0).getbbox())
    side = max(image.size)
    square = Image.new("L", (side, side), 255)
    square.paste(image, ((side - image.width) // 2, (side - image.height) // 2))
    return square


def pack(square, size):
    """Rows of bits, the leftmost pixel highest, 1 for ink."""
    pixels = square.resize((size, size), Image.LANCZOS).load()
    out = bytearray()
    for y in range(size):
        for x in range(0, size, 8):
            out.append(sum((pixels[x + b, y] < INK) << (7 - b) for b in range(8)))
    return bytes(out)


def bmp(bits, size):
    """A one-bit BMP, rows from the top. Its row length is a multiple of four at these sizes."""
    head = struct.pack("<IiiHHIIiiII", 40, size, -size, 1, 1, 0, len(bits), 2835, 2835, 2, 2)
    colors = bytes((255, 255, 255, 0, 0, 0, 0, 0))
    start = 14 + len(head) + len(colors)
    return struct.pack("<2sIHHI", b"BM", start + len(bits), 0, 0, start) + head + colors + bits


def header(name, packed):
    lines = ["/* The app's picture. Drawn from " + f"art/icons/{name}.svg by tools/make_icons.py; do not edit. */",
             "#pragma once", ""]
    for size, bits in packed.items():
        lines.append(f"__attribute__((unused)) static const unsigned char kAppIcon{size}[{len(bits)}] = {{")
        for i in range(0, len(bits), 20):
            lines.append("    " + ", ".join(f"0x{b:02x}" for b in bits[i:i + 20]) + ",")
        lines.append("};")
    return "\n".join(lines) + "\n"


def main():
    names = sys.argv[1:] or sorted(p.name for p in (ROOT / "apps").iterdir() if p.is_dir())
    tool = inkscape()
    with tempfile.TemporaryDirectory() as folder:
        for name in names:
            square = drawing(tool, ROOT / "art/icons" / f"{name}.svg", folder)
            packed = {size: pack(square, size) for size in SIZES}
            (ROOT / "apps" / name / "app_icon.h").write_text(header(name, packed), encoding="utf-8", newline="\n")
            (ROOT / "apps" / name / "icon.bmp").write_bytes(bmp(packed[96], 96))
    print(f"icons: {len(names)}")


if __name__ == "__main__":
    main()
