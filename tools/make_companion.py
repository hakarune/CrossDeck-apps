#!/usr/bin/env python3
"""Turns art/companion/*.grid into apps/companion/sprites.h.

    python tools/make_companion.py

The pictures, 34 by 30 cells in four moods each, and most of the lines are from
CrossPoint Reader Companion (MIT, see THIRD-PARTY-NOTICES.md). A cell is
'.' nothing, '#' ink, 'w' paper, 'o' the body's grey, 'd' a faded grey.
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ORDER = ["sophocles", "vellum", "octavo", "lumen", "sprig"]
MOODS = ["thriving", "content", "peckish", "neglected"]
CELLS = {".": 0, "w": 0, "#": 1, "o": 2, "d": 3}
W, H = 34, 30


def read(path):
    head, sections, now = {}, {}, None
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        if line.startswith("["):
            now = sections.setdefault(line[1:-1], [])
        elif now is None:
            key, value = line.split(":", 1)
            head[key] = value.strip()
        else:
            now.append(line)
    return head, sections


def main():
    out = ["// Made by tools/make_companion.py from art/companion. Do not edit.", "#pragma once", "",
           "#include <stdint.h>", "", "namespace companion {", "",
           f"constexpr int kSpriteW = {W};", f"constexpr int kSpriteH = {H};", f"constexpr int kCharacters = {len(ORDER)};",
           "constexpr int kRowBytes = (kSpriteW * 2 + 7) / 8;", "",
           "struct Lines {", "  const char* const* line;", "  int count;", "};", "",
           "struct Character {", "  const char* name;", "  const char* kind;",
           "  const uint8_t* picture[4];  // thriving, content, peckish, neglected: two bits a cell",
           "  Lines says[5];              // the same four, and a new best streak", "};", ""]
    table = []
    for key in ORDER:
        head, sections = read(ROOT / "art/companion" / f"{key}.grid")
        pictures, says = [], []
        for mood in MOODS:
            rows = sections[mood]
            assert len(rows) == H and all(len(r) == W for r in rows), (key, mood)
            data = []
            for row in rows:
                bits = "".join(f"{CELLS[c]:02b}" for c in row)
                bits += "0" * (-len(bits) % 8)
                data += [int(bits[i:i + 8], 2) for i in range(0, len(bits), 8)]
            name = f"k{key.title()}{mood.title()}"
            out.append(f"inline constexpr uint8_t {name}[] = {{")
            out += ["    " + ", ".join(f"0x{b:02X}" for b in data[i:i + 18]) + "," for i in range(0, len(data), 18)]
            out.append("};")
            pictures.append(name)
        for mood in MOODS + ["milestone"]:
            lines = sections[f"quotes.{mood}"]
            assert lines and all(len(q) <= 64 and '"' not in q and q.isascii() for q in lines), (key, mood)
            name = f"k{key.title()}Says{mood.title()}"
            out.append(f"inline constexpr const char* {name}[] = {{")
            out += [f'    "{q}",' for q in lines]
            out.append("};")
            says.append(f"{{{name}, {len(lines)}}}")
        table.append(f'    {{"{head["name"]}", "{head["kind"]}", {{{", ".join(pictures)}}},\n     {{{", ".join(says)}}}}},')
    out += ["", "inline constexpr Character kCharacter[kCharacters] = {"] + table + ["};", "", "}  // namespace companion", ""]
    (ROOT / "apps/companion/sprites.h").write_text("\n".join(out), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
