#pragma once
#include "ingredient_catalog.h"

static constexpr uint8_t SHOP_OFFER_COUNT = 6;
static constexpr int16_t SHOP_TILE_X[3] = {85, 190, 295};
static constexpr int16_t SHOP_TILE_TOP = 258;
static constexpr int16_t SHOP_TILE_STEP = 64;
static constexpr int16_t SHOP_TILE_W = 86;
static constexpr int16_t SHOP_TILE_H = 54;

// Return a tile slot (not an ingredient ID). The last row ends before BACK.
inline int8_t shopOfferAt(int16_t x, int16_t y) {
  if (y < SHOP_TILE_TOP || y >= SHOP_TILE_TOP + 2 * SHOP_TILE_STEP) return -1;
  int16_t offset = y - SHOP_TILE_TOP;
  if (offset % SHOP_TILE_STEP >= SHOP_TILE_H) return -1;
  for (uint8_t col = 0; col < 3; ++col)
    if (x >= SHOP_TILE_X[col] && x < SHOP_TILE_X[col] + SHOP_TILE_W)
      return (offset / SHOP_TILE_STEP) * 3 + col;
  return -1;
}

// Uniformly sample six distinct stable ingredient IDs; call once on shop entry.
template <typename Random>
inline void chooseShopIngredients(uint8_t (&offer)[SHOP_OFFER_COUNT], Random random) {
  uint8_t pool[INGREDIENT_COUNT];
  for (uint8_t i = 0; i < INGREDIENT_COUNT; ++i) pool[i] = i;
  for (uint8_t i = 0; i < SHOP_OFFER_COUNT; ++i) {
    uint8_t pick = i + random(INGREDIENT_COUNT - i);
    uint8_t tmp = pool[i]; pool[i] = pool[pick]; pool[pick] = tmp;
    offer[i] = pool[i];
  }
}
