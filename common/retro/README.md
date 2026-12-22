# CrossRetro apps on the CrossDeck runtime

An app that keeps CrossRetro's own screens has a `ui/` folder: `Activity`,
`Screens` and `app.cpp`, built only for the reader. Its rules stay in the app's
own folder, built for the reader and for the host test.

- `src/`: CrossRetro's screen helpers (`apps_local/ui/`) and small versions of
  the firmware classes the activities use, in the same places, so an activity's
  `#include` lines still work.
- `include/`: stand-ins for the firmware's libraries over the runtime's calls.
- `runtime.cpp`: start-up, the heap, `snprintf`, storage, and the main loop.
- `retro.ld`: the runtime's memory layout plus C++ start-up tables.

- `paged.ld`: the same for an app with an `app_cache` file, whose code and
  constants stay in `app.bin` on the card and are read in pages (CrossDeck's
  `docs/runtime/spec.md`, 1.6). `app_cache` is the memory for those pages.

`app_flags` holds compiler flags. `-DRETRO_FONT_SLOTS=6` gives a drawing target
more fonts than three, and `-DRETRO_CLIP` lets screens clip.

The screens are built with FreeInkUI (MIT), from CrossDeck's `freeink-sdk`.

Buttons: a screen lists what can be tapped, and on a reader without touch the
keys move a frame between those places and Confirm taps the framed one. A board
that is one big tap area calls `retro::grid` or `retro::spot` for its squares.
