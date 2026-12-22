#pragma once

#include "PetScreens.h"
#include "PetStrings.h"

namespace petui {
// Needs retain their existing advice and actions ahead of companion flavour.
inline const char* companionLine(const Model& m) {
  const auto& p = *m.profile;
  if (!p.created || p.lifeStatus != pet::LifeStatus::Active) return nullptr;
  const auto age = pet::stage(p.readingSeconds);
  if (age == pet::Stage::Egg) return PET_TR(PSTR_PET_COMPANION_EGG);
  if (pet::need(p) != pet::Need::None) return nullptr;
  if (m.clockKnown && m.today > 0 && !m.historyChanged) {
    if (m.todaySeconds > 0) return PET_TR(PSTR_PET_COMPANION_READING);
    if (p.lastPetDay == m.today) return PET_TR(PSTR_PET_COMPANION_PETTED);
  }
  switch (age) {
    case pet::Stage::Newborn:
      return PET_TR(PSTR_PET_COMPANION_NEWBORN);
    case pet::Stage::Baby:
      return PET_TR(PSTR_PET_COMPANION_BABY);
    case pet::Stage::Juvenile:
      return PET_TR(PSTR_PET_COMPANION_JUVENILE);
    case pet::Stage::Adult:
      return PET_TR(PSTR_PET_COMPANION_ADULT);
    case pet::Stage::Egg:
      return nullptr;
  }
  return nullptr;
}
}  // namespace petui
