#pragma once

// Leaving a game on CrossRetro goes back to its shelf; here it ends the app.
// GPL-3.0-or-later.
#include <Retro.h>

class GfxRenderer;
class MappedInputManager;

namespace shelf {
inline void leave(GfxRenderer&, MappedInputManager&) { retro::leave(); }
}  // namespace shelf
