#!/usr/bin/env python3
"""Draws one screen of desktop-runner output as a PNG, to check a layout by eye.

    deck-run build/<app>/app.bin < trace.in > out.txt
    python tools/render_trace.py out.txt screen.png [--screen N]

Shapes and text are drawn as the runner describes them; bitmaps show as a
hatched box (the runner does not print their pixels). Needs Pillow.
"""

import argparse
import re
import sys

from PIL import Image, ImageDraw, ImageFont

COLORS = {"white": 255, "black": 0, "light-grey": 200, "dark-grey": 110, "scrim": 160}
NUM = r"(-?\d+)"
RECT = re.compile(NUM + "," + NUM + " " + NUM + "x" + NUM)


def screens(lines):
    """Splits the output into screens, each ending at a refresh."""
    current = []
    for line in lines:
        current.append(line)
        if line.startswith("refresh"):
            yield current
            current = []


def font_for(name):
    size = {"small": 13, "body": 18, "title": 24}.get(name, 18)
    for candidate in ("DejaVuSans.ttf", "arial.ttf"):
        try:
            return ImageFont.truetype(candidate, size)
        except OSError:
            continue
    return ImageFont.load_default()


def draw(screen, size):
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
        elif word == "bitmap" and m:
            x, y, w, h = map(int, m.groups())
            for k in range(0, w + h, 6):
                d.line([x + max(0, k - h), y + min(h, k), x + min(w, k), y + max(0, k - w)], fill=150)
            d.rectangle([x, y, x + w - 1, y + h - 1], outline=90)
        elif word == "text_box" and m:
            x, y, w, h = map(int, m.groups())
            text = re.search(r'"(.*)"', line).group(1)
            font = font_for(re.search(r"font=(\w+)", line).group(1))
            align = re.search(r"align=(\w+)", line).group(1)
            flags = int(re.search(r"flags=(\d+)", line).group(1))
            fill = 255 if flags & 2 else 0
            tw = d.textlength(text, font=font)
            tx = x if align == "left" else x + w - tw if align == "right" else x + (w - tw) / 2
            bbox = font.getbbox("Ag")
            ty = y + (h - (bbox[3] - bbox[1])) / 2 - bbox[1]
            d.text((tx, ty), text, font=font, fill=fill)
        elif word == "button_hints":
            labels = re.search(r'"(.*)"', line).group(1).split("\\n")
            band = 28
            d.rectangle([0, size[1] - band, size[0], size[1]], fill=230)
            for i, label in enumerate(labels):
                d.text((10 + i * size[0] / 4, size[1] - band + 6), label, font=font_for("small"), fill=0)
    return img


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("output")
    parser.add_argument("png")
    parser.add_argument("--screen", type=int, default=-1, help="which refresh, counting from 0; default the last")
    parser.add_argument("--size", default="480x800")
    args = parser.parse_args()
    lines = open(args.output, encoding="utf-8").read().splitlines()
    all_screens = list(screens(lines))
    if not all_screens:
        print("no screens in the output")
        return 1
    w, h = map(int, args.size.split("x"))
    draw(all_screens[args.screen], (w, h)).save(args.png)
    print(f"{args.png}: screen {args.screen % len(all_screens)} of {len(all_screens)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
