# CrossDeck Apps

Games and apps for CrossDeck, the e-reader firmware in
[CrossDeck](https://github.com/hakarune/CrossDeck). Each app is a small C
program built with the CrossDeck runtime SDK and run in its sandbox on the
X4 and X4 Pro. The apps are ported from CrossRetro's own apps.

## Licence

GPL-3.0-or-later. See `LICENSE`. Portions are ported from CrossRetro,
Copyright the CrossRetro authors, also GPL-3.0-or-later.

## Layout

- `apps/<name>/`: `app.c` (screen and input), `logic.h` (rules, no SDK calls),
  `manifest.json`, `test_logic.c` (host test of the rules), and
  `screens/<name>.in` / `.out` (desktop-runner screen test trace and expected
  output).
- `catalog.json`: an app store catalog in the format of
  `docs/crossdeck/app-store.md` in CrossDeck.
- `tools/make_catalog.py`: builds release zips in `dist/` and refreshes the
  catalog entries with the real size and SHA-256.
- `tests/run_screens.py`: runs every screen trace in the desktop runner.

## Build

The SDK is taken from the sibling CrossDeck checkout:

```sh
make                 # build every app with the RISC-V compiler
make test-logic      # compile and run every host rules test
make test-screens    # run the desktop-runner screen tests (needs deck-run)
make test            # both
```

`CROSSDECK=../CrossDeck` and `DECK_RUN=../CrossDeck/build/runtime-tests/deck-run`
can be overridden. The RISC-V compiler defaults to PlatformIO's
`toolchain-riscv32-esp` in the user's home folder.

## Apps

Apps follow the roadmap order, one port per commit, each with a host logic
test and a desktop-runner screen trace. Ported so far:

- **Tic Tac Toe** (`apps/tictactoe`): two players or the perfect-play device.
- **2048** (`apps/game2048`): swipes and keys, win and lose banners.
- **Minesweeper** (`apps/minesweeper`): 8 x 10, ten mines, first tap safe,
  hold Confirm or long-press to flag.

Still to port from CrossRetro: Nim, Dots and Boxes, Sudoku, Solitaire,
FreeCell, Checkers, Mancala, Chess, Memory, Mazes, Colouring, Jigsaw,
Calculator, Pomodoro, Notes, Flashcards, PET and Reading Quest, plus the other
CrossRetro shelf apps (Connect Four, Hangman, and so on). The emulators (Game
Boy, Apple II) and the Z-machine stay out of the runtime. `catalog.json` lists
only the apps that are built here; its release URLs point at GitHub releases
that the owner creates (the local package zips are in `dist/` after
`make packages`).

Behaviour kept from CrossRetro: every action has a key path and a touch path,
Back leaves the current screen and exits from the first screen, and the rules
stay in `logic.h` so they can be tested on the computer without the SDK.
