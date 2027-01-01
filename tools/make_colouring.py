#!/usr/bin/env python3
"""Draws the pictures of the Colouring app and writes apps/colouring/pictures.h.

    python tools/make_colouring.py [--preview folder]

Every picture is made of shapes laid over each other, each with a thin line
round it. What is between the lines are the spaces to fill. The header keeps,
for every row of a picture, its stretches of line and of each space, so the app
never has to search for a space. Needs Pillow and numpy. GPL-3.0-or-later.
"""
import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

SIDE = 448
FINE = 3  # drawn this much bigger, for smooth lines
LINE = 2.6
SMALLEST = 110  # pixels: a smaller space is hard to tap and is left white
ROOT = Path(__file__).resolve().parents[1]


def spline(points, closed=True, steps=14):
    """A smooth curve through the points."""
    n = len(points)
    out = []
    for i in range(n if closed else n - 1):
        p = [points[(i + k) % n] if closed else points[min(max(i + k, 0), n - 1)] for k in (-1, 0, 1, 2)]
        for s in range(steps):
            t = s / steps
            out.append(tuple(0.5 * (2 * p[1][a] + (p[2][a] - p[0][a]) * t
                                    + (2 * p[0][a] - 5 * p[1][a] + 4 * p[2][a] - p[3][a]) * t * t
                                    + (3 * p[1][a] - p[0][a] - 3 * p[2][a] + p[3][a]) * t ** 3) for a in (0, 1)))
    if not closed:
        out.append(points[-1])
    return out


def ellipse(cx, cy, rx, ry=None, turn=0, steps=90):
    ry = rx if ry is None else ry
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    return [(cx + rx * math.cos(a) * c - ry * math.sin(a) * s, cy + rx * math.cos(a) * s + ry * math.sin(a) * c)
            for a in (2 * math.pi * i / steps for i in range(steps))]


def box(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def star(cx, cy, big, small, points=5, turn=-90):
    return [(cx + r * math.cos(a), cy + r * math.sin(a))
            for i in range(points * 2)
            for r, a in [((big, small)[i % 2], math.radians(turn + 180 * i / points))]]


def heart(cx, cy, size):
    out = []
    for i in range(60):
        t = 2 * math.pi * i / 60
        out.append((cx + size * 16 * math.sin(t) ** 3 / 17,
                    cy - size * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) / 17))
    return out


def petal(cx, cy, near, far, wide, turn):
    """A leaf from `near` to `far` away from the middle, pointing at `turn` degrees."""
    a = math.radians(turn)
    pts = [(near, 0), (near + (far - near) * .3, wide * .8), (near + (far - near) * .62, wide), (far, 0),
           (near + (far - near) * .62, -wide), (near + (far - near) * .3, -wide * .8)]
    return spline([(cx + r * math.cos(a) - w * math.sin(a), cy + r * math.sin(a) + w * math.cos(a)) for r, w in pts])


def turned(points, cx, cy, turn):
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in points]


def mirror(points):
    return [(SIDE - x, y) for x, y in points]


class Page:
    def __init__(self, name):
        self.name = name
        n = SIDE * FINE
        self.ink = np.zeros((n, n), bool)

    def mask(self, points):
        im = Image.new("1", (SIDE * FINE,) * 2)
        ImageDraw.Draw(im).polygon([(x * FINE, y * FINE) for x, y in points], fill=1)
        return np.array(im)

    def stroke(self, points, width=LINE, closed=False):
        im = Image.new("1", (SIDE * FINE,) * 2)
        d = ImageDraw.Draw(im)
        pts = [(x * FINE, y * FINE) for x, y in points]
        if closed:
            pts.append(pts[0])
        w = max(1, round(width * FINE))
        d.line(pts, fill=1, width=w, joint="curve")
        for x, y in pts:
            d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=1)
        return np.array(im)

    def add(self, points, inside=None, width=LINE):
        """A shape over what is there; `inside` keeps it within another one."""
        area, line = self.mask(points), self.stroke(points, width, True)
        if inside is not None:
            area &= inside
            line &= inside
        self.ink[area] = False
        self.ink[line] = True
        return area

    def line(self, points, inside=None, width=LINE):
        line = self.stroke(points, width)
        self.ink[line if inside is None else line & inside] = True

    def dot(self, x, y, r):
        self.ink[self.mask(ellipse(x, y, r))] = True

    def eye(self, x, y, r, look=0):
        """An eye: a white ring and a small pupil."""
        self.add(ellipse(x, y, r))
        self.dot(x + look, y, r * .45)

    def done(self):
        """The line at the picture's own size, and a number for each space."""
        n = SIDE
        ink = self.ink.reshape(n, FINE, n, FINE).sum(axis=(1, 3)) * 2 >= FINE * FINE
        ink[:2], ink[-2:], ink[:, :2], ink[:, -2:] = True, True, True, True
        label = np.zeros((n, n), int)
        spaces = []
        for y in range(n):
            for x in range(n):
                if ink[y, x] or label[y, x]:
                    continue
                number = len(spaces) + 1
                todo, found = [(y, x)], []
                label[y, x] = number
                while todo:
                    at = todo.pop()
                    found.append(at)
                    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                        b = (at[0] + dy, at[1] + dx)
                        if not ink[b] and not label[b]:
                            label[b] = number
                            todo.append(b)
                spaces.append(found)
        # Spaces too small to tap become number 0xFF, which stays white.
        order, out = [s for s in spaces if len(s) >= SMALLEST], np.zeros((n, n), np.uint8)
        for s in spaces:
            if len(s) < SMALLEST:
                for at in s:
                    out[at] = 255
        assert len(order) < 250, self.name
        marks = []
        for number, s in enumerate(order, 1):
            for at in s:
                out[at] = number
            marks.append(self.middle(s))
        return out, marks

    @staticmethod
    def middle(space):
        """The point farthest from the space's edge, for the button cursor."""
        left, last = set(space), space
        while left:
            last = list(left)
            left = {(y, x) for y, x in left
                    if (y, x + 1) in left and (y, x - 1) in left and (y + 1, x) in left and (y - 1, x) in left}
        cy, cx = sum(p[0] for p in last) / len(last), sum(p[1] for p in last) / len(last)
        return min(last, key=lambda p: (p[0] - cy) ** 2 + (p[1] - cx) ** 2)


# --- the pictures ------------------------------------------------------------

def hills(p, *heights):
    for h, w, off in heights:
        p.add([(-9, 460)] + [(x, h + w * math.sin((x + off) / 70)) for x in range(-9, 462, 6)] + [(460, 460)])


def cloud(p, x, y, s=1.0):
    p.add(spline([(x + a * s, y + b * s) for a, b in
                  ((-44, 14), (-50, -2), (-34, -14), (-20, -12), (-10, -30), (12, -30), (22, -14), (40, -16), (50, 0),
                   (42, 14), (0, 16))]))


def sun(p, x, y, r, rays=12):
    for i in range(rays):
        p.add(petal(x, y, r * .8, r * 1.75, r * .2, i * 360 / rays))
    p.add(ellipse(x, y, r))


def flower(p, x, y, r, petals=6, stem=None):
    if stem:
        p.add([(x - 3.5, y), (x + 3.5, y), (x + 3.5, stem), (x - 3.5, stem)])
        p.add(petal(x, (y + stem) / 2 + 14, 4, r * 1.5, r * .32, -30))
        p.add(petal(x, (y + stem) / 2 + 22, 4, r * 1.5, r * .32, -150))
    for i in range(petals):
        a = math.radians(i * 360 / petals - 90)
        p.add(ellipse(x + r * .68 * math.cos(a), y + r * .68 * math.sin(a), r * .42, r * .36, math.degrees(a)))
    p.add(ellipse(x, y, r * .36))


def fish():
    p = Page("FISH")
    for y, o in ((60, 0), (400, 40)):
        p.line([(x, y + 9 * math.sin((x + o) / 26)) for x in range(0, 449, 4)])
    p.add(spline([(318, 224), (420, 120), (432, 160), (396, 224), (434, 290), (420, 330)]))
    p.add(spline([(140, 130), (200, 62), (300, 84), (318, 160), (230, 150)]))
    p.add(spline([(190, 318), (240, 388), (300, 372), (286, 300)]))
    body = p.add(spline([(36, 226), (90, 146), (190, 112), (290, 156), (350, 224), (290, 296), (190, 338), (90, 306)]))
    for x in (182, 236, 290):
        p.add(spline([(x, 90), (x + 30, 224), (x, 360), (x + 24, 360), (x + 56, 224), (x + 24, 90)]), body)
    p.line(spline([(140, 110), (168, 224), (140, 350)], False), body)
    p.add(spline([(176, 232), (226, 212), (246, 244), (222, 276), (176, 260)]))
    p.eye(98, 200, 17, -3)
    p.line(spline([(44, 250), (70, 262), (92, 252)], False))
    for x, y, r in ((54, 110, 15), (84, 74, 10), (30, 62, 9)):
        p.add(ellipse(x, y, r))
    return p


def icecream():
    p = Page("ICE CREAM")
    cone = p.add([(132, 232), (316, 232), (224, 436)])
    for i in range(-6, 12):
        p.line([(i * 46, 232), (i * 46 + 110, 440)], cone)
        p.line([(448 - i * 46, 232), (338 - i * 46, 440)], cone)
    p.add(ellipse(160, 186, 68, 62))
    p.add(ellipse(288, 186, 68, 62))
    top = p.add(ellipse(224, 112, 74, 70))
    p.add(spline([(116, 226), (140, 250), (164, 232), (190, 256), (224, 234), (256, 258), (286, 232), (310, 250),
                  (334, 226), (300, 212), (224, 208), (150, 212)]))
    for x, y, t in ((180, 96, 30), (220, 130, -20), (262, 92, 60), (226, 82, 0), (184, 140, 80), (268, 136, 10)):
        p.add(turned(box(x - 15, y - 6, x + 15, y + 6), x, y, t), top)
    p.add(ellipse(224, 34, 20))
    p.line(spline([(228, 16), (240, 6), (262, 8)], False))
    for x, y, r in ((60, 90, 26), (392, 86, 26), (60, 340, 30), (388, 340, 30)):
        p.add(star(x, y, r, r * .45))
    return p


def sailboat():
    p = Page("SAILBOAT")
    sun(p, 82, 84, 34, 10)
    cloud(p, 356, 70)
    p.add(box(216, 60, 226, 330))
    right = p.add(spline([(234, 72), (330, 180), (372, 296), (300, 304), (234, 304)], True, 6))
    for y in (132, 190, 248):
        p.line([(230, y), (400, y)], right)
    left = p.add([(208, 96), (208, 304), (92, 304)])
    p.line([(208, 200), (92, 200)], left)
    p.add(heart(178, 254, 24), left)
    p.add([(226, 36), (282, 52), (226, 68)])
    hull = p.add([(66, 322), (396, 322), (344, 392), (118, 392)])
    p.line([(60, 346), (396, 346)], hull)
    for x in (160, 222, 284):
        p.add(ellipse(x, 368, 12))
    for y, o in ((384, 0), (414, 30)):
        p.add([(-9, 460)] + [(x, y - 10 * abs(math.sin((x + o) / 30))) for x in range(-9, 460, 3)] + [(460, 460)])
    return p


def cat():
    p = Page("CAT")
    p.add(spline([(330, 400), (400, 372), (404, 300), (372, 262), (396, 244), (430, 300), (424, 400), (350, 436)]))
    body = p.add(spline([(132, 430), (118, 350), (150, 270), (224, 250), (298, 270), (330, 350), (316, 430)]))
    p.add(spline([(180, 440), (172, 360), (224, 300), (276, 360), (268, 440)]), body)
    for s in (0, 1):
        f = mirror if s else (lambda q: q)
        p.add(f([(112, 150), (100, 28), (204, 84)]))
        p.add(f([(126, 120), (120, 62), (172, 90)]))
        p.add(f(ellipse(164, 428, 38, 18)))
    head = p.add(spline([(224, 70), (312, 92), (346, 168), (312, 244), (224, 268), (136, 244), (102, 168), (136, 92)]))
    for x in (192, 224, 256):
        p.add(spline([(x - 9, 60), (x + 9, 60), (x + 7, 100), (x, 118), (x - 7, 100)]), head)
    for s in (0, 1):
        f = mirror if s else (lambda q: q)
        p.add(f(ellipse(176, 162, 25, 29)))
        p.add(f(ellipse(178, 164, 12, 21)))
        p.add(f(ellipse(146, 212, 19, 14)))
        for dy in (-10, 4, 18):
            p.line(f([(126, 204 + dy * .6), (62, 196 + dy * 1.7)]))
    p.add(ellipse(224, 218, 44, 28))
    p.add([(208, 194), (240, 194), (224, 212)])
    p.line(spline([(198, 222), (212, 230), (224, 212), (236, 230), (250, 222)], False))
    collar = p.add(spline([(150, 252), (224, 284), (298, 252), (300, 272), (224, 306), (148, 272)]))
    assert collar.any()
    p.add(ellipse(224, 306, 17))
    return p


def snail():
    p = Page("SNAIL")
    sun(p, 74, 70, 30, 10)
    cloud(p, 346, 56, .9)
    hills(p, (372, 6, 0))
    p.add(spline([(40, 380), (54, 330), (48, 250), (70, 214), (112, 222), (120, 270), (132, 330), (220, 352), (340, 344),
                  (420, 372), (430, 390), (230, 396)]))
    for x, y in ((62, 150), (112, 146)):
        p.add(spline([(x + 6, 226), (x - 5, y + 14), (x + 5, y + 10), (x + 20, 222)]))
        p.eye(x, y, 16)
    p.line(spline([(62, 268), (76, 282), (96, 276)], False))
    p.add(ellipse(262, 236, 128))
    for cx, cy, r in ((268, 244, 98), (262, 250, 68), (264, 246, 40), (262, 248, 16)):
        p.add(ellipse(cx, cy, r))
    shell = p.mask(ellipse(262, 236, 128)) & ~p.mask(ellipse(268, 244, 98))
    for a in range(0, 360, 30):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        p.line([(265 + 80 * c, 240 + 80 * s), (265 + 140 * c, 240 + 140 * s)], shell)
    for x in (30, 410):
        flower(p, x, 404, 20, 5)
    return p


def balloon():
    p = Page("BALLOON")
    cloud(p, 70, 90, .95)
    cloud(p, 388, 190, .85)
    cloud(p, 70, 300, .8)
    hills(p, (404, 9, 0), (428, 6, 90))
    for a, b in ((176, 196), (272, 252), (210, 214), (238, 234)):
        p.line([(a, 284), (b, 352)])
    bag = p.add(spline([(224, 22), (318, 56), (352, 142), (316, 226), (262, 292), (186, 292), (132, 226), (96, 142),
                        (130, 56)]))
    for w in (92, 36):
        p.add(ellipse(224, 150, w, 156), bag)
    band = p.add([(80, 120), (370, 120), (370, 172), (80, 172)], bag)
    for x in range(108, 360, 29):
        p.add([(x - 14.5, 172), (x, 120), (x + 14.5, 172)], band)
    p.add(box(184, 284, 264, 300))
    basket = p.add(spline([(190, 350), (258, 350), (252, 400), (196, 400)], True, 4))
    p.line([(180, 374), (270, 374)], basket)
    for x in (212, 236):
        p.line([(x, 350), (x, 400)], basket)
    return p


def butterfly():
    p = Page("BUTTERFLY")
    for s in (0, 1):
        f = mirror if s else (lambda q: q)
        low = p.add(f(spline([(218, 250), (130, 262), (70, 318), (84, 392), (146, 420), (196, 366), (218, 290)])))
        p.add(f(spline([(200, 282), (140, 288), (100, 326), (110, 372), (146, 388), (180, 346)])), low)
        p.add(f(ellipse(140, 336, 22)), low)
        up = p.add(f(spline([(216, 232), (190, 120), (110, 36), (34, 44), (22, 130), (66, 222), (150, 254)])))
        p.add(f(spline([(198, 216), (172, 130), (110, 70), (56, 72), (50, 130), (84, 200), (150, 232)])), up)
        p.add(f(ellipse(104, 126, 34)), up)
        p.add(f(ellipse(104, 126, 17)), up)
        p.add(f(ellipse(146, 188, 18)), up)
        p.add(f(ellipse(164, 142, 11)), up)
        p.line(f(spline([(218, 118), (200, 70), (168, 44)], False)))
        p.add(f(ellipse(164, 40, 9)))
        for x, y, r in ((40, 262, 17), (32, 410, 20)):
            p.add(f(star(x, y, r, r * .45)))
    body = p.add(ellipse(224, 250, 17, 104))
    for y in range(190, 350, 26):
        p.line([(200, y), (248, y)], body)
    p.add(ellipse(224, 138, 24))
    return p


def turtle():
    p = Page("TURTLE")
    for x, y, r in ((50, 60, 20), (92, 36, 12), (400, 70, 16), (418, 400, 18), (40, 400, 14)):
        p.add(ellipse(x, y, r))
    for x, y, t in ((94, 130, 215), (354, 130, -35), (94, 330, 145), (354, 330, 35)):
        p.add(petal(x + (30 if x < 200 else -30), y + (26 if y < 200 else -26), -20, 92, 30, t))
    p.add([(208, 390), (240, 390), (224, 432)])
    p.add(ellipse(224, 62, 44, 48))
    p.eye(204, 50, 11)
    p.eye(244, 50, 11)
    p.line(spline([(206, 74), (224, 84), (242, 74)], False))
    shell = p.add(ellipse(224, 250, 148, 148))
    inner = p.add(ellipse(224, 250, 122, 122))
    for i in range(18):
        a = math.radians(i * 20)
        p.line([(224 + 110 * math.cos(a), 250 + 110 * math.sin(a)), (224 + 160 * math.cos(a), 250 + 160 * math.sin(a))],
               shell & ~inner)
    mid = [(224 + 62 * math.cos(math.radians(a)), 250 + 62 * math.sin(math.radians(a))) for a in range(30, 390, 60)]
    for i, (x, y) in enumerate(mid):
        a = math.radians(30 + 60 * i)
        p.line([(x, y), (224 + 140 * math.cos(a), 250 + 140 * math.sin(a))], inner)
    p.add(mid)
    p.add(ellipse(224, 250, 28))
    return p


def house():
    p = Page("HOUSE")
    sun(p, 390, 66, 28, 10)
    cloud(p, 76, 64, .9)
    hills(p, (344, 8, 0))
    p.add(box(292, 74, 326, 150))
    p.add(box(286, 62, 332, 78))
    p.add(box(104, 196, 344, 384))
    roof = p.add([(78, 204), (152, 96), (296, 96), (370, 204)])
    for i, y in enumerate((123, 150, 177)):
        p.line([(60, y), (390, y)], roof)
    for i in range(4):
        for x in range(50, 400, 40):
            p.line([(x + 20 * (i % 2), 96 + 27 * i), (x + 20 * (i % 2), 123 + 27 * i)], roof)
    p.add(box(196, 272, 252, 384))
    p.add(box(206, 284, 242, 322))
    p.dot(242, 340, 3.5)
    for x in (122, 268):
        p.add(box(x, 228, x + 58, 292))
        p.line([(x + 29, 228), (x + 29, 292)])
        p.line([(x, 260), (x + 58, 260)])
        p.add(box(x - 5, 292, x + 63, 306))
    p.add(spline([(196, 384), (252, 384), (300, 450), (160, 450)], True, 5))
    for x in (22, 56, 90):
        p.add([(x - 12, 430), (x - 12, 372), (x, 356), (x + 12, 372), (x + 12, 430)])
    flower(p, 356, 352, 20, 6, 430)
    flower(p, 412, 340, 22, 6, 430)
    return p


def rocket():
    p = Page("ROCKET")
    for x, y, r in ((54, 60, 20), (396, 300, 20), (120, 180, 14), (60, 330, 16), (330, 40, 14), (424, 190, 12)):
        p.add(star(x, y, r, r * .42))
    planet = p.add(ellipse(378, 104, 42))
    p.line(spline([(330, 92), (378, 84), (430, 92)], False), planet)
    p.line(spline([(330, 112), (378, 104), (430, 112)], False), planet)
    p.add(ellipse(378, 106, 68, 13, -18))
    p.add(ellipse(378, 101, 41, 30), p.mask(box(330, 50, 430, 100)))
    moon = p.add(ellipse(60, 430, 92))
    for x, y, r in ((40, 380, 13), (90, 396, 11), (52, 420, 14)):
        p.add(ellipse(x, y, r), moon)
    for w, l in ((40, 436), (26, 412), (13, 388)):
        p.add(spline([(224 - w, 334), (224 + w, 334), (224 + w * .8, 370), (224, l), (224 - w * .8, 370)]))
    for s in (0, 1):
        f = mirror if s else (lambda q: q)
        p.add(f(spline([(172, 226), (120, 288), (112, 356), (150, 336), (182, 322)], True, 8)))
    body = p.add(spline([(224, 24), (270, 90), (286, 190), (268, 330), (180, 330), (162, 190), (178, 90)]))
    p.line(spline([(150, 104), (224, 116), (300, 104)], False), body)
    p.line(spline([(150, 244), (224, 256), (300, 244)], False), body)
    p.line(spline([(150, 274), (224, 286), (300, 274)], False), body)
    p.add(ellipse(224, 170, 37))
    p.add(ellipse(224, 170, 25))
    p.add(box(186, 322, 262, 342))
    p.add(petal(224, 268, 0, 84, 9, 90))
    return p


def owl():
    p = Page("OWL")
    p.add(ellipse(366, 76, 48))
    for x, y, r in ((54, 60, 17), (110, 34, 11), (286, 40, 11), (412, 190, 13)):
        p.add(star(x, y, r, r * .42))
    branch = p.add(spline([(-20, 380), (120, 366), (300, 374), (470, 356), (470, 392), (300, 404), (120, 398), (-20, 410)]))
    assert branch.any()
    for x, y, t in ((48, 372, -70), (86, 400, 70), (386, 368, -60), (404, 390, 60)):
        p.add(petal(x, y, 0, 54, 15, t))
    p.add([(190, 380), (258, 380), (270, 440), (224, 426), (178, 440)])
    body = p.add(spline([(224, 92), (304, 110), (330, 210), (318, 320), (224, 388), (130, 320), (118, 210), (144, 110)]))
    belly = p.add(ellipse(224, 300, 68, 84), body)
    for i, y in enumerate(range(236, 392, 26)):
        for x in range(140, 320, 34):
            p.line([(x + 17 * (i % 2) + 17 * math.cos(a), y + 15 * math.sin(a))
                    for a in (math.pi * k / 12 for k in range(13))], belly)
    for s in (0, 1):
        f = mirror if s else (lambda q: q)
        wing = p.add(f(spline([(132, 200), (176, 236), (170, 320), (134, 356), (106, 290)])))
        for y in (262, 294, 326):
            p.line(f(spline([(96, y - 10), (136, y + 6), (184, y - 14)], False)), wing)
        p.add(f([(138, 128), (126, 56), (196, 100)]))
        p.add(f(ellipse(184, 162, 42)))
        p.add(f(ellipse(184, 162, 27)))
        p.add(f(ellipse(186, 162, 13)))
        for dx in (-14, 0, 14):
            p.add(f(ellipse(192 + dx, 382, 7.5, 13)))
    p.add([(210, 178), (238, 178), (224, 212)])
    return p


def train():
    p = Page("TRAIN")
    sun(p, 52, 54, 24, 10)
    for x, y, r in ((300, 84, 20), (338, 58, 25), (390, 40, 30)):
        p.add(ellipse(x, y, r))
    hills(p, (250, 14, 30))
    p.add(box(-9, 366, 460, 378))
    for x in range(0, 448, 44):
        p.add(box(x + 6, 378, x + 30, 400))
    p.add(box(276, 126, 312, 200))
    p.add([(264, 104), (324, 104), (312, 130), (276, 130)])
    p.add(spline([(212, 196), (212, 168), (246, 168), (246, 196)], True, 5))
    boiler = p.add(box(150, 192, 350, 300))
    for x in (196, 254, 312):
        p.line([(x, 192), (x, 300)], boiler)
    p.add(ellipse(350, 246, 20, 54))
    p.add(box(30, 128, 154, 320))
    p.add(box(16, 108, 168, 132))
    p.add(box(50, 152, 92, 208))
    p.add(box(100, 152, 140, 208))
    p.add(heart(92, 246, 24))
    p.add(box(22, 300, 362, 324))
    p.add([(360, 300), (424, 366), (344, 366), (344, 324)])
    p.line([(376, 318), (366, 366)])
    p.line([(396, 338), (392, 366)])
    for x, r in ((80, 42), (178, 32), (248, 32), (316, 32)):
        p.add(ellipse(x, 366 - r, r))
        for a in range(0, 360, 60 if r > 40 else 90):
            p.line([(x, 366 - r), (x + r * math.cos(math.radians(a + 30)), 366 - r + r * math.sin(math.radians(a + 30)))])
        p.add(ellipse(x, 366 - r, r * .36))
    return p


def dinosaur():
    p = Page("DINOSAUR")
    sun(p, 64, 66, 28, 10)
    cloud(p, 210, 50, .85)
    hills(p, (366, 8, 0), (412, 6, 60))
    for x, y, t in ((288, 104, -76), (272, 152, -62), (236, 194, -36), (192, 216, -20), (148, 230, -28), (108, 256, -42),
                    (74, 290, -48)):
        p.add(turned([(x - 23, y + 16), (x, y - 30), (x + 23, y + 16)], x, y, t))
    p.add(spline([(236, 330), (230, 400), (266, 404), (276, 340)], True, 8))
    p.add(spline([(118, 330), (106, 400), (146, 404), (156, 340)], True, 8))
    body = p.add(spline([(330, 66), (396, 70), (424, 104), (404, 134), (354, 136), (336, 190), (318, 290), (270, 350),
                         (150, 356), (80, 350), (16, 382), (52, 312), (124, 244), (214, 216), (268, 170), (290, 100)]))
    p.add(spline([(330, 138), (338, 190), (320, 290), (270, 352), (160, 360), (240, 318), (288, 250), (306, 170)]), body)
    for y in (186, 220, 254, 286):
        p.line([(280, y + (y - 186) * .2), (350, y - 8)], p.mask(spline([(330, 138), (338, 190), (320, 290), (270, 352),
                                                                 (160, 360), (240, 318), (288, 250), (306, 170)])) & body)
    p.add(spline([(196, 330), (186, 404), (230, 408), (244, 330)], True, 8))
    p.add(spline([(72, 340), (70, 404), (112, 408), (124, 340)], True, 8))
    for x in (198, 216):
        p.add(ellipse(x, 401, 8, 7))
    for x in (84, 101):
        p.add(ellipse(x, 401, 8, 7))
    for x, y, r in ((150, 290, 17), (196, 262, 14), (106, 316, 13), (228, 292, 12), (300, 132, 11)):
        p.add(ellipse(x, y, r), body)
    p.eye(356, 92, 11, 3)
    p.dot(410, 96, 3)
    p.line(spline([(372, 120), (396, 122), (416, 112)], False))
    flower(p, 400, 356, 20, 6, 430)
    flower(p, 348, 376, 17, 5, 436)
    return p


def cupcake():
    p = Page("CUPCAKE")
    for s in (0, 1):
        f = mirror if s else (lambda q: q)
        for x, y, r in ((52, 70, 24), (40, 210, 18), (44, 380, 24)):
            p.add(f(heart(x, y, r)))
    cup = p.add([(112, 270), (336, 270), (304, 424), (144, 424)])
    for i in range(1, 8):
        p.line([(112 + 28 * i, 262), (144 + 20 * i, 430)], cup)
    for y, w, h in ((248, 138, 44), (190, 108, 42), (136, 76, 38), (92, 44, 32)):
        layer = p.add(spline([(224 - w, y), (224 - w * .8, y - h * .8), (224, y - h), (224 + w * .8, y - h * .8),
                              (224 + w, y), (224 + w * .75, y + h * .75), (224, y + h * .9), (224 - w * .75, y + h * .75)]))
        for k in range(max(1, w // 26)):
            x = 224 - w * .62 + k * (w * 1.24 / max(1, w // 26 - 1)) if w // 26 > 1 else 224
            p.add(ellipse(x, y + (8 if k % 2 else -6), 9.5), layer)
    p.add(ellipse(224, 52, 21))
    p.line(spline([(226, 32), (236, 14), (262, 10)], False))
    return p


def mandala(name, rings, middle):
    p = Page(name)
    p.add(ellipse(224, 224, 216))
    for kind, n, near, far, wide, off in rings:
        for i in range(n):
            t = 360 / n * (i + off) - 90
            a = math.radians(t)
            if kind == "petal":
                p.add(petal(224, 224, near, far, wide, t))
            elif kind == "dot":
                p.add(ellipse(224 + near * math.cos(a), 224 + near * math.sin(a), far))
            elif kind == "tooth":
                h = math.radians(180 / n)
                p.add([(224 + near * math.cos(a - h), 224 + near * math.sin(a - h)), (224 + far * math.cos(a), 224 + far * math.sin(a)),
                       (224 + near * math.cos(a + h), 224 + near * math.sin(a + h))])
        if kind == "ring":
            p.add(ellipse(224, 224, near))
    p.add(star(224, 224, middle, middle * .5, 8))
    p.add(ellipse(224, 224, middle * .36))
    return p


def sunflower():
    return mandala("SUN WHEEL", [
        ("petal", 16, 120, 212, 20, .5), ("petal", 16, 110, 196, 17, 0), ("ring", 1, 132, 0, 0, 0), ("dot", 16, 116, 11, 0, 0),
        ("ring", 1, 100, 0, 0, 0), ("petal", 12, 30, 98, 14, 0), ("ring", 1, 46, 0, 0, 0)], 40)


def snowstar():
    return mandala("STAR WHEEL", [
        ("dot", 24, 200, 11, 0, 0), ("ring", 1, 186, 0, 0, 0), ("tooth", 12, 146, 184, 0, 0), ("ring", 1, 146, 0, 0, 0),
        ("petal", 12, 60, 144, 17, .5), ("petal", 12, 50, 122, 13, 0), ("ring", 1, 76, 0, 0, 0), ("dot", 12, 61, 10, 0, 0)], 46)


def castle():
    p = Page("CASTLE")
    sun(p, 142, 60, 26, 10)
    cloud(p, 388, 60, .8)
    hills(p, (370, 8, 0))

    def tower(x, w, top, bottom, roof):
        p.add(box(x - w, top, x + w, bottom))
        for k in range(5):
            bx = x - w - 6 + k * (2 * w + 12) / 5
            if k % 2 == 0:
                p.add(box(bx, top - 14, bx + (2 * w + 12) / 5, top + 4))
        p.add(box(x - w - 6, top, x + w + 6, top + 14))
        if roof:
            p.line([(x, top - 14 - roof), (x, top - 44 - roof)])
            p.add([(x, top - 44 - roof), (x + 30, top - 34 - roof), (x, top - 24 - roof)])
            p.add([(x - w - 4, top - 10), (x, top - 14 - roof), (x + w + 4, top - 10)])
    tower(224, 52, 154, 300, 70)
    p.add(spline([(208, 228), (208, 200), (224, 186), (240, 200), (240, 228)], True, 6))
    wall = p.add(box(84, 264, 364, 384))
    for i, y in enumerate(range(264, 390, 24)):
        p.line([(84, y), (364, y)], wall)
        for x in range(84, 370, 40):
            p.line([(x + 20 * (i % 2), y), (x + 20 * (i % 2), y + 24)], wall)
    for x in (66, 382):
        tower(x, 38, 204, 390, 62)
        for y in (244, 306):
            p.add(spline([(x - 11, y + 32), (x - 11, y + 10), (x, y), (x + 11, y + 10), (x + 11, y + 32)], True, 6))
    gate = p.add(spline([(178, 384), (178, 322), (196, 290), (224, 280), (252, 290), (270, 322), (270, 384)], True, 6))
    for x in (201, 224, 247):
        p.line([(x, 270), (x, 390)], gate)
    for y in (316, 350):
        p.line([(170, y), (280, y)], gate)
    p.add([(178, 384), (270, 384), (306, 450), (142, 450)])
    for x in (30, 104, 346, 420):
        flower(p, x, 418, 17, 5)
    return p


def sea():
    p = Page("UNDER THE SEA")
    p.line([(x, 26 + 7 * math.sin(x / 22)) for x in range(0, 449, 4)])
    hills(p, (388, 9, 20))
    for x, h, lean in ((30, 200, 10), (58, 250, -9), (396, 210, 9), (424, 260, -10)):
        pts = [(x + lean * math.sin(k * 1.1), 400 - h * k / 7) for k in range(8)]
        p.add(spline([(a - 8, b) for a, b in pts] + [(a + 8, b) for a, b in pts[::-1]]))

    def little(x, y, s, way=1):
        g = lambda pts: [(x + way * a * s, y + b * s) for a, b in pts]  # noqa: E731
        p.add(spline(g([(34, 0), (66, -28), (58, 0), (66, 28)])))
        body = p.add(spline(g([(-50, 0), (-18, -30), (22, -24), (44, 0), (22, 24), (-18, 30)])))
        for k in (-2, 16):
            p.line(spline(g([(k, -40), (k + 9, 0), (k, 40)]), False), body)
        p.eye(x - way * 28 * s, y - 6 * s, 7.5 * s + 1)
    little(120, 90, .95)
    little(330, 84, .8, -1)
    little(112, 196, .62, -1)
    # An octopus
    for x in (84, 54, 22):
        for f in (lambda q: q, mirror):
            p.add(f(spline([(224 - x * .55 - 12, 226), (224 - x * .95 - 10, 276), (224 - x * 1.3 - 18, 312),
                            (224 - x * 1.3 - 14, 332), (224 - x * 1.1 + 4, 326), (224 - x * .9 + 11, 280),
                            (224 - x * .55 + 12, 226)])))
    p.add(spline([(224, 104), (282, 130), (292, 190), (268, 246), (224, 256), (180, 246), (156, 190), (166, 130)]))
    p.eye(202, 186, 15)
    p.eye(246, 186, 15)
    p.line(spline([(206, 218), (224, 228), (242, 218)], False))
    for x, y, r in ((200, 140, 10), (230, 128, 12), (256, 148, 9)):
        p.add(ellipse(x, y, r))
    p.add(star(120, 406, 30, 14))
    p.add(ellipse(120, 406, 8))
    shell = p.add(spline([(292, 430), (272, 404), (290, 378), (320, 372), (350, 378), (368, 404), (348, 430)]))
    for x in (276, 298, 320, 342, 364):
        p.line([(320, 436), (x, 364)], shell)
    for x, y, r in ((70, 160, 11), (90, 132, 8), (380, 150, 10), (372, 180, 8), (110, 252, 11), (352, 200, 13), (340, 168, 9)):
        p.add(ellipse(x, y, r))
    return p


def garden():
    p = Page("GARDEN")
    sun(p, 224, 62, 34, 14)
    cloud(p, 72, 58, .85)
    cloud(p, 376, 58, .85)
    hills(p, (300, 12, 0), (352, 9, 100), (414, 7, 40))
    for x, y, r, n, s in ((52, 196, 38, 8, 372), (140, 240, 32, 6, 390), (306, 240, 32, 6, 390), (396, 196, 38, 8, 372)):
        flower(p, x, y, r, n, s)
    flower(p, 224, 210, 48, 10, 400)
    for x in (96, 268, 356):
        p.add([(x - 3, 330), (x + 3, 330), (x + 3, 420), (x - 3, 420)])
        cup = spline([(x - 20, 292), (x - 10, 304), (x, 286), (x + 10, 304), (x + 20, 292), (x + 18, 326), (x, 338), (x - 18, 326)])
        p.add(cup)
    for s in (0, 1):
        f = mirror if s else (lambda q: q)
        p.add(f(spline([(118, 138), (98, 112), (82, 124), (92, 144), (112, 148)])))
        p.add(f(spline([(118, 138), (138, 112), (154, 124), (144, 144), (124, 148)])))
        p.add(f(ellipse(118, 142, 5, 16)))
    return p


def hearts():
    p = Page("HEART QUILT")
    for j in range(4):
        for i in range(4):
            x, y = 56 + 112 * i, 56 + 112 * j
            p.add(box(x - 56, y - 56, x + 56, y + 56))
            if (i + j) % 2 == 0:
                p.add([(x, y - 54), (x + 54, y), (x, y + 54), (x - 54, y)])
                p.add(heart(x, y + 1, 30))
            elif (i - j) % 4 in (1,):
                p.add(ellipse(x, y, 48))
                p.add(star(x, y, 45, 20))
                p.add(ellipse(x, y, 11))
            else:
                for k in range(4):
                    p.add(petal(x, y, 4, 56, 15, 45 + 90 * k))
                    p.add(petal(x, y, 4, 46, 11, 90 * k))
                p.add(ellipse(x, y, 13))
    return p


EASY = [fish, icecream, sailboat, snail, balloon, cat]
NORMAL = [butterfly, dinosaur, rocket, turtle, cupcake, owl, house, train]
HARD = [sunflower, castle, sea, garden, hearts, snowstar]


def encode(label):
    """Rows of (number, length) stretches; a length of 255 and up takes two bytes."""
    data, rows = bytearray(), []
    for row in label:
        rows.append(len(data))
        cuts = np.flatnonzero(np.diff(row)) + 1
        for a, b in zip([0, *cuts], [*cuts, len(row)]):
            n = b - a
            data.append(row[a])
            data.extend([n] if n < 255 else [255, n - 255])
    rows.append(len(data))
    return bytes(data), rows


def numbers(values, per=24):
    values = [str(v) for v in values]
    return "\n".join("    " + ", ".join(values[i:i + per]) + "," for i in range(0, len(values), per))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview")
    args = ap.parse_args()
    out = ["#pragma once", "", "// Made by tools/make_colouring.py. Do not edit by hand.", "", "#include <cstdint>", "",
           "namespace colouring {", "", f"constexpr int kSide = {SIDE};", "",
           "struct Mark {", "  uint16_t x;", "  uint16_t y;", "};", "",
           "struct Picture {", "  const char* name;", "  const uint8_t* runs;    // (space, length) after another; space 0 is line",
           "  const uint16_t* rows;   // where each row starts in runs, and the end",
           "  const Mark* marks;      // a point well inside each space, from space 1 on", "  const uint16_t* tops;   // the first row of each space",
           "  const uint16_t* ends;   // the row after its last", "  uint8_t spaces;", "};", ""]
    table, total = [], 0
    for make in EASY + NORMAL + HARD:
        p = make()
        label, marks = p.done()
        data, rows = encode(label)
        assert len(data) < 65536, p.name
        total += len(data)
        tops = [int(np.flatnonzero((label == k).any(axis=1))[0]) for k in range(1, len(marks) + 1)]
        ends = [int(np.flatnonzero((label == k).any(axis=1))[-1]) + 1 for k in range(1, len(marks) + 1)]
        key = "".join(w.title() for w in p.name.split())
        out += [f"inline constexpr uint8_t kRuns{key}[] = {{", numbers(data, 32), "};",
                f"inline constexpr uint16_t kRows{key}[] = {{", numbers(rows), "};",
                f"inline constexpr Mark kMarks{key}[] = {{", numbers([f"{{{x}, {y}}}" for y, x in marks], 12), "};",
                f"inline constexpr uint16_t kTops{key}[] = {{", numbers(tops), "};",
                f"inline constexpr uint16_t kEnds{key}[] = {{", numbers(ends), "};", ""]
        table.append(f'    {{"{p.name}", kRuns{key}, kRows{key}, kMarks{key}, kTops{key}, kEnds{key}, {len(marks)}}},')
        black = (label == 0).mean() * 100
        print(f"{p.name:14} {len(marks):3} spaces, {black:4.1f}% line, {len(data)} bytes")
        if args.preview:
            Path(args.preview).mkdir(parents=True, exist_ok=True)
            Image.fromarray(np.where(label == 0, 0, 255).astype(np.uint8)).save(Path(args.preview) / f"{key}.png")
    a, b = len(EASY), len(EASY) + len(NORMAL)
    out += ["inline constexpr Picture kPictures[] = {", *table, "};", "", "// The pictures of each level: from one number to before the next.",
            f"constexpr uint8_t kLevels[4] = {{0, {a}, {b}, {len(table)}}};", "", "}  // namespace colouring", ""]
    (ROOT / "apps/colouring/pictures.h").write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(f"{total} bytes in all")


if __name__ == "__main__":
    main()
