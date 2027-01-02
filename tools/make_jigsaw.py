#!/usr/bin/env python3
"""Draws the pictures of the Jigsaw app and writes apps/jigsaw/pictures.h.

    python tools/make_jigsaw.py [--preview file]

Every picture is a full scene in nine tones, from white (0) to black (8). The
header keeps the tones of each row as stretches; the app scales them and turns
each tone into dots at the size of its board. Needs Pillow and numpy.
GPL-3.0-or-later.
"""
import argparse
import math
import random
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

from make_colouring import box, ellipse, heart, petal, spline, star, turned

WIDE, HIGH = 432, 380
FINE = 3
ROOT = Path(__file__).resolve().parents[1]


class Scene:
    def __init__(self, name, tone=0):
        self.name = name
        self.im = Image.new("L", (WIDE * FINE, HIGH * FINE), tone)

    def _mask(self, points):
        im = Image.new("1", self.im.size)
        ImageDraw.Draw(im).polygon([(x * FINE, y * FINE) for x, y in points], fill=1)
        return im

    def _stroke(self, im, points, width, fill):
        d = ImageDraw.Draw(im)
        pts = [(x * FINE, y * FINE) for x, y in points]
        w = max(1, round(width * FINE))
        d.line(pts, fill=fill, width=w, joint="curve")
        for x, y in pts:
            d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=fill)

    def add(self, points, tone, line=3.4, inside=None, ink=8):
        """A shape with a line round it; `inside` keeps it within another one."""
        area = self._mask(points)
        edge = Image.new("1", self.im.size)
        if line:
            self._stroke(edge, [*points, points[0]], line, 1)
        if inside is not None:
            area = Image.fromarray(np.array(area) & np.array(inside))
            edge = Image.fromarray(np.array(edge) & np.array(inside))
        self.im.paste(tone, mask=area)
        self.im.paste(ink, mask=edge)
        return area

    def line(self, points, width=3.4, ink=8, inside=None):
        edge = Image.new("1", self.im.size)
        self._stroke(edge, points, width, 1)
        if inside is not None:
            edge = Image.fromarray(np.array(edge) & np.array(inside))
        self.im.paste(ink, mask=edge)

    def disc(self, x, y, r, tone=8, ry=None, line=0, **more):
        return self.add(ellipse(x, y, r, ry), tone, line, **more)

    def tones(self):
        """At the picture's own size: a line wins where it covers enough, else the middle counts."""
        a = np.array(self.im).reshape(HIGH, FINE, WIDE, FINE)
        ink = (a == 8).sum(axis=(1, 3)) * 2 >= FINE * FINE
        return np.where(ink, 8, a[:, 1, :, 1]).astype(np.uint8)


# --- things in several pictures ------------------------------------------------

def eye(s, x, y, r, look=(0, 0), ring=3):
    s.disc(x, y, r, 0, line=ring)
    s.disc(x + look[0], y + look[1], r * .6)
    s.disc(x + look[0] - r * .2, y + look[1] - r * .25, r * .22, 0)


def smile(s, x, y, w, h, tongue=True):
    mouth = s.add(spline([(x - w, y), (x, y + h * .22), (x + w, y), (x + w * .6, y + h * .85), (x, y + h * 1.1),
                          (x - w * .6, y + h * .85)]), 8)
    if tongue:
        s.disc(x, y + h * 1.05, w * .5, 3, h * .42, inside=mouth)


def cheek(s, x, y, r=9, tone=3):
    s.disc(x, y, r, tone, r * .7)


def cloud(s, x, y, k=1.0, tone=0):
    s.add(spline([(x + a * k, y + b * k) for a, b in ((-44, 14), (-50, -2), (-34, -14), (-20, -12), (-10, -30), (12, -30),
                                                      (22, -14), (40, -16), (50, 0), (42, 14), (0, 16))]), tone)


def sun(s, x, y, r, face=True):
    for i in range(12):
        s.add(petal(x, y, r * .9, r * 1.7, r * .2, i * 30), 1)
    s.disc(x, y, r, 0, line=3.4)
    if face:
        for k in (-1, 1):
            s.disc(x + k * r * .34, y - r * .15, r * .11)
            cheek(s, x + k * r * .58, y + r * .2, r * .17)
        s.line(spline([(x - r * .36, y + r * .22), (x, y + r * .48), (x + r * .36, y + r * .22)], False), 3)


def ground(s, height, wave, tone, off=0, step=70, **more):
    return s.add([(-9, 400)] + [(x, height + wave * math.sin((x + off) / step)) for x in range(-9, 446, 6)] + [(446, 400)],
                 tone, **more)


def flower(s, x, y, r, tone=0, stem=0):
    if stem:
        s.line([(x, y), (x, y + stem)], 4)
        s.add(petal(x, y + stem * .7, 2, r * 1.5, r * .35, -35), 5, 2)
    for i in range(5):
        a = math.radians(72 * i - 90)
        s.disc(x + r * .6 * math.cos(a), y + r * .6 * math.sin(a), r * .44, tone, line=2.4)
    s.disc(x, y, r * .36, 5, line=2.4)


def sky_stars(s, seed, count, top=HIGH, tone=0):
    rnd = random.Random(seed)
    for _ in range(count):
        x, y, r = rnd.uniform(8, 424), rnd.uniform(8, top - 8), rnd.choice((1.6, 1.6, 2.4, 6, 9))
        if r > 5:
            s.add(star(x, y, r, r * .38, 4), tone, 0)
        else:
            s.disc(x, y, r, tone)


def wheel(s, x, y, r, knobs=12):
    for i in range(knobs):
        a = math.radians(360 * i / knobs)
        s.add(turned(box(x - r * .13, y - r * 1.12, x + r * .13, y - r * .7), x, y, math.degrees(a)), 8, 2)
    s.disc(x, y, r, 7, line=4)
    s.disc(x, y, r * .55, 1, line=4)
    for i in range(5):
        a = math.radians(72 * i - 90)
        s.disc(x + r * .33 * math.cos(a), y + r * .33 * math.sin(a), r * .09)
    s.disc(x, y, r * .14, 4, line=2.5)


def flip(points, about):
    return [(2 * about - x, y) for x, y in points]


# --- the pictures ----------------------------------------------------------------

def rocket():
    s = Scene("ROCKET RIDE", 8)
    sky_stars(s, 5, 62)
    moon = s.disc(70, 352, 120, 2, line=3)
    for x, y, r in ((30, 300, 17), (96, 286, 12), (122, 336, 19), (60, 346, 22)):
        s.disc(x, y, r, 4, r * .8, line=2.6, inside=moon)
    p = s.disc(362, 84, 42, 3, line=3)
    for y in (64, 84, 104):
        s.add([(300, y - 5), (430, y - 12), (430, y - 2), (300, y + 5)], 6, 0, p)
    s.line(spline([(326, 104), (304, 122), (330, 122), (392, 88), (420, 62), (400, 62)], False), 6, 0)
    # the rocket, flying to the upper right
    t = lambda pts: turned(pts, 226, 190, 32)
    for k, tone, w in ((96, 2, 30), (68, 0, 19)):
        s.add(t(spline([(226 - w, 276), (226 - w * .9, 276 + k * .5), (226 - w * .3, 276 + k * .62), (226, 276 + k),
                        (226 + w * .3, 276 + k * .62), (226 + w * .9, 276 + k * .5), (226 + w, 276)])), tone)
    for k in (0, 1):
        f = (lambda q: flip(q, 226)) if k else (lambda q: q)
        s.add(t(f(spline([(182, 190), (140, 236), (136, 288), (186, 262)]))), 5)
    hull = s.add(t(spline([(226, 48), (262, 92), (276, 160), (270, 226), (254, 272), (198, 272), (182, 226), (176, 160),
                           (190, 92)])), 0)
    s.add(t([(160, 40), (292, 40), (292, 104), (160, 104)]), 5, inside=hull)
    s.add(t([(160, 238), (292, 238), (292, 256), (160, 256)]), 5, inside=hull)
    cx, cy = t([(226, 158)])[0]
    s.disc(cx, cy, 39, 4, line=4)
    glass = s.disc(cx, cy, 30, 1, line=3.4)
    # a puppy looks out
    for k in (-1, 1):
        s.add(ellipse(cx + k * 21, cy + 1, 8, 15, k * -18), 6, 2.6, glass)
    s.disc(cx, cy + 6, 19, 0, 18, line=2.6, inside=glass)
    for k in (-1, 1):
        s.disc(cx + k * 7, cy + 1, 3.4)
    s.disc(cx, cy + 9, 4.4, 8, 3.4)
    s.line(spline([(cx - 7, cy + 14), (cx - 3, cy + 17), (cx, cy + 13), (cx + 3, cy + 17), (cx + 7, cy + 14)], False), 2.4)
    # and someone waves from a saucer
    dome = s.add(spline([(56, 104), (62, 62), (96, 42), (130, 62), (136, 104)]), 1, 3.4, ink=0)
    s.line(spline([(56, 104), (62, 62), (96, 42), (130, 62), (136, 104)], False), 2, 0)
    for k in (-1, 1):
        s.line([(96 + k * 8, 76), (96 + k * 16, 56)], 3, 8)
        s.disc(96 + k * 16, 56, 4, 8)
    s.disc(96, 94, 22, 4, line=3, inside=dome)
    for k in (-10, 2, 14):
        pass
    eye(s, 96, 88, 11)
    s.line(spline([(86, 103), (96, 108), (106, 103)], False), 2.6)
    s.add(ellipse(96, 116, 70, 20), 3, 3, ink=0)
    for x in (48, 80, 112, 144):
        s.disc(x, 116, 6, 0, line=2)
    return s


def dinosaurs():
    s = Scene("DINO PICNIC", 1)
    sun(s, 62, 62, 30)
    s.add(spline([(300, 250), (340, 150), (356, 122), (398, 122), (414, 150), (460, 250)]), 4)
    s.add(spline([(352, 130), (350, 160), (366, 150), (372, 190), (386, 156), (402, 168), (404, 130), (378, 122)]), 0)
    cloud(s, 376, 74, 1.1, 2)
    cloud(s, 338, 38, .7, 2)
    cloud(s, 172, 48, .8)
    ground(s, 236, 9, 2, 30)
    for x, y, k in ((26, 262, 1), (414, 276, .9)):
        s.add(spline([(x - 7, y), (x - 3, y - 50), (x - 8, y - 100 * k), (x + 5, y - 100 * k), (x + 8, y - 50), (x + 9, y)]), 5)
        for a in (-160, -125, -85, -45, -12):
            s.add(petal(x, y - 100 * k, 0, 46, 11, a), 6, 2.6)
    ground(s, 292, 6, 1, 120, 50)
    # the long-necked one
    body = s.add(spline([(196, 282), (160, 300), (110, 296), (40, 330), (70, 276), (110, 226), (170, 206), (214, 196),
                         (232, 150), (226, 110), (214, 84), (230, 60), (266, 58), (294, 80), (286, 100), (264, 106),
                         (270, 150), (262, 210), (246, 262)]), 3)
    for x, y, r in ((128, 246, 14), (164, 232, 11), (196, 246, 12), (160, 264, 8), (238, 188, 8), (246, 158, 6)):
        s.disc(x, y, r, 6, inside=body)
    for x in (116, 196):
        s.add(spline([(x - 18, 268), (x - 15, 322), (x + 17, 322), (x + 19, 268)]), 3)
        for k in (-8, 2, 12):
            s.disc(x + k, 318, 4, 0, line=2)
    eye(s, 248, 78, 10, (2, 0))
    s.line(spline([(262, 96), (276, 95), (288, 88)], False), 3)
    cheek(s, 262, 88, 6, 5)
    # a little T-Rex with a sandwich
    s.add(spline([(366, 262), (408, 276), (436, 262), (428, 302), (380, 318), (356, 300)]), 5)
    for x in (326, 358):
        s.add(spline([(x - 13, 300), (x - 15, 342), (x + 17, 342), (x + 13, 300)]), 5)
    s.add(spline([(312, 240), (346, 226), (376, 256), (376, 304), (346, 326), (314, 312)]), 5)
    s.add(spline([(316, 254), (338, 250), (350, 280), (342, 314), (318, 306)]), 1, 2.6)
    s.add(spline([(286, 184), (322, 162), (366, 176), (376, 210), (352, 240), (300, 240), (278, 222)]), 5)
    for i, x in enumerate((336, 358, 374, 380)):
        s.add([(x - 8, 172 + i * 17), (x + 12, 160 + i * 17), (x + 8, 184 + i * 17)], 8, 2)
    eye(s, 326, 192, 12, (-2, 0))
    s.disc(288, 200, 3)
    smile(s, 312, 217, 24, 15)
    for x in (298, 310, 322):
        s.add([(x - 4, 219), (x + 4, 219), (x, 226)], 0, 1)
    s.line([(320, 268), (300, 274)], 9, 8)
    s.line([(320, 268), (300, 274)], 4, 5)
    s.add([(268, 260), (306, 266), (284, 288)], 0)
    s.line([(276, 266), (300, 271)], 4, 6)
    # the picnic
    cloth = s.add([(204, 334), (322, 334), (346, 372), (180, 372)], 0)
    for i in range(6):
        for j in range(3):
            if (i + j) % 2:
                a = [(204 + 118 * (i + u) / 6 - (v + j) * 8 + (v + j) * 16 * (i + u) / 6, 334 + 38 * (j + v) / 3)
                     for u, v in ((0, 0), (1, 0), (1, 1), (0, 1))]
                s.add(a, 5, 0, cloth)
    s.add(spline([(236, 342), (240, 314), (262, 306), (284, 314), (288, 342), (262, 348)]), 3)
    for x in (246, 262, 278):
        s.disc(x, 316, 4)
    for x, y in ((20, 346), (110, 352), (396, 352)):
        flower(s, x, y, 13)
    return s


def dragon():
    s = Scene("DRAGON CASTLE", 2)
    cloud(s, 60, 50, .9)
    cloud(s, 330, 40, 1)
    ground(s, 262, 14, 4, 40, 60)
    # the castle
    wall = s.add(box(230, 170, 410, 330), 1)
    for x0, x1, top in ((218, 262, 120), (380, 424, 120), (294, 346, 86)):
        s.add(box(x0, top, x1, 330), 1)
        s.add([(x0 - 8, top), (x1 + 8, top), ((x0 + x1) / 2, top - 62)], 6)
        m = (x0 + x1) / 2
        s.line([(m, top - 62), (m, top - 82)], 3)
        s.add([(m, top - 82), (m + 26, top - 75), (m, top - 66)], 0, 2.6)
        s.add(spline([(m - 9, top + 48), (m - 9, top + 26), (m, top + 16), (m + 9, top + 26), (m + 9, top + 48)]), 8)
    for x in range(266, 378, 20):
        if not 286 < x < 346:
            s.add(box(x, 158, x + 11, 172), 1)
    rnd = random.Random(3)
    for _ in range(26):
        x, y = rnd.uniform(226, 404), rnd.uniform(190, 300)
        if not (284 < x < 352 and y > 222):
            s.line([(x, y), (x + 12, y)], 2.2, 5)
    gate = s.add(spline([(290, 332), (290, 262), (320, 232), (350, 262), (350, 332)], True, 10), 7)
    for x in (305, 320, 335):
        s.line([(x, 230), (x, 332)], 3, 1, gate)
    for y in (264, 290):
        s.line([(284, y), (356, y)], 3, 1, gate)
    ground(s, 322, 5, 1, 0, 40)
    s.add(spline([(288, 330), (262, 400), (380, 400), (352, 330)]), 0)
    # the dragon
    s.add(spline([(160, 320), (222, 330), (262, 306), (268, 282), (286, 300), (268, 346), (200, 364), (140, 350)]), 4)
    s.add([(262, 290), (272, 262), (292, 292)], 6)
    for k in (0, 1):
        f = (lambda q: flip(q, 118)) if k else (lambda q: q)
        s.add(f([(84, 220), (44, 148), (14, 156), (22, 184), (6, 200), (24, 218), (16, 242), (44, 242), (54, 262), (84, 252)]), 6)
        s.line(f([(80, 226), (22, 184)]), 2.6)
        s.line(f([(80, 236), (24, 218)]), 2.6)
    s.add(spline([(118, 200), (160, 236), (176, 300), (158, 350), (78, 350), (60, 300), (76, 236)]), 4)
    belly = s.add(spline([(118, 220), (146, 250), (152, 300), (140, 342), (96, 342), (84, 300), (90, 250)]), 0)
    for y in (254, 278, 302, 326):
        s.line([(80, y), (118, y + 6), (160, y)], 2.6, 8, belly)
    for k in (-1, 1):
        s.add(ellipse(118 + k * 44, 346, 30, 15), 4)
        for d in (-14, 0, 14):
            s.disc(118 + k * 44 + d, 354, 5, 0, line=2)
        s.add(spline([(118 + k * 42, 250), (118 + k * 64, 276), (118 + k * 50, 292), (118 + k * 32, 272)]), 4)
        s.add(spline([(118 + k * 26, 126), (118 + k * 38, 86), (118 + k * 54, 78), (118 + k * 48, 112), (118 + k * 42, 138)]), 0)
    for x, y, r in ((98, 120, 13), (118, 110, 15), (138, 120, 13)):
        s.add([(x - r, y + 6), (x, y - r - 8), (x + r, y + 6)], 7, 2.6)
    s.add(spline([(118, 112), (164, 126), (178, 166), (164, 206), (118, 220), (72, 206), (58, 166), (72, 126)]), 4)
    s.add(spline([(118, 172), (160, 178), (160, 206), (118, 218), (76, 206), (76, 178)]), 2, 2.6)
    for k in (-1, 1):
        eye(s, 118 + k * 25, 152, 16, (4, 2))
        s.disc(118 + k * 11, 184, 3.4)
    smile(s, 118, 192, 26, 15)
    for k in (-1, 1):
        s.add([(118 + k * 14 - 4, 194), (118 + k * 14 + 4, 194), (118 + k * 14, 203)], 0, 1.4)
    # blowing hearts instead of fire
    for x, y, r in ((196, 176, 10), (212, 138, 13), (190, 96, 10), (206, 60, 12)):
        s.add(heart(x, y, r), 0)
    for x, y in ((16, 356), (222, 378), (412, 356)):
        flower(s, x, y, 12)
    return s


def pirates():
    s = Scene("PIRATE SHIP", 1)
    sun(s, 378, 58, 30)
    cloud(s, 66, 44, .9)
    for x, y in ((120, 82), (300, 30), (404, 140)):
        s.line(spline([(x - 16, y - 7), (x - 7, y - 9), (x, y), (x + 7, y - 9), (x + 16, y - 7)], False), 3.4)
    # an island
    s.add(spline([(330, 262), (352, 232), (392, 222), (440, 236), (446, 280)]), 2)
    s.add(spline([(384, 232), (392, 196), (382, 162), (392, 162), (402, 196), (396, 232)]), 5)
    for a in (-170, -130, -90, -45, -8):
        s.add(petal(386, 162, 0, 42, 10, a), 6, 2.6)
    # masts and sails
    for x, top in ((122, 74), (226, 34)):
        s.add(box(x - 5, top, x + 5, 260), 5)
    s.line([(226, 36), (40, 232)], 2.2)
    s.line([(226, 36), (330, 232)], 2.2)
    sail = s.add(spline([(156, 72), (226, 82), (298, 72), (308, 130), (292, 190), (226, 200), (158, 190), (172, 130)], True, 8), 0)
    for x in (172, 212, 252, 292):
        s.add(spline([(x - 8, 60), (x + 8, 60), (x + 12, 130), (x + 6, 206), (x - 8, 206), (x + 0, 130)]), 3, 0, sail)
    s.disc(232, 128, 30, 8)
    s.add(spline([(232, 104), (254, 116), (252, 138), (242, 146), (240, 154), (224, 154), (222, 146), (212, 138), (210, 116)]), 0, 2)
    for k in (-1, 1):
        s.disc(232 + k * 9, 127, 6, 8)
        s.line([(232 - k * 30, 150), (232 + k * 30, 170)], 7, 8)
        s.line([(232 - k * 30, 150), (232 + k * 30, 170)], 3, 0)
    s.add([(229, 139), (235, 139), (232, 134)], 8, 0)
    s.add(spline([(84, 104), (122, 110), (160, 104), (164, 140), (154, 178), (122, 184), (88, 178), (96, 140)], True, 8), 3)
    for x in (122, 226):
        top = 74 if x == 122 else 34
        s.add(spline([(x, top - 22), (x + 20, top - 16), (x + 40, top - 22), (x + 36, top - 10), (x + 40, top + 2), (x + 18, top - 2), (x, top)]), 8)
    # the hull
    hull = s.add(spline([(36, 226), (70, 250), (150, 258), (250, 256), (312, 236), (340, 204), (366, 204), (352, 268), (316, 332),
                         (90, 332), (56, 290)], True, 8), 5)
    for y in (276, 296, 316):
        s.line([(40, y), (360, y - 4)], 2.2, 8, hull)
    s.add(spline([(36, 226), (70, 250), (150, 258), (250, 256), (312, 236), (340, 204), (348, 216), (318, 250), (250, 270),
                  (150, 272), (66, 264), (36, 240)], True, 8), 2)
    for x in (110, 162, 214, 266):
        s.disc(x, 290, 13, 8, line=3, ink=8)
        s.disc(x, 290, 8, 4)
        s.line(ellipse(x, 290, 14) + [(x + 14, 290)], 3, 1)
    # captain bear
    for k in (-1, 1):
        s.disc(286 + k * 19, 176, 9, 4, line=3)
    s.add(spline([(262, 246), (264, 216), (286, 204), (308, 216), (310, 242)]), 7)
    s.disc(286, 192, 25, 4, 23, line=3)
    s.disc(286, 201, 12, 0, 9, line=2.4)
    s.disc(286, 196, 4)
    s.line(spline([(279, 203), (286, 207), (293, 203)], False), 2.2)
    s.disc(276, 186, 3.6)
    s.disc(297, 187, 7)
    s.line([(264, 176), (310, 188)], 2.6)
    s.add(spline([(252, 178), (264, 158), (286, 144), (308, 158), (320, 178), (286, 168)]), 8)
    s.disc(286, 159, 4, 0)
    # a parrot
    s.add(spline([(70, 246), (62, 218), (74, 198), (90, 204), (94, 230), (84, 248)]), 2)
    s.add(spline([(66, 222), (80, 220), (84, 240), (70, 252)]), 6, 2.6)
    s.disc(80, 208, 4)
    s.add([(90, 206), (102, 212), (90, 218)], 7, 2)
    for base, off, tone in ((322, 0, 3), (344, 24, 4)):
        s.add([(-9, 400)] + [(x, base - 12 * abs(math.sin((x + off) / 30))) for x in range(-9, 446, 3)] + [(446, 400)], tone)
    for x, y, d in ((64, 360, 1), (344, 362, -1)):
        f = (lambda q: q) if d > 0 else (lambda q: flip(q, x))
        s.add(f([(x - 24, y), (x - 42, y - 13), (x - 42, y + 13)]), 0)
        s.disc(x, y, 27, 0, 13, line=3)
        s.disc(x + d * 13, y - 3, 3.4)
    return s


def robots():
    s = Scene("ROBOT PARTY", 1)
    floor = s.add(box(-9, 292, 446, 400), 3)
    for x in range(-200, 640, 48):
        s.line([(216 + (x - 216) * .55, 292), (x, 400)], 2, 6, floor)
    for y in (316, 348):
        s.line([(0, y), (432, y)], 2, 6)
    # bunting
    s.line(spline([(-10, 20), (110, 52), (216, 24), (330, 52), (446, 18)], False), 3)
    for i, (x, y) in enumerate(((26, 34), (76, 47), (128, 48), (178, 32), (240, 27), (292, 42), (342, 49), (396, 36))):
        s.add([(x - 15, y), (x + 15, y), (x, y + 32)], (5, 0, 7, 2)[i % 4], 2.6)
    for x, y, t in ((30, 128, 5), (62, 104, 0), (398, 116, 2), (410, 164, 7)):
        s.line(spline([(x, y + 28), (x - 5, y + 70), (x + 4, y + 130)], False), 2)
        s.disc(x, y, 21, t, 26, line=3)
        s.disc(x - 7, y - 10, 4, 0 if t else 2, 7)
    # the big one
    for k in (-1, 1):
        s.add(box(216 + k * 32 - 15, 286, 216 + k * 32 + 15, 338), 4)
        s.add(spline([(216 + k * 32 - 28, 354), (216 + k * 32 - 24, 332), (216 + k * 32 + 24, 332), (216 + k * 32 + 28, 354)]), 6)
    for pts in ([(160, 212), (122, 236), (104, 196)], [(272, 212), (310, 196), (322, 148)]):
        s.line(pts, 17, 8)
        s.line(pts, 10, 4)
        for x, y in pts[1:]:
            s.disc(x, y, 11, 2, line=3)
    for x, y in ((104, 186), (322, 138)):
        for k in (-1, 1):
            s.add(spline([(x + k * 3, y + 8), (x + k * 18, y - 2), (x + k * 14, y - 22), (x + k * 7, y - 20), (x + k * 7, y - 6)]), 3)
    s.add(spline([(154, 186), (278, 186), (286, 290), (146, 290)], True, 3), 2)
    s.add(box(172, 204, 260, 256), 8)
    s.line([(178, 232), (194, 232), (202, 212), (214, 248), (224, 224), (232, 232), (254, 232)], 3.4, 0)
    for i in range(4):
        s.disc(180 + i * 24, 273, 7, (0, 6, 3, 0)[i], line=2.6)
    s.add(box(200, 168, 232, 188), 5)
    s.line([(216, 92), (216, 66)], 5)
    s.disc(216, 60, 10, 0, line=3)
    for k in (-1, 1):
        s.add(box(216 + k * 66 - 9, 116, 216 + k * 66 + 9, 144), 6)
    s.add(spline([(154, 94), (278, 94), (282, 170), (150, 170)], True, 3), 3)
    for k in (-1, 1):
        s.disc(216 + k * 28, 120, 19, 0, line=4)
        s.disc(216 + k * 28 + 3, 120, 9)
        s.disc(216 + k * 28, 116, 3, 0)
    s.add(box(184, 146, 248, 162), 0)
    for x in range(194, 246, 11):
        s.line([(x, 146), (x, 162)], 2.4)
    # two small ones
    for x, t in ((66, 5), (366, 1)):
        for k in (-1, 1):
            s.disc(x + k * 20, 344, 13, 7, line=3)
            s.disc(x + k * 20, 344, 4, 0)
        s.add(spline([(x - 32, 336), (x - 34, 284), (x, 262), (x + 34, 284), (x + 32, 336)]), t)
        s.line([(x, 264), (x, 246)], 3.4)
        s.add(star(x, 240, 11, 5), 0, 2.4)
        s.add(spline([(x - 22, 306), (x - 22, 284), (x + 22, 284), (x + 22, 306)], True, 4), 8)
        for k in (-1, 1):
            s.add(heart(x + k * 10, 294, 7), 0, 0)
        s.line(spline([(x - 11, 318), (x, 325), (x + 11, 318)], False), 3, 8 if t < 4 else 0)
    s.add(spline([(298, 352), (296, 322), (330, 322), (328, 352)], True, 3), 0) if False else None
    rnd = random.Random(8)
    for _ in range(26):
        x, y = rnd.uniform(6, 426), rnd.uniform(76, 280)
        if not 84 < x < 344 or y < 84:
            s.add(turned(box(x - 4, y - 2, x + 4, y + 2), x, y, rnd.uniform(0, 180)), rnd.choice((0, 5, 8)), 1.4)
    return s


def unicorn():
    s = Scene("UNICORN", 1)
    for i, tone in enumerate((6, 2, 4, 0, 5, 1)):
        r = 230 - i * 19
        s.disc(216, 292, r, tone, line=2.8)
    sky_stars(s, 21, 24, 130, 0)
    for x, y, r in ((40, 60, 17), (392, 54, 20), (216, 28, 13)):
        s.add(star(x, y, r, r * .45), 0, 2.8)
    cloud(s, 30, 262, 1.3)
    cloud(s, 408, 266, 1.3)
    ground(s, 288, 7, 3, 10, 50)
    # tail, legs, body
    s.add(spline([(306, 214), (352, 206), (372, 244), (356, 280), (374, 312), (334, 318), (326, 276), (300, 252)]), 5)
    s.line(spline([(312, 226), (346, 232), (342, 270), (350, 304)], False), 2.4)
    for x, t in ((182, 2), (288, 2), (208, 0), (262, 0)):
        s.add(spline([(x - 15, 254), (x - 12, 330), (x + 13, 330), (x + 16, 254)]), t)
        s.add(box(x - 14, 326, x + 15, 342), 7)
    s.add(spline([(176, 204), (216, 196), (280, 194), (318, 216), (316, 262), (280, 284), (206, 282), (172, 254)]), 0)
    s.add(heart(284, 234, 17), 4, 2.8)
    # neck and head
    s.add(spline([(150, 150), (196, 140), (226, 200), (222, 250), (182, 262), (164, 216)]), 0, 0)
    s.line(spline([(158, 196), (168, 226), (172, 254)], False), 3.4)
    s.add(spline([(176, 74), (196, 60), (206, 92), (192, 106)]), 0)
    horn = s.add([(140, 92), (164, 82), (128, 26)], 0)
    for k in range(4):
        s.line([(130 + k * 4, 46 + k * 13), (148 + k * 5, 40 + k * 13)], 2.6, 8, horn)
    s.add(spline([(150, 92), (188, 90), (206, 126), (196, 160), (160, 176), (110, 186), (90, 172), (92, 150), (122, 136)]), 0)
    s.add(spline([(94, 150), (112, 148), (122, 166), (116, 184), (98, 182), (90, 168)]), 2, 2.4)
    s.disc(103, 162, 3)
    s.line(spline([(104, 176), (118, 176), (128, 168)], False), 2.8)
    eye(s, 152, 130, 12, (-2, 0))
    for d in (-1, 0, 1):
        s.line([(160 + d * 5, 120 + abs(d) * 2), (167 + d * 7, 110 + abs(d) * 2)], 2.4)
    cheek(s, 150, 156, 9, 3)
    for i, (x, y) in enumerate(((176, 84), (198, 104), (210, 130), (218, 158), (224, 188), (228, 216))):
        s.disc(x, y, 21, (5, 2)[i % 2], line=3)
    for i, (x, y) in enumerate(((158, 92), (150, 98))):
        s.disc(x + 4, y - 4, 11, (2, 5)[i], line=2.8)
    for x, y, r in ((30, 340, 15), (78, 322, 12), (116, 352, 16), (236, 358, 13), (326, 350, 15), (406, 344, 15)):
        flower(s, x, y, r, (0, 2)[x % 4 == 0])
    for x, y, t in ((66, 214, 0), (352, 156, 0)):
        for k in (-1, 1):
            s.add(spline([(x, y), (x + k * 24, y - 22), (x + k * 28, y - 2), (x + k * 8, y + 4)]), 2, 2.8)
            s.add(spline([(x, y + 2), (x + k * 18, y + 6), (x + k * 14, y + 20)]), 6, 2.8)
        s.line([(x, y - 9), (x, y + 14)], 5)
    return s


def truck():
    s = Scene("MONSTER TRUCK", 2)
    for i in range(18):
        a0, a1 = math.radians(20 * i), math.radians(20 * i + 10)
        s.add([(216, 190), (216 + 420 * math.cos(a0), 190 + 420 * math.sin(a0)), (216 + 420 * math.cos(a1), 190 + 420 * math.sin(a1))], 0, 0)
    rnd = random.Random(4)
    s.add(box(-9, 120, 446, 262), 6)
    for row in range(5):
        for i in range(17):
            x, y = i * 27 + (row % 2) * 13, 134 + row * 24
            s.disc(x, y, 11, rnd.choice((0, 1, 2, 3)), line=2)
            s.disc(x - 4, y - 1, 1.5)
            s.disc(x + 4, y - 1, 1.5)
            s.line(spline([(x - 4, y + 4), (x, y + 6), (x + 4, y + 4)], False), 1.4)
    s.add(box(-9, 252, 446, 262), 0)
    s.add(spline([(-9, 300), (60, 290), (216, 300), (360, 288), (446, 298), (446, 400), (-9, 400)], True, 6), 4)
    # squashed cars
    for x, t in ((66, 1), (366, 2)):
        s.add(spline([(x - 72, 352), (x - 70, 322), (x - 34, 314), (x - 20, 296), (x + 26, 298), (x + 40, 314), (x + 70, 324), (x + 72, 352)], True, 6), t)
        s.add(spline([(x - 24, 316), (x - 14, 302), (x + 20, 304), (x + 30, 316)], True, 4), 7)
        for k in (-1, 1):
            s.disc(x + k * 42, 354, 14, 8, 11, line=3)
            s.disc(x + k * 42, 354, 5, 1)
    # the truck
    for y in (252, 262):
        s.line([(110, y), (326, y)], 8)
    for x0, x1 in ((120, 168), (262, 312)):
        for i in range(5):
            s.line([(x0 + i * 10, 228 + (i % 2) * 28), (x0 + i * 10 + 10, 228 + ((i + 1) % 2) * 28)], 4)
    cab = s.add(spline([(150, 158), (168, 104), (186, 92), (256, 92), (276, 106), (290, 158)], True, 8), 3)
    s.add([(164, 152), (178, 112), (212, 112), (212, 152)], 0)
    s.add([(224, 152), (224, 112), (254, 112), (268, 152)], 0)
    s.disc(196, 138, 14, 4, line=2.6)
    for k in (-1, 1):
        s.disc(196 + k * 10, 125, 5, 4, line=2.4)
        s.disc(196 + k * 5, 136, 2)
    s.line(spline([(190, 142), (196, 146), (202, 142)], False), 2)
    body = s.add(spline([(72, 176), (88, 160), (150, 156), (296, 156), (352, 162), (372, 182), (368, 232), (76, 232)], True, 8), 3)
    s.add(spline([(64, 240), (70, 210), (120, 176), (186, 200), (150, 206), (182, 220), (136, 222), (150, 238)], True, 3), 0, 3, body)
    s.add(spline([(64, 246), (64, 222), (102, 196), (140, 208), (108, 214), (134, 228)], True, 3), 6, 2.6, body)
    s.add(star(246, 194, 26, 12), 0)
    s.disc(354, 196, 13, 0, line=3.4)
    s.add([(338, 218), (374, 218), (374, 230), (338, 230)], 0)
    for x in (352, 362):
        s.line([(x, 218), (x, 230)], 2)
    s.line([(128, 158), (128, 92)], 9)
    s.line([(128, 158), (128, 92)], 4, 0)
    for x, y, r in ((122, 78, 13), (104, 60, 17), (78, 48, 21)):
        s.disc(x, y, r, 1, line=3)
    s.line([(178, 92), (256, 92)], 7)
    for x in (190, 216, 242):
        s.disc(x, 82, 9, 0, line=3)
    for x in (122, 312):
        wheel(s, x, 284, 56, 16)
    for x in (16, 196, 240, 418):
        s.add(spline([(x - 22, 376), (x - 12, 356), (x, 366), (x + 12, 352), (x + 24, 376)]), 5, 2.6)
    return s


def octopus():
    s = Scene("UNDER THE SEA", 3)
    for i in range(6):
        x = 30 + i * 80
        s.add([(x, -5), (x + 34, -5), (x - 30, 390), (x - 110, 390)], 2, 0)
    floor = ground(s, 330, 8, 1, 30, 40)
    rnd = random.Random(2)
    for _ in range(60):
        s.disc(rnd.uniform(4, 428), rnd.uniform(342, 376), 1.6, 5)
    for x, h, t in ((28, 150, 6), (50, 110, 5), (404, 170, 6), (382, 120, 5)):
        s.add(spline([(x - 8, 350)] + [(x - 8 + 9 * math.sin(k * 1.6), 350 - h * k / 5) for k in range(1, 5)] + [(x + 4, 350 - h)] +
                     [(x + 8 + 9 * math.sin(k * 1.6), 350 - h * k / 5) for k in range(4, 0, -1)] + [(x + 8, 350)]), t, 3)
    # the chest
    s.add(spline([(296, 304), (300, 272), (330, 258), (366, 270), (372, 302)], True, 6), 5)
    s.add(box(294, 302, 376, 348), 5)
    s.add(spline([(298, 306), (312, 292), (330, 298), (346, 288), (372, 306)]), 0)
    for x in (308, 322, 336, 350, 362):
        s.disc(x, 300, 6, 1, line=2)
    s.add(box(328, 312, 342, 330), 0, 2.6)
    # arms, each in two strokes
    for pts in ([(170, 226), (120, 236), (84, 206), (62, 222), (76, 240)], [(262, 226), (312, 236), (344, 196), (372, 206), (362, 228)],
                [(176, 240), (136, 280), (92, 274), (66, 300), (84, 318)], [(256, 240), (296, 276), (330, 244), (352, 250)],
                [(190, 250), (174, 310), (136, 322), (122, 350), (146, 360)], [(242, 250), (252, 308), (288, 330), (286, 358), (262, 360)],
                [(208, 252), (210, 320), (190, 348), (206, 366)], [(224, 252), (232, 312), (236, 344), (226, 364)]):
        c = spline(pts, False)
        n = len(c)
        for extra, tone in ((3.2, 8), (0, 1)):
            for i, (x, y) in enumerate(c):
                s.disc(x, y, 14 - 8 * i / n + extra, tone)
        for i in range(8, n - 4, 7):
            s.disc(*c[i], 2.6, 5)
    s.add(spline([(216, 62), (272, 80), (298, 138), (282, 200), (258, 244), (174, 244), (150, 200), (134, 138), (160, 80)]), 1)
    for x, y, r in ((190, 88, 9), (212, 78, 6), (254, 96, 10), (274, 122, 6), (160, 116, 7)):
        s.disc(x, y, r, 4)
    for k in (-1, 1):
        eye(s, 216 + k * 32, 152, 24, (k * -3, 2), 3.4)
        cheek(s, 216 + k * 56, 188, 11, 4)
    smile(s, 216, 194, 24, 20)
    # a top hat
    s.add(ellipse(222, 62, 44, 11, 6), 8)
    s.add(turned(box(198, 10, 246, 60), 222, 62, 6), 8)
    s.add(turned(box(197, 42, 247, 54), 222, 62, 6), 0, 2)
    for x, y, d, t in ((66, 72, 1, 0), (366, 104, -1, 6), (78, 142, 1, 5), (372, 44, -1, 0)):
        f = (lambda q: q) if d > 0 else (lambda q: flip(q, x))
        s.add(f(spline([(x - 22, y), (x - 46, y - 20), (x - 40, y), (x - 46, y + 20)])), t)
        b = s.disc(x, y, 30, t, 20, line=3)
        for k in (-6, 8):
            s.add(f(box(x + k - 3, y - 24, x + k + 3, y + 24)), 2 if t != 0 else 5, 0, b)
        eye(s, x + d * 17, y - 5, 6, ring=2)
        s.line(f(spline([(x + 16, y + 9), (x + 22, y + 9), (x + 27, y + 5)], False)), 2, 8 if t < 4 else 0)
    for x, y, r in ((120, 40, 9), (128, 18, 6), (312, 70, 8), (320, 50, 5), (300, 30, 10), (100, 108, 5), (330, 150, 6)):
        s.disc(x, y, r, 0, line=2.4)
    s.add(spline([(a + 90, b + 350) for a, b in star(0, 0, 24, 11)], True, 3), 4)
    for k in (-1, 1):
        s.disc(90 + k * 5, 348, 2.4)
    return s


def monsters():
    s = Scene("SILLY MONSTERS", 2)
    for y in range(0, 300, 46):
        for x in range(0, 460, 46):
            s.disc(x + (y // 46 % 2) * 23, y, 7, 0)
    ground(s, 318, 5, 5, 0, 60)

    def feet(x, w, t):
        for k in (-1, 1):
            s.add(ellipse(x + k * w, 348, 24, 13), t)
            for d in (-12, 0, 12):
                s.disc(x + k * w + d, 355, 4.4, 0, line=2)

    # a furry one
    fur = []
    for i in range(56):
        a = 2 * math.pi * i / 56
        r = 1.0 if i % 2 else 1.13
        fur.append((92 + 72 * r * math.cos(a), 236 + 100 * r * math.sin(a)))
    feet(92, 32, 3)
    s.add(fur, 3)
    for k in (-1, 1):
        s.add(spline([(92 + k * 34, 148), (92 + k * 44, 108), (92 + k * 66, 92), (92 + k * 62, 130), (92 + k * 50, 158)]), 0)
    eye(s, 92, 190, 33, (3, 3), 4)
    m = s.add(spline([(40, 244), (92, 256), (144, 244), (132, 286), (92, 300), (52, 286)]), 8)
    s.disc(92, 298, 26, 3, 16, inside=m)
    for x in (58, 78, 106, 126):
        s.add([(x - 8, 246), (x + 8, 246), (x, 264)], 0, 2, m)
    # a tall one with three eyes
    feet(222, 26, 1)
    b = s.add(spline([(222, 62), (262, 76), (278, 130), (274, 230), (282, 330), (162, 330), (170, 230), (166, 130), (182, 76)]), 1)
    for y in range(226, 340, 24):
        s.add([(150, y), (294, y), (294, y + 12), (150, y + 12)], 5, 0, b)
    for x, y, d in ((194, 74, -14), (222, 60, 0), (250, 74, 14)):
        s.line([(x, y + 14), (x + d, y - 26)], 5)
        eye(s, x + d, y - 32, 16, (d * .2, 2))
    smile(s, 222, 128, 40, 42)
    for x in (202, 216, 230, 244):
        s.add(box(x - 6, 132, x + 6, 146), 0, 2)
    for k in (-1, 1):
        cheek(s, 222 + k * 42, 118, 10, 4)
    s.line(spline([(278, 180), (300, 190), (306, 160)], False), 14, 8)
    s.line(spline([(278, 180), (300, 190), (306, 160)], False), 8, 1)
    s.line(spline([(168, 190), (150, 216), (160, 238)], False), 14, 8)
    s.line(spline([(168, 190), (150, 216), (160, 238)], False), 8, 1)
    # a round one with horns and an ice cream
    feet(354, 30, 6)
    for k in (-1, 1):
        s.add(spline([(354 + k * 36, 190), (354 + k * 64, 170), (354 + k * 62, 142), (354 + k * 82, 176), (354 + k * 58, 212)]), 0)
    s.add(spline([(354, 176), (408, 200), (424, 262), (404, 322), (354, 338), (304, 322), (284, 262), (300, 200)]), 6)
    for x, y, r in ((312, 286, 9), (326, 308, 6), (396, 292, 10), (404, 262, 6), (380, 314, 6)):
        s.disc(x, y, r, 2)
    for k in (-1, 1):
        eye(s, 354 + k * 24, 222, 20, (-5, 1))
    s.line(spline([(326, 262), (354, 280), (382, 262)], False), 5, 8)
    s.add([(338, 268), (350, 272), (344, 286)], 0, 2)
    s.add([(296, 168), (322, 168), (308, 212)], 2)
    for x, y, t in ((300, 156, 0), (318, 156, 4), (309, 140, 1)):
        s.disc(x, y, 13, t, line=2.8)
    s.disc(309, 124, 5, 7, line=2)
    s.line(spline([(296, 240), (290, 222), (304, 206)], False), 15, 8)
    s.line(spline([(296, 240), (290, 222), (304, 206)], False), 9, 6)
    for x, y, t in ((36, 50, 7), (396, 52, 4), (130, 40, 4), (370, 108, 0)):
        s.add(star(x, y, 18, 8), t, 2.8)
    return s


def train():
    s = Scene("ANIMAL TRAIN", 1)
    sun(s, 388, 52, 26)
    for x, h, w in ((70, 120, 110), (210, 96, 130), (350, 126, 120)):
        s.add(spline([(x - w, 260), (x - w * .4, h + 50), (x, h), (x + w * .4, h + 50), (x + w, 260)]), 4)
        s.add(spline([(x - w * .22, h + 30), (x, h), (x + w * .22, h + 30), (x + 10, h + 24), (x, h + 38), (x - 12, h + 24)]), 0)
    ground(s, 232, 7, 2, 0, 50)
    for x, y, k in ((24, 262, 1), (196, 250, .8), (414, 262, 1)):
        s.add(box(x - 5, y - 20, x + 5, y + 6), 6)
        for j in range(3):
            s.add([(x - 27 * k + j * 5, y - 14 - j * 22), (x + 27 * k - j * 5, y - 14 - j * 22), (x, y - 52 * k - j * 22)], 6, 2.8)
    ground(s, 330, 0, 3)
    for x in range(-6, 440, 34):
        s.add(box(x, 342, x + 18, 354), 7, 2)
    for y in (340, 356):
        s.line([(-5, y), (440, y)], 5)
    # engine
    for x, y, r in ((340, 122, 14), (316, 98, 19), (278, 78, 23), (232, 66, 18)):
        s.disc(x, y, r, 0, line=3.2)
    s.add([(396, 318), (430, 340), (388, 340)], 6)
    s.add(box(254, 190, 312, 312), 5)
    s.add(box(244, 176, 320, 192), 7)
    s.add(box(266, 204, 300, 246), 0)
    s.add(spline([(312, 226), (388, 226), (404, 262), (388, 300), (312, 300)], True, 5), 2)
    for x in (330, 352):
        s.line([(x, 226), (x, 300)], 3)
    s.add(box(250, 296, 400, 314), 7)
    s.add([(338, 228), (332, 160), (366, 160), (360, 228)], 6)
    s.add(box(326, 146, 372, 162), 7)
    s.disc(312 + 8, 218, 11, 0, line=3)
    for k in (-1, 1):
        s.disc(380 + k * 9, 254, 6, 0, line=2.4)
        s.disc(381 + k * 9, 255, 2.6)
    s.line(spline([(366, 272), (380, 284), (394, 272)], False), 3.4)
    # the driver, a lion
    for i in range(12):
        a = math.radians(i * 30)
        s.disc(283 + 15 * math.cos(a), 226 + 15 * math.sin(a), 7, 5, line=2)
    s.disc(283, 226, 15, 1, line=2)
    for k in (-1, 1):
        s.disc(283 + k * 6, 223, 2.4)
    s.disc(283, 230, 3)
    for x, r in ((274, 23), (332, 19), (378, 19)):
        s.disc(x, 340 - r, r, 1, line=5)
        for i in range(4):
            a = math.radians(45 * i)
            s.line([(x - r * math.cos(a), 340 - r - r * math.sin(a)), (x + r * math.cos(a), 340 - r + r * math.sin(a))], 2.4)
        s.disc(x, 340 - r, 5)
    s.line([(274, 322), (378, 322)], 6)
    # two wagons
    for x, t in ((62, 2), (178, 6)):
        s.line([(x + 46, 308), (x + 74, 308)], 7)
    # elephant
    for k in (-1, 1):
        s.add(ellipse(62 + k * 34, 206, 24, 30), 4)
        s.add(ellipse(62 + k * 34, 208, 14, 20), 1, 2)
    s.add(spline([(62, 170), (92, 190), (92, 226), (72, 250), (52, 250), (32, 226), (32, 190)]), 4)
    s.add(spline([(52, 226), (72, 226), (74, 262), (92, 266), (98, 254), (104, 268), (88, 282), (62, 276)]), 4)
    for k in (-1, 1):
        s.disc(62 + k * 14, 208, 4.4)
        s.disc(62 + k * 14 - 1, 206, 1.6, 0)
    # giraffe
    s.add(spline([(164, 280), (168, 210), (162, 168), (194, 168), (196, 210), (200, 280)]), 0)
    for x, y, r in ((176, 196, 6), (188, 214, 6), (174, 228, 7), (190, 242, 6)):
        s.disc(x, y, r, 5)
    for k in (-1, 1):
        s.line([(180 + k * 9, 142), (180 + k * 11, 122)], 4)
        s.disc(180 + k * 11, 120, 5, 6)
        s.add(ellipse(180 + k * 30, 150, 12, 6, k * -15), 0, 2.8)
    s.add(spline([(180, 134), (202, 144), (200, 168), (192, 190), (168, 190), (160, 168), (158, 144)]), 0)
    s.add(spline([(180, 168), (198, 174), (192, 192), (168, 192), (162, 174)]), 3, 2.4)
    for k in (-1, 1):
        s.disc(180 + k * 11, 156, 4)
        s.disc(180 + k * 5, 176, 1.8)
    s.line(spline([(172, 183), (180, 187), (188, 183)], False), 2.4)
    for x, t in ((62, 1), (178, 5)):
        w = s.add([(x - 52, 260), (x + 52, 260), (x + 44, 316), (x - 44, 316)], t)
        s.add(box(x - 56, 254, x + 56, 266), 7)
        for k in (-26, 0, 26):
            s.add(star(x + k, 290, 11, 5), 0 if t > 3 else 6, 2)
        for k in (-1, 1):
            s.disc(x + k * 26, 324, 16, 1, line=5)
            s.disc(x + k * 26, 324, 5)
    return s


def digger():
    s = Scene("BUSY DIGGER", 1)
    cloud(s, 90, 50, 1)
    cloud(s, 230, 34, .7)
    # a crane and a house going up
    for i in range(3):
        for j in range(3):
            s.add(box(20 + i * 34, 120 + j * 36, 54 + i * 34, 156 + j * 36), 0 if (i + j) % 2 else 3)
            s.add(box(29 + i * 34, 128 + j * 36, 45 + i * 34, 146 + j * 36), 7, 2)
    s.add([(12, 122), (71, 84), (130, 122)], 5)
    s.add(box(378, 30, 392, 250), 2)
    for y in range(30, 250, 20):
        s.line([(378, y), (392, y + 20)], 2.4)
    s.add(box(250, 24, 426, 38), 2)
    for x in range(250, 420, 20):
        s.line([(x, 38), (x + 10, 24), (x + 20, 38)], 2.4)
    s.line([(268, 38), (268, 78)], 2.6)
    s.add(box(250, 78, 286, 96), 5)
    ground(s, 238, 6, 3, 20, 46)
    ground(s, 310, 4, 5, 80, 50)
    rnd = random.Random(7)
    for _ in range(40):
        s.disc(rnd.uniform(0, 430), rnd.uniform(322, 376), rnd.choice((2, 3, 4)), rnd.choice((2, 8)))
    # dirt
    s.add(spline([(-20, 330), (10, 284), (44, 256), (78, 284), (112, 330)]), 6)
    for x, y in ((36, 282), (60, 300), (24, 306), (78, 314)):
        s.disc(x, y, 5, 3)
    # arm
    for pts, w in (([(252, 220), (206, 124), (160, 116)], 24), ([(160, 116), (118, 204)], 20)):
        s.line(pts, w + 7, 8)
        s.line(pts, w, 1)
    s.line([(232, 214), (196, 140)], 9, 8)
    s.line([(232, 214), (196, 140)], 4, 4)
    for x, y in ((160, 116), (206, 124), (118, 204)):
        s.disc(x, y, 8, 5, line=3)
    s.add(spline([(96, 196), (140, 206), (146, 236), (122, 262), (82, 250), (76, 222)], True, 6), 4)
    for x, y in ((80, 244), (94, 254), (110, 260)):
        s.add([(x - 6, y - 4), (x + 8, y), (x - 6, y + 16)], 0, 2.6)
    s.add(spline([(90, 200), (104, 176), (124, 184), (142, 206)]), 6)
    # body
    s.add(spline([(214, 246), (214, 212), (262, 206), (380, 206), (398, 222), (398, 256), (214, 256)], True, 5), 1)
    s.add(spline([(330, 206), (334, 176), (382, 180), (394, 212)], True, 5), 5)
    for x in (346, 358, 370):
        s.line([(x, 186), (x, 202)], 3, 0)
    s.add([(240, 210), (252, 128), (330, 128), (330, 210)], 1)
    s.add([(254, 200), (264, 140), (318, 140), (318, 200)], 0)
    s.add(box(244, 118, 338, 130), 6)
    # a bear at the wheel
    for k in (-1, 1):
        s.disc(292 + k * 16, 158, 7, 4, line=2.6)
    s.disc(292, 174, 21, 4, 20, line=3)
    s.disc(292, 182, 10, 0, 8, line=2.2)
    s.disc(292, 178, 3.4)
    s.line(spline([(286, 184), (292, 188), (298, 184)], False), 2)
    for k in (-1, 1):
        s.disc(292 + k * 8, 170, 2.8)
    s.add(spline([(268, 164), (274, 144), (292, 138), (310, 144), (316, 164)], True, 6), 0)
    s.line([(266, 164), (320, 164)], 5)
    s.line([(360, 180), (360, 150)], 6)
    for x, y, r in ((364, 140, 8), (376, 124, 11), (394, 108, 13)):
        s.disc(x, y, r, 2, line=2.8)
    s.add(star(232, 232, 11, 5), 0, 2.4)
    s.line([(262, 232), (380, 232)], 4, 5)
    # track
    s.add(spline([(206, 290), (222, 262), (390, 262), (406, 290), (390, 320), (222, 320)], True, 8), 7)
    s.add(spline([(222, 290), (232, 274), (380, 274), (392, 290), (380, 308), (232, 308)], True, 8), 2, 2.8)
    for x in (240, 274, 307, 340, 373):
        s.disc(x, 291, 12, 5, line=3)
        s.disc(x, 291, 4, 0)
    for x in (156, 186):
        s.add([(x - 16, 352), (x + 16, 352), (x + 4, 304), (x - 4, 304)], 1)
        s.add([(x - 11, 336), (x + 11, 336), (x + 8, 322), (x - 8, 322)], 7, 2)
        s.add(box(x - 20, 350, x + 20, 358), 7)
    return s


def submarine():
    s = Scene("SUBMARINE", 4)
    for i, t in enumerate((2, 3)):
        s.add(box(-9, -9 + i * 60, 446, 51 + i * 60), t, 0)
    s.add([(-9, -9), (446, -9)] + [(x, 30 + 7 * math.sin(x / 15)) for x in range(446, -12, -4)], 0)
    for x in (70, 330):
        s.add(spline([(x - 90, 400), (x - 50, 320), (x - 10, 330), (x + 20, 290), (x + 60, 340), (x + 100, 400)]), 6)
    ground(s, 348, 5, 1, 0, 30)
    # a whale below
    # periscope and tower
    s.line([(206, 116), (206, 62), (180, 62)], 17, 8)
    s.line([(206, 116), (206, 62), (184, 62)], 10, 1)
    s.add(ellipse(176, 62, 7, 12), 0)
    s.add(spline([(176, 140), (186, 100), (262, 100), (280, 140)], True, 5), 1)
    s.add(star(232, 124, 14, 6), 6, 2.6)
    s.add(spline([(330, 166), (388, 126), (396, 168), (386, 232), (330, 220)], True, 5), 5)
    for a in (-1, 1):
        s.add(ellipse(408, 190 + a * 27, 8, 27), 2)
    s.disc(406, 190, 9, 6, line=3)
    hull = s.add(spline([(54, 194), (88, 146), (170, 130), (280, 132), (352, 156), (392, 190), (352, 228), (280, 252), (170, 254),
                         (88, 240)]), 1)
    s.add([(30, 222), (420, 222), (420, 280), (30, 280)], 5, inside=hull)
    for x in range(96, 370, 24):
        s.disc(x, 232, 3, 0)
    crew = ((118, "cat"), (200, "frog"), (282, "bunny"))
    for x, who in crew:
        s.disc(x, 188, 36, 5, line=4)
        g = s.disc(x, 188, 28, 0, line=3.4)
        for i in range(8):
            a = math.radians(45 * i + 22)
            s.disc(x + 32 * math.cos(a), 188 + 32 * math.sin(a), 2)
        if who == "cat":
            for k in (-1, 1):
                s.add([(x + k * 18, 196), (x + k * 18, 164), (x + k * 3, 180)], 6, 2.6, g)
            s.disc(x, 196, 20, 6, 17, line=2.6, inside=g)
            for k in (-1, 1):
                s.disc(x + k * 8, 192, 5, 0)
                s.disc(x + k * 8, 192, 2.6)
                s.line([(x + k * 9, 201), (x + k * 20, 199 + k)], 1.6, 0)
            s.add([(x - 4, 198), (x + 4, 198), (x, 203)], 0, 0)
        elif who == "frog":
            s.disc(x, 200, 22, 3, 16, line=2.6, inside=g)
            for k in (-1, 1):
                eye(s, x + k * 11, 182, 8, ring=2.6)
            s.line(spline([(x - 14, 201), (x, 209), (x + 14, 201)], False), 2.8)
        else:
            for k in (-1, 1):
                s.add(ellipse(x + k * 9, 174, 5, 16, k * 8), 0, 2.6, g)
            s.disc(x, 198, 18, 0, 16, line=2.6, inside=g)
            for k in (-1, 1):
                s.disc(x + k * 7, 194, 2.8)
                cheek(s, x + k * 12, 202, 4)
            s.disc(x, 200, 2.6)
            s.add(box(x - 3, 204, x + 3, 211), 0, 1.6)
    s.disc(66, 196, 12, 0, line=3)
    s.add([(-9, 168), (54, 190), (54, 204), (-9, 246)], 0, 0)
    for x, y, r in ((398, 150, 7), (414, 128, 9), (404, 100, 11), (420, 74, 8), (150, 84, 6), (150, 66, 4)):
        s.disc(x, y, r, 1, line=2.4)
    # the whale
    s.add(spline([(290, 308), (330, 282), (380, 282), (408, 306), (400, 336), (352, 348), (306, 336), (274, 318), (252, 322), (246, 300), (262, 306),
                  (270, 288), (284, 296)]), 6)
    s.add(spline([(316, 332), (350, 322), (400, 326), (392, 340), (352, 347)]), 0, 2.6)
    s.disc(378, 306, 4, 0)
    s.disc(379, 306, 2)
    s.line(spline([(384, 320), (396, 318), (402, 312)], False), 2.4, 0)
    # a crab
    for k in (-1, 1):
        for d in (0, 1, 2):
            s.line([(116 + k * 20, 336 + d * 4), (116 + k * (38 - d * 3), 336 + d * 9)], 3.2)
        s.line(spline([(116 + k * 22, 326), (116 + k * 40, 318), (116 + k * 42, 304)], False), 4)
        s.add([(116 + k * 42 - 10, 290), (116 + k * 42, 300), (116 + k * 42 + 10, 290), (116 + k * 42 + 9, 308), (116 + k * 42 - 9, 308)], 2, 2.8)
        s.line([(116 + k * 8, 322), (116 + k * 9, 308)], 3)
    s.disc(116, 332, 27, 2, 17, line=3.2)
    for k in (-1, 1):
        eye(s, 116 + k * 9, 306, 7, ring=2.4)
    s.line(spline([(106, 334), (116, 341), (126, 334)], False), 2.6)
    for x, h in ((20, 90), (222, 50), (240, 74), (424, 60)):
        s.line(spline([(x, 372), (x - 7, 372 - h * .33), (x + 7, 372 - h * .66), (x, 372 - h)], False), 8, 7)
    return s


def birthday():
    s = Scene("BIG BIRTHDAY", 2)
    for x in range(-10, 460, 54):
        s.add(box(x, -9, x + 26, 400), 1, 0)
    s.add(box(-9, 308, 446, 400), 5)
    s.add([(-9, 308), (446, 308), (446, 326)] + [(x, 326 + 12 * abs(math.sin(x / 18))) for x in range(446, -12, -3)], 0)
    for x, y, t in ((38, 74, 6), (78, 44, 0), (394, 78, 6), (356, 42, 0)):
        s.line(spline([(x, y + 30), (x + (216 - x) * .06, y + 90), (x - (216 - x) * .02, y + 160)], False), 2)
        s.disc(x, y, 25, t, 31, line=3.2)
        s.disc(x - 8, y - 12, 5, 0 if t else 2, 8)
    # the cake
    s.disc(216, 322, 138, 0, 15, line=3.4)
    for x0, x1, y0, y1, t in ((98, 334, 240, 318, 4), (132, 300, 168, 242, 0), (166, 266, 108, 170, 3)):
        layer = s.add(box(x0, y0, x1, y1), t)
        n = (x1 - x0) // 24
        w = (x1 - x0) / n
        pts = [(x0, y0 - 4), (x1, y0 - 4)]
        for i in range(n, 0, -1):
            xa = x0 + w * i
            deep = (22, 34, 27)[i % 3]
            pts += [(xa, y0 + 10), (xa - w * .25, y0 + deep), (xa - w * .6, y0 + deep), (xa - w * .85, y0 + 10)]
        s.add(pts, 0 if t else 6, 3)
        for i in range(int((x1 - x0) / 30)):
            s.disc(x0 + 17 + i * 30, y1 - 15, 6, 7 if t else 4, line=2)
    for i, x in enumerate((180, 204, 228, 252)):
        s.add(box(x - 5, 66, x + 5, 106), 0)
        for y in (76, 90):
            s.line([(x - 5, y + 5), (x + 5, y - 3)], 3, 5)
        s.add(spline([(x, 34), (x + 8, 50), (x + 5, 61), (x - 5, 61), (x - 8, 50)]), 0, 2.8)
        s.disc(x, 56, 2.6, 4)
    # guests: a fox and a panda in party hats
    for x, who in ((54, "fox"), (378, "panda")):
        t = 4 if who == "fox" else 0
        s.add(spline([(x - 44, 400), (x - 40, 330), (x, 304), (x + 40, 330), (x + 44, 400)]), t if who == "fox" else 8)
        if who == "fox":
            for k in (-1, 1):
                s.add([(x + k * 40, 262), (x + k * 42, 196), (x + k * 6, 230)], 4)
                s.add([(x + k * 34, 236), (x + k * 35, 212), (x + k * 18, 228)], 8, 0)
            s.add(spline([(x, 222), (x + 44, 246), (x + 42, 280), (x, 320), (x - 42, 280), (x - 44, 246)]), 4)
            for k in (-1, 1):
                s.add(spline([(x, 290), (x + k * 24, 266), (x + k * 43, 270), (x + k * 24, 302), (x, 319)]), 0, 2.4)
        else:
            for k in (-1, 1):
                s.disc(x + k * 34, 232, 15, 8)
            s.disc(x, 270, 47, 0, 42, line=3.4)
            for k in (-1, 1):
                s.add(ellipse(x + k * 19, 264, 11, 15, k * 25), 8, 0)
        for k in (-1, 1):
            s.disc(x + k * 18, 262, 7, 0)
            s.disc(x + k * 18 + (4 if x < 200 else -4) * .5, 262, 4)
        s.disc(x, 284 if who == "panda" else 308, 6, 8, 4.5)
        if who == "panda":
            smile(s, x, 292, 13, 9, False)
        s.add([(x - 21, 230), (x + 21, 230), (x, 176)], 1)
        s.add([(x - 14, 212), (x + 14, 212), (x + 8, 198), (x - 8, 198)], 6, 2)
        s.disc(x, 174, 8, 0, line=2.8)
    rnd = random.Random(12)
    for _ in range(46):
        x, y = rnd.uniform(6, 426), rnd.uniform(6, 230)
        if abs(x - 216) > 100 or y < 30:
            s.add(turned(box(x - 4, y - 2, x + 4, y + 2), x, y, rnd.uniform(0, 180)), rnd.choice((0, 5, 8)), 1.2)
    return s


def ghosts():
    s = Scene("SPOOKY HOUSE", 7)
    sky_stars(s, 9, 34, 200, 0)
    s.disc(344, 84, 54, 0, line=0)
    for x, y, r in ((326, 66, 9), (362, 98, 13), (350, 58, 5)):
        s.disc(x, y, r, 1)
    ground(s, 278, 9, 5, 0, 60)
    # the house
    t = lambda x, y: (x + (300 - y) * .06, y)
    for pts, tone in (([(150, 300), (150, 170), (286, 170), (286, 300)], 3), ([(188, 176), (188, 88), (248, 88), (248, 176)], 3)):
        s.add([t(*q) for q in pts], tone)
    s.add([t(132, 174), t(304, 174), t(272, 136), t(164, 136)], 8)
    s.add([t(172, 92), t(264, 92), t(218, 22)], 8)
    s.line([t(132, 174), t(304, 174)], 3, 1)
    s.line([t(172, 92), t(218, 22), t(264, 92), t(172, 92)], 2.4, 1)
    for x, y, w, h in ((218, 112, 12, 17), (172, 200, 13, 18), (264, 200, 13, 18)):
        x, y = t(x, y)
        s.add(spline([(x - w, y + h), (x - w, y - h * .4), (x, y - h), (x + w, y - h * .4), (x + w, y + h)], True, 5), 0)
        s.line([(x, y - h), (x, y + h)], 2.6)
        s.line([(x - w, y), (x + w, y)], 2.6)
    x, y = t(218, 262)
    s.add(spline([(x - 21, 304), (x - 21, y - 18), (x, y - 40), (x + 21, y - 18), (x + 21, 304)], True, 6), 8)
    s.disc(x + 11, 272, 3.4, 0)
    for k in (-1, 1):
        s.disc(x + k * 7, 248, 4, 0)
    # a bare tree
    for pts, w in (([(392, 310), (384, 240), (396, 190), (388, 150)], 17), ([(390, 216), (356, 190), (350, 164)], 8),
                   ([(392, 200), (424, 170), (426, 140)], 8), ([(390, 160), (376, 138)], 5), ([(390, 158), (408, 132)], 5)):
        s.line(spline(pts, False), w, 8)
    ground(s, 304, 6, 6, 50, 44)
    s.add(spline([(222, 306), (200, 330), (230, 352), (180, 400), (300, 400), (290, 350), (252, 328), (256, 306)], True, 6), 2)
    # ghosts
    for gx, gy, k, hat in ((84, 196, 1.15, 0), (330, 226, .85, 1), (60, 84, .7, 0)):
        g = lambda q: [(gx + a * k, gy + b * k) for a, b in q]
        s.add(spline(g([(0, -62), (32, -50), (44, -14), (46, 40), (34, 62), (22, 46), (8, 64), (-8, 48), (-22, 64), (-34, 46), (-46, 58), (-44, -14), (-32, -50)])), 0)
        for d in (-1, 1):
            s.add(spline(g([(d * 40, -2), (d * 66, -20), (d * 70, -2), (d * 46, 22)])), 0)
            s.disc(gx + d * 14 * k, gy - 18 * k, 7 * k, 8, 9 * k)
            s.disc(gx + d * 14 * k - 2 * k, gy - 22 * k, 2.4 * k, 0)
            cheek(s, gx + d * 27 * k, gy - 3 * k, 7 * k, 2)
        smile(s, gx, gy - 2 * k, 13 * k, 13 * k)
        if hat:
            s.add(spline(g([(-50, -48), (0, -40), (50, -48), (30, -60), (-30, -60)])), 8, 3, ink=0)
            s.add(g([(-27, -56), (27, -56), (16, -112), (4, -120)]), 8, 3, ink=0)
            s.add(g([(-26, -56), (26, -56), (24, -68), (-22, -68)]), 3, 2, ink=0)
    # pumpkins
    for x, y, r in ((68, 340, 36), (140, 354, 24), (356, 342, 38)):
        s.add(spline([(x - 4, y - r * .7), (x - 6, y - r * 1.1), (x + 6, y - r * 1.2), (x + 6, y - r * .7)]), 5, 2.8)
        for d in (-.55, .55, 0):
            s.add(ellipse(x + d * r, y, r * .62, r * .8), 2)
        for d in (-1, 1):
            s.add([(x + d * r * .5, y - r * .38), (x + d * r * .78, y - r * .02), (x + d * r * .2, y - r * .02)], 8, 0)
        m = s.add(spline([(x - r * .8, y + r * .14), (x, y + r * .3), (x + r * .8, y + r * .14), (x, y + r * .68)]), 8, 1)
        s.add(box(x - r * .16, y + r * .2, x + r * .12, y + r * .42), 2, 0, m)
    for x, y, k in ((282, 44, 1), (148, 62, .8), (130, 128, .6)):
        s.add([(x + a * k, y + b * k) for a, b in ((0, 0), (5, -7), (8, 0), (22, -10), (34, 0), (26, 2), (20, 10), (12, 6), (6, 14),
                                                  (0, 6), (-6, 14), (-12, 6), (-20, 10), (-26, 2), (-34, 0), (-22, -10), (-8, 0), (-5, -7))], 8, 1.6, ink=0 if x < 200 else 8)
    return s


def snow():
    s = Scene("SNOW DAY", 3)
    s.disc(64, 60, 28, 0, line=0)
    for x, h, w in ((60, 140, 150), (250, 110, 150), (410, 150, 120)):
        s.add(spline([(x - w, 300), (x - w * .4, h + 60), (x, h), (x + w * .4, h + 60), (x + w, 300)]), 5)
        s.add(spline([(x - w * .25, h + 34), (x, h), (x + w * .25, h + 34), (x + 12, h + 26), (x, h + 46), (x - 14, h + 28)]), 0)
    ground(s, 240, 9, 1, 60, 54)
    for x, y, k in ((34, 262, 1.1), (396, 256, 1.2), (300, 240, .8)):
        s.add(box(x - 5, y - 16, x + 5, y + 8), 7)
        for j in range(3):
            s.add([(x - 32 * k + j * 6, y - 10 - j * 24), (x + 32 * k - j * 6, y - 10 - j * 24), (x, y - 54 * k - j * 24)], 6, 2.8)
            s.add([(x - 12 * k + j * 2, y - 34 * k - j * 24), (x, y - 54 * k - j * 24), (x + 12 * k - j * 2, y - 34 * k - j * 24),
                   (x, y - 28 * k - j * 24)], 0, 2)
    ground(s, 292, 6, 0, 20, 50)
    # the snowman
    for a, b, c in (((262, 214), (316, 176), ((316, 176), (326, 158))), ((168, 214), (116, 190), ((116, 190), (100, 196)))):
        s.line([a, b], 6)
        s.line([c[0], c[1]], 4)
        s.line([b, (b[0] + (12 if b[0] > 200 else -6), b[1] + (4 if b[0] > 200 else -18))], 4)
    s.disc(216, 308, 66, 0, 56, line=3.6)
    s.disc(216, 226, 50, 0, 46, line=3.6)
    s.disc(216, 150, 40, 0, 38, line=3.6)
    for y in (218, 240, 290, 314):
        s.disc(216, y, 5)
    s.add(spline([(176, 176), (216, 194), (256, 176), (260, 194), (216, 212), (174, 194)]), 6)
    s.add([(240, 192), (262, 188), (276, 250), (250, 254)], 6)
    for y in (242, 250):
        s.line([(248, y), (274, y - 3)], 2, 0)
    for k in (-1, 1):
        s.disc(216 + k * 14, 142, 5)
        s.disc(216 + k * 14 - 1.5, 140, 1.8, 0)
        cheek(s, 216 + k * 25, 158, 7, 2)
    s.add([(214, 150), (214, 162), (256, 160)], 5, 2.8)
    for i in range(5):
        a = math.radians(40 + i * 25)
        s.disc(216 + 22 * math.cos(a), 152 + 22 * math.sin(a), 2.8)
    s.add(ellipse(212, 116, 46, 10, -6), 8)
    s.add(turned(box(184, 62, 240, 114), 212, 116, -6), 8)
    s.add(turned(box(183, 96, 241, 108), 212, 116, -6), 1, 2)
    flower(s, 236, 98, 10)
    # penguins
    for x, y, k in ((92, 318, 1), (338, 312, 1.1), (388, 330, .8)):
        g = lambda q: [(x + a * k, y + b * k) for a, b in q]
        for d in (-1, 1):
            s.add(ellipse(x + d * 12 * k, y + 44 * k, 13 * k, 6 * k), 4, 2.4)
            s.add(spline(g([(d * 28, -14), (d * 50, 2 if k != 1 else -34), (d * 42, 14 if k != 1 else -36), (d * 28, 16)])), 8)
        s.add(spline(g([(0, -56), (24, -44), (32, 0), (26, 38), (0, 46), (-26, 38), (-32, 0), (-24, -44)])), 8)
        s.add(spline(g([(0, -22), (16, -34), (20, 4), (16, 32), (0, 40), (-16, 32), (-20, 4), (-16, -34)])), 0, 0)
        for d in (-1, 1):
            s.disc(x + d * 8 * k, y - 28 * k, 4 * k)
            s.disc(x + d * 8 * k - 1, y - 30 * k, 1.5 * k, 0)
        s.add(g([(-7, -20), (7, -20), (0, -11)]), 4, 2)
        s.add(spline(g([(-27, -42), (-18, -62), (0, -70), (18, -62), (27, -42), (0, -48)])), 2, 2.8)
        s.disc(x, y - 72 * k, 7 * k, 0, line=2.4)
    rnd = random.Random(6)
    for _ in range(70):
        s.disc(rnd.uniform(4, 428), rnd.uniform(4, 290), rnd.choice((2.2, 3, 4)), 0, line=1.4, ink=6)
    return s


def racecars():
    s = Scene("BIG RACE", 1)
    cloud(s, 70, 40, .8)
    s.add(box(-9, 92, 446, 176), 4)
    rnd = random.Random(14)
    for row in range(3):
        for i in range(18):
            x, y = i * 26 + row % 2 * 13, 108 + row * 24
            s.disc(x, y, 10, rnd.choice((0, 1, 2, 7)), line=2)
    s.add(box(-9, 172, 446, 186), 0)
    ground(s, 190, 0, 2)
    track = s.add([(-9, 206), (446, 206), (446, 400), (-9, 400)], 5)
    for x in range(-20, 460, 64):
        s.add(box(x, 282, x + 34, 290), 0, 0)
    for i in range(20):
        s.add(box(i * 24 - 9, 200, i * 24 + 15, 211), 0 if i % 2 else 8, 2)
    # the banner
    for x in (34, 398):
        s.add(box(x - 6, 30, x + 6, 206), 1)
    s.add(box(28, 26, 404, 76), 8)
    for i in range(18):
        for j in range(2):
            if (i + j) % 2:
                s.add(box(36 + i * 20, 32 + j * 19, 56 + i * 20, 51 + j * 19), 0, 0)

    def car(x, y, k, tone, who, number):
        g = lambda q: [(x + a * k, y + b * k) for a, b in q]
        s.add(g([(-112, -52), (-84, -52), (-80, -4), (-100, -4)]), 7)
        s.add(g([(-118, -60), (-70, -60), (-70, -49), (-118, -49)]), tone)
        # driver
        if who == "bunny":
            for d in (-6, 8):
                s.add(ellipse(x + d * k - 10 * k, y - 68 * k, 6 * k, 21 * k, -24), 0, 2.8)
        else:
            for d in (-1, 1):
                s.disc(x + d * 15 * k, y - 50 * k, 7 * k, 4, line=2.8)
        s.disc(x, y - 34 * k, 21 * k, 0 if who == "bunny" else 4, line=3)
        s.add(spline(g([(-20, -40), (22, -42), (22, -30), (-20, -28)]), True, 4), 7, 2.4)
        for d in (2, 15):
            s.disc(x + d * k, y - 36 * k, 5 * k, 0)
            s.disc(x + d * k + 1, y - 36 * k, 2.2 * k)
        s.line(spline(g([(4, -22), (12, -19), (18, -24)]), False), 2.4)
        s.add(spline(g([(-108, 8), (-96, -18), (-28, -22), (-14, -14), (24, -14), (40, -22), (92, -8), (124, 10), (120, 22), (-104, 22)]), True, 7), tone)
        s.line(g([(-100, 10), (116, 12)]), 3, 0 if tone > 3 else 6)
        s.disc(x - 46 * k, y - 1, 15 * k, 0, line=2.8)
        if number == 1:
            s.line(g([(-50, -4), (-45, -9), (-45, 8)]), 4)
        else:
            s.line(spline(g([(-52, -5), (-46, -10), (-40, -5), (-52, 7)]), False) + g([(-39, 7)]), 3.6)
        for wx in (-72, 72):
            s.disc(x + wx * k, y + 18 * k, 27 * k, 8, line=3)
            s.disc(x + wx * k, y + 18 * k, 14 * k, 1, line=3)
            for i in range(5):
                a = math.radians(72 * i)
                s.line([(x + wx * k, y + 18 * k), (x + wx * k + 13 * k * math.cos(a), y + 18 * k + 13 * k * math.sin(a))], 2.6)
        for d, l in ((-14, 46), (0, 66), (14, 38)):
            s.line(g([(-122, d), (-122 - l, d)]), 3.4, 0)

    car(276, 240, .8, 2, "bear", 2)
    car(190, 328, 1.05, 6, "bunny", 1)
    for x, y, r in ((40, 362, 15), (18, 346, 12), (60, 372, 11)):
        s.disc(x, y, r, 1, line=2.6)
    return s


PICTURES = [rocket, dinosaurs, monsters, truck, unicorn, pirates, robots, octopus, dragon, digger, birthday, racecars, submarine, ghosts,
            train, snow]


def encode(tones):
    """Rows of stretches. A stretch is tone * 16 + length, 1 to 14; 0 there means the length is in the next byte, 15 that
    it is 255 more than in the next byte. A row that is the one above again is the single byte 0xFF."""
    data, above = bytearray(), None
    for row in tones:
        if above is not None and np.array_equal(row, above):
            data.append(0xFF)
            continue
        above = row
        cuts = np.flatnonzero(np.diff(row)) + 1
        for a, b in zip([0, *cuts], [*cuts, len(row)]):
            n, tone = int(b - a), int(row[a])
            if n < 15:
                data.append(tone << 4 | n)
            elif n < 256:
                data.extend([tone << 4, n])
            else:
                data.extend([tone << 4 | 15, n - 255])
    return bytes(data)


def dots(tones):
    """What the app makes of it, for a look."""
    grid = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])
    h, w = tones.shape
    want = np.tile(grid, (h // 4 + 1, w // 4 + 1))[:h, :w]
    return np.where(tones * 2 > want, 0, 255).astype(np.uint8)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview")
    ap.add_argument("--only", type=int, nargs="*")
    args = ap.parse_args()
    out = ["#pragma once", "", "// Made by tools/make_jigsaw.py. Do not edit by hand.", "", "#include <cstdint>", "", "namespace scenes {", "",
           f"constexpr int kWide = {WIDE};", f"constexpr int kHigh = {HIGH};", "",
           "struct Scene {", "  const char* name;", "  const uint8_t* data;", "  uint32_t bytes;", "};", ""]
    table, total, sheets = [], 0, []
    chosen = [PICTURES[i] for i in args.only] if args.only else PICTURES
    for make in chosen:
        scene = make()
        tones = scene.tones()
        data = encode(tones)
        total += len(data)
        key = "".join(w.title() for w in scene.name.split())
        rows = "\n".join("    " + ", ".join(str(v) for v in data[i:i + 32]) + "," for i in range(0, len(data), 32))
        out += [f"inline constexpr uint8_t k{key}[] = {{", rows, "};", ""]
        table.append(f'    {{"{scene.name}", k{key}, sizeof k{key}}},')
        sheets.append(dots(tones))
        print(f"{scene.name:16} {len(data)} bytes")
    if args.preview:
        across = min(4, len(sheets))
        sheet = Image.new("L", ((WIDE + 8) * across, (HIGH + 8) * -(-len(sheets) // across)), 128)
        for i, a in enumerate(sheets):
            sheet.paste(Image.fromarray(a), ((WIDE + 8) * (i % across), (HIGH + 8) * (i // across)))
        sheet.save(args.preview)
    if not args.only:
        out += ["inline constexpr Scene kScenes[] = {", *table, "};", "", "}  // namespace scenes", ""]
        (ROOT / "apps/jigsaw/pictures.h").write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(f"{total} bytes in all")


if __name__ == "__main__":
    main()
