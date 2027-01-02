#!/usr/bin/env python3
"""Plays every app on the desktop runner with its screen traces and with random
input, as a touch reader and as one with buttons only, and reports what a
reader's owner would see go wrong: a fault or a hang, text that is not drawn or
is cut, two texts on top of each other, drawing off the screen or under the
button hints, and a stack with too little room.

    python tools/check_layout.py --runner deck-run --build build [--apps a b]
"""

import argparse
import os
import random
import re
import struct
import subprocess
import sys
import tempfile
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
from run_screens import prepare  # noqa: E402
W, H, HINTS = 480, 800, 40
SLOW = 8000  # thousand instructions between two inputs: a second or two on a reader
SPARE = 512  # bytes of stack that have to stay unused
LINE = {"small": 25, "body": 40, "title": 51}
RECT = re.compile(r"^(\w+) (-?\d+),(-?\d+) (\d+)x(\d+)")
TEXT = re.compile(r'"(.*)" font=(\w+) align=(\w+) lines=(\d+) flags=(\d+)')


def advances():
    """Letter widths from the runner's own table, for finding overlaps."""
    header = next((p for p in SEARCH if p.exists()), None)
    if header is None:
        return None
    body = header.read_text().split("kDeviceAdvance", 1)[1].split("=", 1)[1]
    rows = [list(map(int, re.findall(r"\d+", r))) for r in re.findall(r"\{([\d,\s]+)\}", body)]
    return {f: (rows[i * 2], rows[i * 2 + 1]) for i, f in enumerate(LINE)}


def ink(m, text, font, align, flags, table):
    """The rectangle a one-line text covers, or None when it wraps."""
    x, y, w, h = map(int, m.groups()[1:])
    if flags & 12 or "\\n" in text or not text.strip():
        return None
    row = table[font][flags & 1]
    tw = sum(row[ord(c) - 32] if 32 <= ord(c) < 127 else row[78] for c in text) // 16
    if tw > w:
        return None
    left = x if align == "left" else x + w - tw if align == "right" else x + (w - tw) // 2
    line = LINE[font]
    top = y + (h - line) // 2
    # Letters fill the middle of the line: the rest is space above and below.
    return left, top + line // 4, left + tw, top + line * 3 // 4


def look(screen, buttons, table):
    """Problems on one screen of runner output."""
    bare = any(line.startswith('button_hints "\\n\\n\\n"') for line in screen)
    limit = H - HINTS if buttons and not bare else H
    texts = []
    clip = None
    for line in screen:
        if line.startswith("set_clip none"):
            clip = None
        m = RECT.match(line)
        if not m:
            continue
        word, x, y, w, h = m.group(1), *map(int, m.groups()[1:])
        if word == "set_clip":
            clip = (x, y, w, h)
            continue
        if clip and word == "bitmap":  # cut there on purpose, as a map's tiles are
            right, bottom = min(x + w, clip[0] + clip[2]), min(y + h, clip[1] + clip[3])
            x, y = max(x, clip[0]), max(y, clip[1])
            w, h = max(right - x, 0), max(bottom - y, 0)
        if word in ("fill", "fill_round"):
            texts = [t for t in texts if not (x <= t[0][0] and y <= t[0][1] and x + w >= t[0][2] and y + h >= t[0][3])]
        if (x < -4 or x + w > W + 4 or y < -4) and w < 2 * W:
            yield f"off the screen: {line[:90]}"
        if y + h > limit + 4 and h < H - 60 and not line.endswith(' white'):
            yield f"{'under the hints' if buttons else 'off the bottom'}: {line[:90]}"
        t = TEXT.search(line) if word == "text_box" else None
        if t:
            box = ink(m, t.group(1), t.group(2), t.group(3), int(t.group(5)), table)
            if box:
                for other, name in texts:
                    if min(box[2], other[2]) - max(box[0], other[0]) > 3 and min(box[3], other[3]) - max(box[1], other[1]) > 3:
                        yield f'overlap: "{t.group(1)[:40]}" on "{name[:40]}"'
                texts.append((box, t.group(1)))


def stack_room(elf):
    """Bytes between an app's data, or its heap, and the top of its memory."""
    data = elf.read_bytes()
    at, size, count = struct.unpack_from("<I", data, 32)[0], *struct.unpack_from("<HH", data, 46)
    sections = [struct.unpack_from("<10I", data, at + i * size) for i in range(count)]
    values = {}
    for s in (s for s in sections if s[1] == 2):  # the symbol table
        names = sections[s[6]][4]
        for sym in range(s[4], s[4] + s[5], 16):
            name, value = struct.unpack_from("<II", data, sym)
            end = data.index(0, names + name)
            values[data[names + name:end].decode()] = value
    return values["__stack_size"] if "__stack_size" in values else values["__mem_size"] - values["_end"]


def play(runner, binary, screens, events, buttons, seed, table):
    room = stack_room(binary.with_name("app.elf"))
    with tempfile.TemporaryDirectory() as card:
        env = dict(os.environ, DECK_FS_ROOT=card, DECK_SCREEN=f"{W}x{H}", DECK_RANDOM_SEED=str(seed),
                   DECK_TOUCH="0" if buttons else "1", DECK_STATS="1", DECK_STACK=str(room))
        prepare(screens, card, env)
        try:
            r = subprocess.run([runner, str(binary)], input="\n".join(events) + "\n", capture_output=True, text=True,
                               encoding="utf-8", errors="replace", env=env, timeout=90)
        except subprocess.TimeoutExpired:
            return Counter({"HANG": 1}), 0
    found = Counter()
    for line in r.stderr.splitlines():
        if line.startswith("stack:"):
            used = int(re.search(r"\d+", line).group())
            if used + SPARE > room:
                found[f"stack: {(used + 255) // 256 * 256} of {room} bytes used"] += 1
            continue
        work = re.match(r"work: (\d+)", line)
        if not work:
            found[line] += 1
        elif int(work.group(1)) >= SLOW:
            found[f"slow: {int(work.group(1)) // SLOW * SLOW}+ thousand instructions for one move"] += 1
    screen, count = [], 0
    for line in r.stdout.splitlines():
        if line.startswith(("fault", "panic")):
            found[line] += 1
        screen.append(line)
        if line.startswith("refresh"):
            count += 1
            found.update(set(look(screen, buttons, table)))
            screen = []
        elif line == "clear":
            screen = []
    return found, count


def random_events(rng, count, buttons):
    keys = ["c", "c", "p", "n", "l", "r"]
    out = []
    for _ in range(count):
        if buttons or rng.random() < 0.15:
            out.append("b" if rng.random() < 0.02 else rng.choice(keys))
        else:
            out.append(f"t{rng.randrange(W)},{rng.randrange(H)}")
    return out


def check(job):
    app, args, table = job
    binary = ROOT / args.build / app / "app.bin"
    total, screens = Counter(), 0
    runs = []
    for trace in sorted((ROOT / "apps" / app / "screens").glob("*.in")):
        events = trace.read_text(encoding="utf-8").split()
        runs += [(events, False, 12648430), (events, True, 12648430)]
    for seed in range(1, args.rounds + 1):
        for buttons in (False, True):
            runs.append((random_events(random.Random(seed), args.events, buttons), buttons, seed))
    for events, buttons, seed in runs:
        found, count = play(args.runner, binary, ROOT / "apps" / app / "screens", events, buttons, seed, table)
        screens += count
        for what, n in found.items():
            total[("buttons: " if buttons else "touch: ") + what] += n
    return app, total, screens


def main():
    global SEARCH
    parser = argparse.ArgumentParser()
    parser.add_argument("--runner", required=True)
    parser.add_argument("--crossdeck", default="../CrossDeck")
    parser.add_argument("--build", default="build")
    parser.add_argument("--rounds", type=int, default=3, help="random plays per app and per reader kind")
    parser.add_argument("--events", type=int, default=300)
    parser.add_argument("--show", type=int, default=8, help="problems to print per app")
    parser.add_argument("--apps", nargs="*")
    args = parser.parse_args()
    SEARCH = [Path(args.crossdeck) / "runtime/host/device_fonts.h", ROOT / args.crossdeck / "runtime/host/device_fonts.h"]
    table = advances()
    if table is None:
        raise SystemExit("device_fonts.h not found; pass --crossdeck")
    apps = args.apps or sorted(p.parent.name for p in (ROOT / "apps").glob("*/manifest.json"))
    bad = 0
    with ThreadPoolExecutor(6) as pool:
        for app, total, screens in pool.map(check, [(a, args, table) for a in apps]):
            print(f"{app}: {screens} screens, {len(total)} problems")
            bad += bool(total)
            for what, n in total.most_common(args.show):
                print(f"    {n:5} {what}")
    print(f"layout: {len(apps) - bad} of {len(apps)} apps clean")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
