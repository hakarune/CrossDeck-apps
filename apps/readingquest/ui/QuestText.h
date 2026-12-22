#pragma once

// Reading Quest's own words. Include this header last in a file: its tr() and
// I18N stand for the firmware's, with these words behind them.
#include "QuestTextIds.h"

namespace questtext {
const char* get(QStr id);

struct Facade {
  const char* get(QStr id) const { return questtext::get(id); }
};
}  // namespace questtext

#undef tr
#define tr(id) questtext::get(QStr::id)
#undef I18N
#define I18N (questtext::Facade{})
