#pragma once
#include <stdint.h>
#include "berry_catalog.h"

// Inventory lists only owned berry types, in catalog order.
inline uint8_t ownedBerryIds(const uint16_t (&counts)[BERRY_COUNT],
                            uint8_t (&ids)[BERRY_COUNT]) {
  uint8_t owned = 0;
  for (uint8_t i = 0; i < BERRY_COUNT; ++i)
    if (counts[i]) ids[owned++] = i;
  return owned;
}

inline int berryMaxScroll(uint8_t owned, int viewportHeight, int rowStep, int tileHeight) {
  int contentHeight = owned ? (owned - 1) * rowStep + tileHeight : 0;
  return contentHeight > viewportHeight ? contentHeight - viewportHeight : 0;
}
