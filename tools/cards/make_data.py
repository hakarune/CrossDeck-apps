#!/usr/bin/env python3
"""Makes apps/cards/files/cards.dat, which the Cards app reads from the SD card.

    python tools/cards/make_data.py [folder with NotoSans-*.ttf]

It holds the PDF417 patterns and the letters for the picture the reader shows
while it sleeps: an app can only draw text on the screen, not into a file.

    "CDAT", then the patterns (2787 x u16),
    four faces' index entries, one after the other: u32 offset of the bits,
      u8 width, u8 advance, u8 first row, u8 rows,
    the bits: rows padded to whole bytes, a set bit for black.
apps/cards/letters.h knows the faces' sizes; this checks that they agree.
"""

import re
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
LATIN = list(range(32, 127)) + list(range(160, 256))
ASCII = list(range(32, 127))
# Font, pixels, characters. The order is letters.h's.
FACES = [("SemiBold", 21, LATIN), ("SemiBold", 28, LATIN), ("Bold", 40, LATIN), ("Bold", 66, ASCII)]


def main():
    fonts = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "../CrossDeck/lib/EpdFont/builtinFonts/source/NotoSans"
    header = (ROOT / "apps/cards/pdf417_patterns.h").read_text(encoding="utf-8")
    body = header[header.index("{") + 1 : header.rindex("}")]
    patterns = [int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]+", body)]
    assert len(patterns) == 2787, len(patterns)
    out = b"CDAT" + struct.pack(f"<{len(patterns)}H", *patterns)
    start = len(out) + 8 * sum(len(chars) for _, _, chars in FACES)
    index = b""
    bits = b""
    heights = []
    for name, size, chars in FACES:
        font = ImageFont.truetype(str(fonts / f"NotoSans-{name}.ttf"), size)
        ascent, descent = font.getmetrics()
        heights.append(ascent + descent)
        for code in chars:
            char = chr(code)
            left, _, right, _ = font.getbbox(char)
            shift = max(0, -left)
            width = max(1, right + shift)
            picture = Image.new("1", (width, ascent + descent))
            ImageDraw.Draw(picture).text((shift, 0), char, font=font, fill=1)
            box = picture.getbbox()
            top, end = (box[1], box[3]) if box else (0, 0)
            rows = picture.crop((0, top, width, end)).tobytes() if end > top else b""
            index += struct.pack("<IBBBB", start + len(bits), width, round(font.getlength(char)), top, end - top)
            bits += rows
    letters = (ROOT / "apps/cards/letters.h").read_text(encoding="utf-8")
    known = [int(v) for v in re.search(r"kTall\[\] = \{([^}]*)\}", letters).group(1).split(",")]
    assert known == heights, f"letters.h says {known}, the fonts are {heights}"
    to = ROOT / "apps/cards/files/cards.dat"
    to.write_bytes(out + index + bits)
    print(to, to.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
