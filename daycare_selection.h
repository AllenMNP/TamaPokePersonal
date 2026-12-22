#pragma once
#include "dex.h"

inline bool daycareEligibleDex(uint16_t dex) {
  return dex >= 1 && dex <= DEX_COUNT && DEX_TBL[dex].rarity != R_LEGENDARIO;
}
