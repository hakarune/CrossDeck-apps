# Third-party notices

CrossDeck Apps is GPL-3.0-or-later (see `LICENSE`). Most of its apps come from
CrossRetro, which carries work by others. This lists the part of that used here,
and what the apps made here use.

## MIT licence

- **CrossPoint Reader and CrossPlay**, which CrossRetro is built on:
  Copyright (c) 2025 CrossPoint Reader organization,
  Copyright (c) 2026 Mario Ruiz (CrossPlay).
- **CrossNext**, by manuelx900, under the same two notices: Flip Discs,
  Doubling Tiles, The Intercept, Pet and Reading Quest reached CrossRetro
  through it, the last two with their pictures, and Study's long cards follow
  its page turns.
- **FreeInkUI**, which draws the screens of the apps with a `ui/` folder:
  Copyright (c) 2026 FreeInk.
- **2048** (Doubling Tiles): Copyright (c) 2014 Gabriele Cirulli.
- **The Intercept**, the story: Copyright (c) 2016 inkle Ltd.
- **"celtic" chess pieces** (Chess): Copyright (c) Maurizio Monge.
- **michi** (Go's playout patterns): Copyright (c) 2014 Petr Baudis, encoded as
  in **ArduGO**, Copyright (c) 2026 Jay Chan. The patterns are from Gelly, Wang,
  Munos and Teytaud (2006).
- **xteink-pokemon-game**, by Vu Truong, whose battle rules Quillwild's are
  adapted from (`apps/quillwild/logic.h`): Copyright (c) 2025 Dave Allie,
  Copyright (c) 2025 CrossPoint Reader organization.
- **CrossPoint Reader Companion**, by Joshua Miller: Companion's characters,
  their pictures, most of their lines and the steps of their moods
  (`art/companion`, `apps/companion`): Copyright (c) 2025 Dave Allie.
- **Feather**, some of the Lucide icons below: Copyright (c) 2013-present Cole
  Bemis.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## ISC licence

**Lucide** icons (`common/retro/src/apps_local/ui/ToyboxIcons.h`,
`apps/weather/icons.h`, `apps/study/ui/StudyIcons.h`, some of the app icons in
`art/icons`, and some in Pet and Reading Quest): Copyright (c)
2026 Lucide Icons and Contributors.

Permission to use, copy, modify, and/or distribute this software for any
purpose with or without fee is hereby granted, provided that the above
copyright notice and this permission notice appear in all copies.

THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

## Apache licence 2.0

- **ZXing**, the table of PDF417 bar patterns in Cards
  (`apps/cards/pdf417_patterns.h`, changed into a C++ array, and `cards.dat`): Copyright 2006
  Jeremias Maerki in part, and ZXing Authors in part. The licence is in
  `apps/cards/files/LICENSE-APACHE.txt`.

## Other

- **Noto Sans Symbols 2**, the suits on playing cards: SIL Open Font License
  1.1, `common/cards/OFL.txt`.
- **Noto Sans**, the letters in Cards' sleep pictures and large numbers
  (`apps/cards/files/cards.dat`): SIL Open Font License 1.1,
  `apps/cards/files/LICENSE-OFL.txt`.
- **Noto Serif**, the lettering in End Cards (`apps/endcards/art.h`): SIL Open Font
  License 1.1.
- **Mahjong tile faces**, by FluffyStuff: public domain (CC0).

## The font page

- **FreeType** (`docs/fonts/ft.wasm`, compiled from the copy in CrossDeck's
  FreeInk SDK): Portions of this software are copyright (c) 1996-2024 The
  FreeType Project (www.freetype.org). All rights reserved. Used under the
  FreeType License. Its gzip module is not built in; its HarfBuzz glue is under
  the Old MIT licence. The C library in the file is **wasi-libc** with **musl**
  (MIT), as shipped with **Zig**.
- Put on the site when it is published, unchanged, by
  `tools/fetch_font_tools.py`: **Pyodide** (Mozilla Public License 2.0, source at
  github.com/pyodide/pyodide) with **CPython** (Python Software Foundation
  License) in it; **fontTools** (MIT, Copyright (c) 2017 Just van Rossum), whose
  licence is inside `fonttools.whl`; and the font converter of **CrossDeck** and
  **CrossPoint Reader** (MIT, named above).

## The dictionaries

Put on the site when it is published, unchanged, by `tools/fetch_dictionaries.py`,
for CrossDeck to download:

- **Open English WordNet** 2026 (github.com/globalwordnet/english-wordnet),
  Copyright (c) 2019-present, The Open English WordNet Team, CC BY 4.0. It is
  derived from **Princeton WordNet**, under the WordNet License. Both licences are
  next to the files and are saved to the card with them.

## Quillwild's creatures

The creatures, moves and pictures in `apps/quillwild/files/pack` are from
**Tuxemon** (github.com/Tuxemon/Tuxemon), changed for the app by
`tools/quillwild/make_pack.py`. The text is under the GNU GPL version 3, like
this repo. The pictures belong to their artists: 57 are under CC BY-SA 4.0,
Aardorn under CC BY-SA 3.0 and Tux under CC BY 3.0. Each artist is named, with
a link to the licence, in `apps/quillwild/files/pack/CREDITS.txt`.

## Bible's verse tables

`apps/bible/BibleCanon.cpp` is generated from **PySword**'s `canons.py`
(gitlab.com/tgc-dk/pysword), under the MIT licence:

Copyright (c) 2008-2019 Various PySword developers

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Read over Wi-Fi, not included

- **Project Gutenberg** (gutenberg.org), Book Finder's books: in the public
  domain in the United States. Other countries' laws may differ. Project
  Gutenberg is a registered trademark; this project is not connected with it.
- **Open Trivia DB** (opentdb.com), Trivia's questions: CC BY-SA 4.0.
- **Open-Meteo** (open-meteo.com), Weather's forecasts and places: CC BY 4.0.
- **E-InkWall, EinkDeck, EinkDashboard, ReaderBackdrops**, Wallpaper Finder's
  pictures: each belongs to its maker.

Names of published games, where they appear, belong to their owners. This
project is not connected with any of them.
