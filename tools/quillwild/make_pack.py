#!/usr/bin/env python3
"""Makes Quillwild's creatures from Tuxemon (https://github.com/Tuxemon/Tuxemon).

    python tools/quillwild/make_pack.py path/to/Tuxemon

Writes types.txt, moves.txt, creatures.txt and the pictures in
apps/quillwild/files/pack, and CREDITS.txt from Tuxemon's ATTRIBUTIONS.md.
Only creatures credited there under a licence that allows it are taken, and an
evolution is kept only when both ends are. places.txt and people.txt are
Quillwild's own and are not touched. Needs PyYAML and Pillow.
"""

import re
import sys
from pathlib import Path

import yaml
from PIL import Image

PACK = Path(__file__).resolve().parents[2] / "apps" / "quillwild" / "files" / "pack"

# Credited, but with an artist or a licence that is not stated there, or drawn
# after someone else's picture.
LEFT_OUT = {"fruitera", "pilthropus", "coproblight", "teddisun", "conileaf", "mk01_alpha", "mk01_beta",
            "chrome_robo", "dark_robo", "sharpfin", "xeon", "xeon_2"}
# In the order of the guide: the three to start with first.
FIRST = ["agnite", "agnidon", "agnigon", "dollfin", "bigfin", "anoleaf", "gectile", "velocitile"]
# Evolutions Tuxemon does by an item, at a level here.
BY_LEVEL = {"dollfin": ("bigfin", 26)}
CHANCE_TO_CATCH = {"basic": 190, "standalone": 120, "stage1": 90, "stage2": 45}
GROWTH = {"basic": 0.85, "standalone": 1.05, "stage1": 1.05, "stage2": 1.25}
MOVES_EACH = 9

AILMENTS = {"poison": "poison", "festering": "poison", "burn": "burn", "noddingoff": "sleep", "grabbed": "snare",
            "stuck": "snare", "flinching": "snare", "lockdown": "snare", "confused": "muddle", "blinded": "muddle",
            "charmed": "muddle", "exhausted": "foe-speed", "slow": "foe-speed", "softened": "foe-guard",
            "lifeleech": "drain"}
GIFTS = {"enraged": "own-might", "focused": "own-spirit", "hardshell": "own-guard", "elementalshield": "own-guard",
         "diehard": "own-guard", "sniping": "own-speed", "charging": "own-speed", "recover": "heal"}


def credits(root):
    text = (root / "ATTRIBUTIONS.md").read_text(encoding="utf-8")
    text = text[text.index("### Tuxemon\n"):text.index("### Bubbles")]
    out = {}
    for entry in re.split(r"\n\* ", text)[1:]:
        for name in re.findall(r'"([^"]+)"', re.split(r"\blicensed\b", entry)[0]):
            out[re.sub("[^a-z0-9]+", "_", name.lower()).strip("_")] = " ".join(entry.split())
    return out


def names(root):
    text = (root / "mods/tuxemon/l18n/en_US/LC_MESSAGES/base.po").read_text(encoding="utf-8")
    out = {}
    for key, body in re.findall(r'^msgid "([^"]+)"\nmsgstr ((?:".*"\n?)+)', text, re.M):
        out[key] = "".join(re.findall(r'"(.*)"', body)).replace('\\"', '"').replace("\\n", " ").strip()
    return out


def plain(text):
    for a, b in {"\u2019": "'", "\u2018": "'", "\u201c": '"', "\u201d": '"', "\u2014": ", ", "\u2013": "-",
                 "|": "/"}.items():
        text = text.replace(a, b)
    return " ".join(text.split())


def move(tech):
    """(power, accuracy, kind, effect, chance), or None when nothing of it is left here."""
    power = round((10 + 28.5 * tech["power"]) / 5) * 5 if tech["power"] else 0
    accuracy = max(50, round(tech["accuracy"] * 100) - 5 * max(0, tech["recharge"] - 2))
    chance = round(tech["potency"] * 100)
    effect = ""
    for e in tech["effects"]:
        p = e.get("parameters") or []
        if e["type"] == "give":
            table = GIFTS if p[1] == "own_monster" else AILMENTS
            effect = effect or table.get(p[0], "")
        elif e["type"] in ("healing", "prop_healing") and p[0] == "own_monster":
            effect = "heal"
    if effect == "heal" and power:
        effect, chance = "drain", 100
    if power == 0:
        if effect in ("", "drain"):
            return None
        # A turn spent on it: worth more than on the side of a blow.
        return 0, {"sleep": 65, "snare": 80, "muddle": 80}.get(effect, 95), "aid", effect, 100
    if effect.startswith("own") or effect.startswith("foe"):
        chance = min(chance, 30)
    elif effect in ("sleep", "snare", "muddle"):
        chance = min(chance, 20)
    elif effect in ("poison", "burn"):
        chance = min(chance, 40)
    if chance == 0:
        effect = ""
    kind = "might" if tech["range"] in ("melee", "touch", "reach") else "spirit"
    return power, accuracy, kind, effect, chance if effect else 0


def picture(sheet):
    """Front and back, side by side, each dot of 64 x 64 as 3 x 3 dots of ink."""
    image = Image.open(sheet).convert("RGBA").crop((0, 0, 128, 64))
    order = [0, 8, 4, 6, 2, 7, 3, 5, 1]  # which of the nine dots goes black first
    out = Image.new("1", (384, 192), 1)
    dots, source = out.load(), image.load()
    seen = sorted(0.3 * r + 0.55 * g + 0.15 * b for r, g, b, a in image.getdata() if a > 127)
    low, high = seen[len(seen) // 20], seen[len(seen) * 24 // 25]
    for y in range(64):
        for x in range(128):
            r, g, b, a = source[x, y]
            if a < 128:
                continue
            light = (0.3 * r + 0.55 * g + 0.15 * b - low) / max(60, high - low)
            ink = 9 if light < 0.14 else 5 if light < 0.36 else 3 if light < 0.58 else 1 if light < 0.82 else 0
            for k in range(9):
                if order[k] < ink:
                    dots[x * 3 + k % 3, y * 3 + k // 3] = 0
    # An outline where the edge is too light to see on white paper.
    for y in range(64):
        for x in range(128):
            if source[x, y][3] < 128:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= ny < 64 and x // 64 == nx // 64 and 0 <= nx < 128 and source[nx, ny][3] > 127:
                    continue
                if y == 63 and dy == 1:
                    continue
                for k in range(3):
                    px = x * 3 + (2 if dx > 0 else 0 if dx < 0 else k)
                    py = y * 3 + (2 if dy > 0 else 0 if dy < 0 else k)
                    dots[px, py] = 0
    return out


def main():
    root = Path(sys.argv[1])
    data = root / "mods/tuxemon/db"
    said, credit = names(root), credits(root)
    load = lambda kind, slug: yaml.safe_load((data / kind / f"{slug}.yaml").read_text(encoding="utf-8"))
    shapes = {s["slug"]: s["attributes"] for s in yaml.safe_load((data / "shape/shapes.yaml").read_text("utf-8"))}
    slugs = [s for s in credit if s not in LEFT_OUT and (data / "monster" / f"{s}.yaml").exists()]
    slugs = FIRST + [s for s in slugs if s not in FIRST]
    monsters = {s: load("monster", s) for s in slugs}
    # Lines of evolution stay together.
    ordered = []

    def grows(slug):
        if slug in BY_LEVEL:
            return BY_LEVEL[slug]
        for e in monsters[slug].get("evolutions") or []:
            if e["monster_slug"] in monsters and e.get("at_level"):
                return e["monster_slug"], e["at_level"]
        return None

    targets = {grows(s)[0] for s in slugs if grows(s)}
    for s in slugs:
        while s and s not in ordered and (s in FIRST or s not in targets or ordered and grows(ordered[-1])
                                          and grows(ordered[-1])[0] == s):
            ordered.append(s)
            s = grows(s)[0] if grows(s) else None
    assert set(ordered) == set(slugs), set(slugs) - set(ordered)

    PACK.joinpath("art").mkdir(parents=True, exist_ok=True)
    elements = {p.stem: yaml.safe_load(p.read_text("utf-8")) for p in sorted((data / "element").glob("*.yaml"))}
    kinds = sorted({t for m in monsters.values() for t in m["types"]} | {"normal"})
    lines = ["# type | strong against | weak against"]
    for k in kinds:
        against = {t["against"]: t["multiplier"] for t in elements[k]["types"]}
        lines.append(" | ".join([k.capitalize(), " ".join(a.capitalize() for a in kinds if against.get(a, 1) > 1),
                                 " ".join(a.capitalize() for a in kinds if against.get(a, 1) < 1)]))
    PACK.joinpath("types.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")

    learned, used = {}, []
    for s in ordered:
        mine = []
        for entry in monsters[s]["moveset"]:
            slug = entry["technique"]
            if entry.get("learning_method") == "fallback" or slug in [m for _, m in mine]:
                continue
            tech = load("technique", slug)
            if tech["types"][0] in kinds and move(tech):
                mine.append((entry["level_learned"], slug))
        mine.sort(key=lambda m: m[0])
        # Too many to choose from: keep the first two and those of its own types.
        keep = lambda i: (i >= 2, load("technique", mine[i][1])["types"][0] not in monsters[s]["types"], i)
        picked = sorted(sorted(range(len(mine)), key=keep)[:MOVES_EACH])
        mine = [mine[i] for i in picked]
        if not any(move(load("technique", m))[0] for level, m in mine if level <= 5):
            mine.insert(0, (1, "strike"))  # Tuxemon's plainest blow
        learned[s] = mine
        used += [m for _, m in mine if m not in used]
    lines = ["# number | name | type | might, spirit or aid | power | hits in 100 | effect | chance in 100"]
    for i, slug in enumerate(used, 1):
        tech = load("technique", slug)
        power, accuracy, kind, effect, chance = move(tech)
        name = plain(said.get(slug, slug.replace("_", " ").title()))
        lines.append(f"{i} | {name} | {tech['types'][0].capitalize()} | {kind} | {power} | {accuracy} | "
                     f"{effect or '-'} | {chance}")
    PACK.joinpath("moves.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")

    lines = ["# number | name | type | second type | heart might guard spirit speed | ease of catching (0-255) |"
             " grows into | at level | moves (level:number) | about"]
    thanks = ["The creatures, their moves and their pictures are from Tuxemon, https://github.com/Tuxemon/Tuxemon",
              "(GPL-3.0; pictures as below). The pictures were made black and white for this app, and",
              "moves and strengths were changed to its rules.", ""]
    for n, s in enumerate(ordered, 1):
        m = monsters[s]
        a, g = shapes[m["shape"]], GROWTH[m["stage"]]
        base = [a["hp"], a["melee"], a["armour"], a["ranged"], (a["speed"] + a["dodge"]) / 2]
        base = " ".join(str(round((v * 9 + 10) * g)) for v in base)
        types = [t.capitalize() for t in m["types"]] + ["-"]
        to = grows(s)
        moves = " ".join(f"{level}:{used.index(slug) + 1}" for level, slug in learned[s])
        about = plain(said.get(f"{s}_description", ""))
        lines.append(f"{n} | {plain(said.get(s, s.title()))} | {types[0]} | {types[1]} | {base} | "
                     f"{CHANCE_TO_CATCH[m['stage']]} | {ordered.index(to[0]) + 1 if to else 0} | {to[1] if to else 0} | "
                     f"{moves} | {about}")
        picture(root / "mods/tuxemon/gfx/sprites/battle" / f"{s}-sheet.png").save(PACK / "art" / f"{n}.pbm")
        thanks += [f"{n}. " + re.sub(r"\[([^]]+)\]\(([^)]+)\)", r"\1 (\2)", re.sub(r"\]\(mailto:[^)]*\)", "]", credit[s])).replace("[", "").replace("]", ""), ""]
    PACK.joinpath("creatures.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    PACK.joinpath("CREDITS.txt").write_text("\n".join(plain(t) if t else t for t in thanks), encoding="utf-8", newline="\n")
    print(len(ordered), "creatures,", len(used), "moves")
    print(" ".join(f"{i}:{s}" for i, s in enumerate(ordered, 1)))


if __name__ == "__main__":
    main()
