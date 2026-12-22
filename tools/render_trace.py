#!/usr/bin/env python3
"""Draws one screen of desktop-runner output as a PNG, to check a layout by eye.

    deck-run build/<app>/app.bin < trace.in > out.txt
    python tools/render_trace.py out.txt screen.png [--screen N]

Shapes and text are drawn as the runner describes them; bitmaps show as a
hatched box unless DECK_PICTURES=1 was set for the runner. Needs Pillow.
"""

import argparse
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

COLORS = {"white": 255, "black": 0, "light-grey": 200, "dark-grey": 110, "scrim": 160}
NUM = r"(-?\d+)"
RECT = re.compile(NUM + "," + NUM + " " + NUM + "x" + NUM)


def screens(lines):
    """Splits the output into screens, each ending at a refresh and drawn over what was there."""
    current = []
    for line in lines:
        if line.startswith("clear"):
            current = []
        current.append(line)
        if line.startswith("refresh"):
            yield list(current)


# The reader's fonts, at its sizes: line height, then a file and size to draw it.
FONT_DIR = Path(__file__).resolve().parents[2] / "CrossDeck/lib/EpdFont/builtinFonts/source"
FONTS = {
    "small": (25, "NotoSans/NotoSans-{}.ttf", 21),
    "body": (40, "NotoSans/NotoSans-{}.ttf", 29),
    "title": (51, "NotoSans/NotoSans-{}.ttf", 37),
}


def font_for(name, bold=False):
    _, file, size = FONTS.get(name, FONTS["body"])
    style = "Bold" if bold else "Regular"
    for candidate in (FONT_DIR / file.format(style), "DejaVuSans.ttf", "arial.ttf"):
        try:
            return ImageFont.truetype(str(candidate), size)
        except OSError:
            continue
    return ImageFont.load_default()


def wrap(d, text, width, font):
    """Breaks text at spaces the way the reader does."""
    lines = []
    for paragraph in text.split("\\n"):
        line = ""
        for word in paragraph.split(" "):
            longer = f"{line} {word}" if line else word
            if line and d.textlength(longer, font=font) > width:
                lines.append(line)
                line = word
            else:
                line = longer
        lines.append(line)
    return lines


def bitmap(img, line, x, y, w, h):
    bw, bh, black_and_white, stretch = map(int, re.search(r" (\d+)x(\d+) format=(\d) mode=(\d)", line).groups())
    turn = int(re.search(r"rotation=(\d)", line).group(1))
    rows = bytes.fromhex(line.split(" data=")[1])
    if not black_and_white:  # a mask: its clear bits are ink
        rows = bytes(b ^ 0xFF for b in rows)
    ink = Image.frombytes("1", (bw, bh), rows).convert("L").rotate(-90 * turn, expand=True)
    if stretch:
        ink = ink.resize((w, h), Image.NEAREST)
    at = (x + (w - ink.width) // 2, y + (h - ink.height) // 2)
    img.paste(COLORS.get(re.search(r"color=(\S+)", line).group(1), 0), (*at, at[0] + ink.width, at[1] + ink.height), ink)


def draw(screen, size, buttons=False):
    img = Image.new("L", size, 255)
    d = ImageDraw.Draw(img)
    for line in screen:
        word = line.split(" ", 1)[0]
        m = RECT.search(line)
        if word == "clear":
            d.rectangle([0, 0, size[0], size[1]], fill=255)
        elif word in ("fill", "fill_round") and m:
            x, y, w, h = map(int, m.groups())
            color = COLORS.get(line.split()[3], 0)
            radius = int(re.search(r"radius=(\d+)", line).group(1)) if "radius=" in line else 0
            d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=radius, fill=color)
        elif word == "stroke" and m:
            x, y, w, h = map(int, m.groups())
            color = COLORS.get(line.split()[3], 0)
            width = int(re.search(r"width=(\d+)", line).group(1))
            radius = int(re.search(r"radius=(\d+)", line).group(1))
            d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=radius, outline=color, width=max(width, 1))
        elif word == "line":
            n = list(map(int, re.findall(NUM, line)[:5]))
            d.line([n[0], n[1], n[2], n[3]], fill=0, width=n[4] if len(n) > 4 else 1)
        elif word == "triangle":
            n = list(map(int, re.findall(NUM, line)[:6]))
            d.polygon([(n[0], n[1]), (n[2], n[3]), (n[4], n[5])], fill=COLORS.get(line.split()[-1], 0))
        elif word == "bitmap" and m:
            x, y, w, h = map(int, m.groups())
            if " data=" in line:
                bitmap(img, line, x, y, w, h)
                continue
            for k in range(0, w + h, 6):
                d.line([x + max(0, k - h), y + min(h, k), x + min(w, k), y + max(0, k - w)], fill=150)
            d.rectangle([x, y, x + w - 1, y + h - 1], outline=90)
        elif word == "text_box" and m:
            x, y, w, h = map(int, m.groups())
            text = re.search(r'"(.*)"', line).group(1)
            name = re.search(r"font=(\w+)", line).group(1)
            align = re.search(r"align=(\w+)", line).group(1)
            flags = int(re.search(r"flags=(\d+)", line).group(1))
            most = int(re.search(r"lines=(\d+)", line).group(1))
            font = font_for(name, flags & 1)
            height = FONTS[name][0]
            if flags & 2:
                d.rectangle([x, y, x + w - 1, y + h - 1], fill=0)
            rows = wrap(d, text, w, font)[: max(1, min(most, h // height))]
            top = y + max(0, (h - height * len(rows)) // 2)
            for row in rows:
                tw = d.textlength(row, font=font)
                tx = x if align == "left" else x + w - tw if align == "right" else x + (w - tw) / 2
                d.text((tx, top + height * 0.78), row, font=font, fill=255 if flags & 2 else 0, anchor="ls")
                top += height
        elif word == "button_hints" and buttons:
            labels = re.search(r'"(.*)"', line).group(1).split("\\n")
            band = 40
            d.rectangle([0, size[1] - band, size[0], size[1]], fill=230)
            for i, label in enumerate(labels):
                d.text((10 + i * size[0] / 4, size[1] - band + 8), label, font=font_for("small"), fill=0)
    return img


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("output")
    parser.add_argument("png")
    parser.add_argument("--screen", type=int, default=-1, help="which refresh, counting from 0; default the last")
    parser.add_argument("--size", default="480x800")
    parser.add_argument("--buttons", action="store_true", help="the output of a DECK_TOUCH=0 run: draw its hint bar")
    args = parser.parse_args()
    lines = open(args.output, encoding="utf-8").read().splitlines()
    all_screens = list(screens(lines))
    if not all_screens:
        print("no screens in the output")
        return 1
    w, h = map(int, args.size.split("x"))
    draw(all_screens[args.screen], (w, h), args.buttons).save(args.png)
    print(f"{args.png}: screen {args.screen % len(all_screens)} of {len(all_screens)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
