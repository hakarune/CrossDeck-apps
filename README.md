# CrossDeck Apps

Games and apps for CrossDeck, the e-reader firmware in
[CrossDeck](https://github.com/hakarune/CrossDeck). Each app is a small C or C++
program built with the CrossDeck runtime SDK and run in its sandbox on the
X4 and X4 Pro. Most are ported from CrossRetro's own apps; a few, listed below,
were made here. There are 70.

What each app does, how to use it and the files it keeps is on the
[apps site](https://hakarune.github.io/CrossDeck-apps/), and all together, with
their folders on the SD card and how wallpapers are chosen, in the
[guide to the apps](https://hakarune.github.io/CrossDeck-apps/guide.html). To install one, open the
**Store** on the reader: this catalog is in it from the start.

## License

GPL-3.0-or-later. See `LICENSE`. Portions are ported from CrossRetro,
Copyright the CrossRetro authors, also GPL-3.0-or-later. Work by others that
came with them is listed in `THIRD-PARTY-NOTICES.md`.

## Layout

- `apps/<name>/`: `app.c` or `app.cpp` (screen and input), `logic.h` (rules,
  no SDK calls), `manifest.json`, `about.html` (the app's web page: how to play
  and the files it keeps), `test_logic.c` or `.cpp` (host test of the
  rules), and
  `screens/<name>.in` / `.out` (desktop-runner screen test trace and expected
  output).
- `apps/<name>/ui/`: in the apps that keep CrossRetro's own screens, its
  activity and screen code; the rules beside it are the only part the host test
  builds. `app_mem` and `app_stack` files set an app's memory, and
  `app_flags` adds compiler flags; an `app_cache` file makes it a paged app,
  whose code stays on the card but for that many bytes of it. The two together
  may take 88 KB, or 56 KB in an app that uses Wi-Fi: an X4 has no more to give.
  `make test-screens` checks that (`tools/check_memory.py`).
- `common/retro/`: what those screens stand on: small versions of CrossRetro's
  renderer, input, storage and Toybox helpers over the runtime SDK, and the
  frame that moves between buttons on a reader without touch. See its README.
- `common/kit.h`, `common/json.h` and `common/html.h`: the screens, Wi-Fi, JSON
  and HTML reading of the list and text apps.
- `common/bmp.h`: reads the pictures the reader has made ready, whole or turned.
- `common/`: headers shared by the C++ apps. `deckpp.h` has text, layout and
  save-file helpers; `common/kids/` has the menu, levels, how-to pages,
  pass-and-play and result screens every kids game shares, plus CrossRetro's
  kids rules base and picture data (`KidsCommon.h`, `KidsArtData.h`);
  `common/cards/` the deck encoding and suit art the card games share (the
  suit glyphs are Noto Sans Symbols 2, SIL Open Font License, `OFL.txt`).
- `catalog.json`: an app store catalog in the format of
  `docs/crossdeck/app-store.md` in CrossDeck.
- `docs/`: the GitHub Pages site, published by `.github/workflows/pages.yml`
  on every push that changes it: a page per app and an index, written by `tools/make_pages.py` (`make pages`,
  also run by `make packages`), and `guide.html`, every app on one page. Style and icon from CrossRetro's pages.
  `docs/send/` is written by hand: the page that sends books to a reader over
  Bluetooth (`docs/crossdeck/bluetooth-transfer.md` in CrossDeck). So is
  `docs/maps/`: the page that draws a map for Maps from OpenFreeMap's tiles or
  a Mapsforge `.map` file (`mapfile.js`), with pins and routes from `.kmz` and
  `.kml` files (`kml.js`, `overlay.js`).
  `docs/fonts/`: the page that makes a font into `.cpfont` files for the X4 and
  X3, in the browser. It runs CrossDeck's own converter with Pyodide, and
  FreeType as `ft.wasm`.
- `tests/map_files.mjs`: that page's reader of `.map` files, on one it makes itself
  (needs Node).
- `tests/send.mjs`: the sending page's transfer code against the reader's own, over a
  connection that loses packets (needs Node and CrossDeck's `receive-run`).
- `tools/render_trace.py`: draws a screen of desktop-runner output as a PNG,
  to check a layout by eye (needs Pillow).
- `tools/sudoku/make_bank.cpp`: makes Sudoku's puzzle bank.
- `tools/quillwild/make_pack.py`: makes Quillwild's creatures and pictures from
  a Tuxemon checkout (needs PyYAML and Pillow).
- `tools/make_dungeons.cpp`: makes Dungeon Grid's levels.
- `art/icons/`: every app's icon, as an SVG with the app's folder name.
- `tools/make_icons.py`: makes each app's `icon.bmp` (for the store and the
  shelves) and `app_icon.h` (for its own screens, through `common/emblem.h`) from
  those. Run it after changing one (needs Inkscape and Pillow).
- `tools/make_catalog.py`: builds release zips in `dist/`, refreshes the
  catalog entries with the real size and SHA-256, and writes `icons.bin`, the
  icons of all apps in one file for the store.
- `tools/mirror_packages.py`: run by the Pages workflow; copies every package
  from its release to the site, where the catalog's `mirror` links point. The
  store tries them when a release download fails, and a browser emulator needs
  them.
- `tools/fetch_font_tools.py`: run by the Pages workflow; puts what the font
  page runs on (Pyodide, fontTools and CrossDeck's converter, fixed versions
  with checksums) into `docs/fonts/lib/`. Run it once to try the page here; the
  test server has to send `.js` and `.mjs` as JavaScript.
- `tools/fontpage/`: the source of `ft.wasm`, and `build.py` to compile it (needs
  Zig and CrossDeck beside this repo).
- `tests/run_screens.py`: runs every screen trace in the desktop runner, with
  the app's own test card (`screens/card/`), clock (`screens/time.txt`) and
  typed text (`screens/typed.txt`) when it has them.
- `tools/check_layout.py`: plays every app with its traces and with random
  input, as a touch reader and as one with buttons only, and reports faults,
  hangs, text that is cut, missing or overlapping, and slow moves.

## Build

The SDK is taken from the sibling CrossDeck checkout:

```sh
make                 # build every app with the RISC-V compiler
make test-logic      # compile and run every host rules test
make test-screens    # run the desktop-runner screen tests (needs deck-run)
make test            # both
make test-layout     # play every app and look for cut text, faults and slow moves
```

`CROSSDECK=../CrossDeck` and `DECK_RUN=../CrossDeck/build/runtime-tests/deck-run`
can be overridden. The RISC-V compiler defaults to PlatformIO's
`toolchain-riscv32-esp` in the user's home folder.

## Apps

Each has a host logic test and a desktop-runner screen trace.

### Made here

- **Book Finder** (`apps/bookfinder`): search Project Gutenberg, Standard
  Ebooks, Faded Page, Roy Glashan's Library and Wikisource for free books, or
  browse each site's own lists (newest, most read, by subject or by chance,
  as far as the site has them), read what each is about, and download it to the library. `tools/bookfinder/make_lists.py`
  makes the lists of Faded Page's and Roy Glashan's books; run it now and then
  for their new ones.
- **Cards** (`apps/cards`): loyalty cards, memberships, IDs and badges, typed
  in, imported from a Catima export, or made from pictures and a CSV file, by
  category, group and letter. Logos and pictures come along from Catima, and
  licenses, permits and insurance sort themselves with the IDs. Badges make
  the most of the parts they have, on a choice of backgrounds. Thirteen kinds
  of barcode; the encoders are this repo's own. Any card can be the reader's
  sleep screen until it is taken back. `tools/cards/make_data.py` makes its
  letters and PDF417 table (`cards.dat`).
- **Calendar** (`apps/calendar`): what is coming up in Google, Outlook, iCloud
  or any other iCal calendar, by day or by month, with repeats and time zones.
  It reads calendars and does not change them.
- **Quillwild** (`apps/quillwild`): cross an island by reading, and collect,
  raise and battle 59 creatures from the free game Tuxemon.

### Ported from CrossRetro

- **Tic Tac Toe** (`apps/tictactoe`): two players or the perfect-play device.
- **Doubling Tiles** (`apps/doublingtiles`): 2048, with swipes and keys, win and lose banners.
- **Minesweeper** (`apps/minesweeper`): 8 x 10, ten mines, first tap safe,
  hold Confirm or long-press to flag.
- **Nim** (`apps/nim`): who takes the last apple; the device, or pass and
  play; Easy, Normal and Hard (Hard plays perfectly).
- **Dots and Boxes** (`apps/dotsandboxes`): 3x3 to 5x5 boxes, the device or
  pass and play.
- **Sudoku** (`apps/sudoku`): four levels, pencil marks, undo, hints that name
  the rule. CrossRetro's generator and grader, run on the computer: the puzzles
  come from a bank (`make sudoku-bank` remakes it), dealt with the digits
  relabelled and the grid perhaps transposed, which never changes a puzzle's
  grade. Generating a Hard puzzle in the app runtime takes seconds even on a
  desktop.
- **Solitaire** (`apps/solitaire`): Klondike, draw one or three, undo, finish,
  and the last games' record. Portrait, with a button path as well as touch.
- **FreeCell** (`apps/freecell`): Windows-numbered deals, undo, safe cards go
  up by themselves.
- **Checkers** (`apps/checkers`): against the device at three strengths, or
  pass and play.
- **Matching Pairs** (`apps/matchingpairs`): 6, 8 or 15 pairs; the device remembers more at
  each level; against the device or pass and play.
- **Mazes** (`apps/mazes`): walk the animal to the star, on three sizes.
- **Coloring** (`apps/colouring`): fill twenty outline pictures with sixteen
  shades and patterns; `tools/make_colouring.py` draws the pictures.
- **Dot to Dot** (`apps/dottodot`): join 10, 20 or 40 dots to reveal the
  picture's name.
- **Night Lights** (`apps/lights`): switch windows and their neighbors off,
  on 3 by 3 to 5 by 5 grids.
- **Jigsaw** (`apps/jigsaw`): real jigsaw pieces cut from sixteen scenes,
  6, 12 or 24 pieces; `tools/make_jigsaw.py` draws the scenes.
- **Go Fish** (`apps/gofish`): ask for a picture you hold; the device or pass
  and play.
- **Old Maid** (`apps/oldmaid`): take a card from the other hand and pair it
  off; do not be left with the Old Maid.
- **War** (`apps/war`): turn a card, the bigger number wins both.
- **Snakes and Ladders** (`apps/snakes`): roll and race to the top on three
  boards.
- **Four in a Row** (`apps/fourinarow`): drop a disc, get four in a line;
  against the device at three levels or two players.
- **Mancala** (`apps/mancala`): sow the seeds round the board into your store;
  three levels or two players.
- **Flip Discs** (`apps/flipdiscs`): Othello, also called Reversi: flip the line you outflank, against the device
  at three levels or pass and play.
- **Knucklebones** (`apps/knucklebones`): roll dice and place them in three
  columns, matching values multiply, against the device or two players.
- **Hangman** (`apps/hangman`): twelve lives and a word from your own lists on
  the card or the built-in list.
- **Nonograms** (`apps/nonograms`): 199 nonogram puzzles with row and column clues,
  fill and cross marks, and a saved board.
- **Hex** (`apps/hex`): connect your two sides of the 11 by 11 hex board,
  against the device at three levels or two players.
- **Forehead** (`apps/forehead`): hold the device up, guess the word from the
  table's clues, and pass the phone when the round ends.
- **Spectrum Guess** (`apps/spectrumguess`): one player sees the target on a 20-slot
  spectrum and gives a clue; the table guesses and scores.
- **Five Letters** (`apps/fiveletters`): six guesses for a daily five-letter word, with
  an archive, stats and optional word lists on the card.
- **Five Dice** (`apps/fivedice`): roll five dice, hold and reroll, fill the
  thirteen-box scorecard against the device.
- **Fleet Hunt** (`apps/fleethunt`): place your fleet and hunt the device's
  at three levels, or pass and play.
- **Hearts** (`apps/hearts`): four-player Hearts with passing, tricks and
  shooting the moon, against the device or around the table.
- **Camel Market** (`apps/camelmarket`): trade, take camels and sell goods for rupees
  across three rounds against the device.
- **Insider** (`apps/insider`): a party game of questions, a secret insider
  and a hidden word for four to eight players on one device.
- **Chess** (`apps/chess`): every rule, take-back and hints; the device at
  three strengths, pass and play, or face to face.
- **Go** (`apps/go`): 9, 13 or 19 lines, handicaps, ko and superko, and a count
  you agree on. A small playout search stands in for CrossRetro's michi engine,
  which needs more memory than an app may have, so it is a weaker player.
- **Shogi** (`apps/shogi`): the full 9 by 9 game with drops and promotion;
  three levels or two players.
- **Mahjong** (`apps/mahjong`): casual Hong Kong rules against three device
  players.
- **Mahjong Solitaire** (`apps/mahjongsolitaire`): three layouts, undo, hints,
  and deals that can always be won.
- **Seashore** (`apps/seashore`): a two-player card game of pairs, collections
  and nerve against the device.
- **Whodunit** (`apps/whodunit`): a new murder each time, solved on a logic
  grid; four levels.
- **Dungeon Grid** (`apps/dungeongrid`): find the walls of 64 dungeons. The
  levels are this repo's own (`tools/make_dungeons.cpp`), not CrossRetro's.
- **Train Tracks** (`apps/traintracks`): lay one track between two stations
  from the row and column counts; three levels.
- **The Intercept** (`apps/theintercept`): inkle's short interactive story
  (MIT), in CrossNext's adaptation.
- **Artillery** (`apps/artillery`): two castles, a hill and the wind.
- **Ballerburg** (`apps/ballerburg`): castle against castle over a mountain.
- **Timer** (`apps/timer`): a focus timer of any length, in large figures
  inside a ring that empties.
- **Reading Stats** (`apps/readingstats`): this week's reading, the streak, two
  weeks of minutes and the year's finished books, from the reader's own log.
- **End Cards** (`apps/endcards`): four cards for the end of a book: a certificate,
  a highlight, a stamped library card and a newspaper front page. Also the
  example of an app that takes the place of the reader's end card
  (`files/device.json`).
- **Companion** (`apps/companion`): a fox, a ghost, a robot, a moth or a sprout
  whose mood follows how much you read, from CrossPoint Reader Companion (MIT).
  `tools/make_companion.py` makes its pictures from `art/companion`.
- **Four Groups** (`apps/fourgroups`): sort sixteen words into four groups.
  Its forty puzzles are this repo's own.
- **Trivia** (`apps/trivia`): questions from Open Trivia DB, alone or as
  quizmaster. It fetches its own; CrossRetro's question packs are not read.
- **Calculator** (`apps/calculator`): exact decimal arithmetic.
- **Weather** (`apps/weather`): now and the week ahead from Open-Meteo.
- **Sign** (`apps/sign`): a short message across the whole screen.
- **Notes** (`apps/notes`): lists to tick and notes, as Markdown files.
- **Tasks** (`apps/tasks`): what there is to do, by day and by list, as a todo.txt file,
  in step with your own CalDAV server if you want (`sync.h`; its test has a server in memory).
- **Flashcards** (`apps/flashcards`): decks from text files on the FSRS-5
  schedule. Anki packages are not read.
- **Read Later** (`apps/readlater`): the articles saved with wallabag, Readeck or Readwise
  Reader, as books on the card (`logic.h` makes an EPUB from HTML; `screens/server.py`
  stands in for all three servers).
- **RSS** (`apps/rss`): the sites you follow, as words without pictures.
- **Wallpaper Finder** (`apps/wallfind`): sleep screens from four sites, in
  black and white.
- **Bible** (`apps/bible`): SWORD Bible modules from the card. No Bible text is
  included.
- **Encyclopedia** (`apps/encyclopedia`): Wikipedia with no internet, from a
  pack made with CrossRetro's converter. The packs are too large for the X4's
  memory, so they are unpacked and read in pieces from the card.
- **Maps** (`apps/maps`): street maps with no internet, and the places on them.
  The page in `docs/maps` makes the maps; `tests/make_map_card.mjs` makes the
  invented one its tests use.
- **Study** (`apps/study`): your Anki decks, on Anki's own schedule, with their
  typefaces and photos. Decks are made and reviews sent back with CrossRetro's
  converter on the computer; its sync over Wi-Fi is not here.
- **Drawing** (`apps/drawing`): a sketchbook for a finger or stylus. **X4 Pro
  only.**
- **Pet** (`apps/pet`): an animal that hatches and grows as you read.
- **Reading Quest** (`apps/readingquest`): a story of twelve books of monsters,
  fought with the minutes you read.

### Which readers

Every app runs on the X4, the X3 and the X4 Pro, by touch or by buttons, except
**Drawing**, which needs the X4 Pro's touch screen and memory. The larger apps
run from the card a piece at a time, because an X4 could not hold them: they need
the app runtime 1.1 (`min_runtime` in the manifest), so CrossDeck 0.2.0 or later.

### Not ported

Everything on CrossRetro's shelf is here. Toy Battle and Underhand are in its
source but not on the shelf, so they were left out.

CrossRetro's games between two readers are not in these ports: an app cannot use
the radio.

The emulators (Game Boy, Apple II) and the Z-machine stay out of the runtime.

### Releases

`catalog.json` lists only the apps that are built here. Each entry points at
the zip attached to a GitHub release named `<name>-<version>` and carries that
zip's size and SHA-256, so a changed app needs a new version in its
`manifest.json`, `make packages`, and a release with the zip from `dist/`.
`make packages` says which releases are to be made, and leaves alone the entries
of versions already published: a rebuild rarely gives the same bytes.

C++ apps are built without exceptions, RTTI or global constructors (the
start-up code runs none), so globals take only constant initial values.

Behavior kept from CrossRetro: every action has a key path and a touch path,
Back leaves the current screen and exits from the first screen, and the rules
stay in `logic.h` so they can be tested on the computer without the SDK.
