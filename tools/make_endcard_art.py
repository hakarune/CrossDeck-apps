#!/usr/bin/env python3
"""Draws the lettering and the seal of End Cards into apps/endcards/art.h.

    python tools/make_endcard_art.py [CrossDeck checkout]

Only needed after changing the art. Needs Pillow, and the Noto Serif fonts that
CrossDeck carries (SIL Open Font License 1.1).
"""

import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
DECK = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT.parent / "CrossDeck"
FONTS = DECK / "lib/EpdFont/builtinFonts/source/NotoSerif"
FINE = 4  # drawn this much larger, then made smaller


def font(style, size):
    return ImageFont.truetype(str(FONTS / f"NotoSerif-{style}.ttf"), size * FINE)


def cut(image, width=None, height=None):
    """The ink alone, at the size it is used in."""
    box = image.point(lambda v: 255 if v < 250 else 0).getbbox()
    image = image.crop(box)
    scale = width / image.width if width else height / image.height if height else 1 / FINE
    return image.resize((max(1, round(image.width * scale)), max(1, round(image.height * scale))), Image.LANCZOS)


def words(text, style, size, width=None):
    image = Image.new("L", (size * FINE * len(text) + 200, size * FINE * 2), 255)
    ImageDraw.Draw(image).text((60, 60), text, font=font(style, size), fill=0)
    return cut(image, width)


def seal(size=132):
    """A rosette with two ribbons and a star."""
    s = size * FINE
    image = Image.new("L", (s, int(s * 1.36)), 255)
    d = ImageDraw.Draw(image)
    c = s / 2
    for side in (-1, 1):
        x = c + side * s * 0.17
        out = side * s * 0.12
        d.polygon([(x - s * 0.13, c), (x + s * 0.13, c), (x + out + s * 0.13, s * 1.34), (x + out, s * 1.22),
                   (x + out - s * 0.13, s * 1.34)], fill=0)
    points = []
    for i in range(64):
        r = c * (0.99 if i % 2 == 0 else 0.90)
        a = math.pi * 2 * i / 64
        points.append((c + r * math.cos(a), c + r * math.sin(a)))
    d.polygon(points, fill=0)
    for r, colour in ((0.80, 255), (0.765, 0), (0.70, 255)):
        d.ellipse([c - c * r, c - c * r, c + c * r, c + c * r], fill=colour)
    star = []
    for i in range(10):
        r = c * (0.56 if i % 2 == 0 else 0.23)
        a = math.pi * 2 * i / 10 - math.pi / 2
        star.append((c + r * math.cos(a), c + r * math.sin(a)))
    d.polygon(star, fill=0)
    return cut(image, size)


def corner(size=64):
    """The top left corner of the certificate's frame."""
    s = size * FINE
    image = Image.new("L", (s, s), 255)
    d = ImageDraw.Draw(image)
    w = 3 * FINE
    d.ellipse([-s * 0.52, -s * 0.52, s * 0.52, s * 0.52], outline=0, width=w)
    d.ellipse([-s * 0.38, -s * 0.38, s * 0.38, s * 0.38], fill=0)
    d.ellipse([s * 0.06, s * 0.06, s * 0.20, s * 0.20], fill=255)
    for x, y in ((0.66, 0.10), (0.10, 0.66), (0.50, 0.50)):
        r = s * (0.055 if x != y else 0.075)
        d.ellipse([s * x - r, s * y - r, s * x + r, s * y + r], fill=0)
    return image.resize((size, size), Image.LANCZOS)


def stamp():
    """A rubber stamp, a little crooked and with worn ink."""
    f = font("Bold", 40)
    image = Image.new("L", (300 * FINE, 190 * FINE), 255)
    d = ImageDraw.Draw(image)
    box = [30 * FINE, 55 * FINE, 270 * FINE, 125 * FINE]
    d.rounded_rectangle(box, radius=10 * FINE, outline=0, width=5 * FINE)
    d.text((150 * FINE, 90 * FINE), "FINISHED", font=f, fill=0, anchor="mm")
    image = cut(image.rotate(9, resample=Image.BICUBIC, fillcolor=255), 210)
    pixels = image.load()
    for y in range(image.height):
        for x in range(image.width):
            if (x * 73 + y * 151 + x * y * 7) % 23 == 0:
                pixels[x, y] = 255
    return image


def main():
    art = {
        "Certificate": words("Certificate", "BoldItalic", 60, 330),
        "OfReading": words("of Reading", "Italic", 28),
        "Masthead": words("The Daily Page", "Bold", 60, 420),
        "LibraryCard": words("LIBRARY CARD", "Bold", 32, 270),
        "Quote": words("\u201c", "Bold", 150),
        "Seal": seal(),
        "Corner": corner(),
        "Stamp": stamp(),
    }
    out = ["// The lettering and the seal of End Cards, drawn by tools/make_endcard_art.py.",
           "// Lettering: Noto Serif, SIL Open Font License 1.1 (THIRD-PARTY-NOTICES.md).", "#pragma once", "",
           "#include <stdint.h>", "", "struct Art {", "  int w;", "  int h;", "  const uint8_t* bits;", "};", ""]
    for name, image in art.items():
        pixels = image.load()
        data = []
        for y in range(image.height):
            for x in range(0, image.width, 8):
                data.append(sum((x + b < image.width and pixels[x + b, y] < 140) << (7 - b) for b in range(8)))
        out.append(f"static const uint8_t k{name}Bits[] = {{")
        out += ["    " + ", ".join(f"0x{v:02X}" for v in data[i:i + 16]) + "," for i in range(0, len(data), 16)]
        out += ["};", f"static const Art k{name} = {{{image.width}, {image.height}, k{name}Bits}};", ""]
    (ROOT / "apps/endcards/art.h").write_text("\n".join(out[:-1]) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
