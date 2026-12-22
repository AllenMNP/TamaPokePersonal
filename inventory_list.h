#pragma once
#include <stdint.h>
#include "berry_catalog.h"
#include "ingredient_catalog.h"

// Inventory lists only owned berry types, in catalog order.
inline uint8_t ownedBerryIds(const uint16_t (&counts)[BERRY_COUNT],
                            uint8_t (&ids)[BERRY_COUNT]) {
  uint8_t owned = 0;
  for (uint8_t i = 0; i < BERRY_COUNT; ++i)
    if (counts[i]) ids[owned++] = i;
  return owned;
}

inline uint8_t ownedIngredientIds(const uint16_t (&counts)[INGREDIENT_COUNT],
                                 uint8_t (&ids)[INGREDIENT_COUNT]) {
  uint8_t owned = 0;
  for (uint8_t i = 0; i < INGREDIENT_COUNT; ++i)
    if (counts[i]) ids[owned++] = i;
  return owned;
}

// Match the edge swipes used elsewhere: left from the right advances,
// right from the left returns. Swipes starting in the middle do nothing.
inline uint8_t inventoryCategoryAfterSwipe(uint8_t category, int dir, int16_t startX) {
  if (dir < 0 && startX >= 300) return 1; // Ingredients
  if (dir > 0 && startX <= 166) return 0; // Berries
  return category;
}

inline int berryMaxScroll(uint8_t owned, int viewportHeight, int rowStep, int tileHeight) {
  int contentHeight = owned ? (owned - 1) * rowStep + tileHeight : 0;
  return contentHeight > viewportHeight ? contentHeight - viewportHeight : 0;
}
