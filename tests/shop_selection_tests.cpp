#include "shop_selection.h"
#include <cassert>
#include <cstring>

int main() {
  assert(INGREDIENT_COUNT == 20);
  assert(LEGACY_INGREDIENT_COUNT == 4);
  assert(SHOP_OFFER_COUNT == 6);
  assert(SHOP_TILE_TOP > 212); // below the balance sign
  assert(SHOP_TILE_TOP + SHOP_TILE_STEP + SHOP_TILE_H < 405); // above BACK
  for (uint8_t slot = 0; slot < SHOP_OFFER_COUNT; ++slot) {
    int16_t x = SHOP_TILE_X[slot % 3];
    int16_t y = SHOP_TILE_TOP + (slot / 3) * SHOP_TILE_STEP;
    assert(shopOfferAt(x, y) == slot);
    assert(shopOfferAt(x + SHOP_TILE_W - 1, y + SHOP_TILE_H - 1) == slot);
    assert(shopOfferAt(x, y + SHOP_TILE_H) == -1);
  }
  assert(shopOfferAt(SHOP_TILE_X[0] + SHOP_TILE_W, SHOP_TILE_TOP) == -1);
  assert(shopOfferAt(280, SHOP_TILE_TOP) == -1);
  assert(shopOfferAt(168, 405) == -1); // BACK must not select an offer
  assert(shopOfferAt(103, 212) == -1); // balance/scene
  uint8_t offers[SHOP_OFFER_COUNT] = {};
  chooseShopIngredients(offers, [](int) { return 0; });
  for (uint8_t i = 0; i < SHOP_OFFER_COUNT; ++i) assert(offers[i] == i);
  chooseShopIngredients(offers, [](int n) { return n - 1; });
  bool seen[INGREDIENT_COUNT] = {};
  for (uint8_t id : offers) {
    assert(id < INGREDIENT_COUNT && !seen[id]);
    seen[id] = true;
  }
  assert(offers[0] == INGREDIENT_COUNT - 1);
  assert(!strcmp(INGREDIENT_FILES[egg], "fancyegg"));
  assert(!strcmp(INGREDIENT_FILES[apple], "fancyapple"));
  assert(!strcmp(INGREDIENT_FILES[milk], "moomoomilk"));
  assert(!strcmp(INGREDIENT_FILES[cacao], "soothingcacao"));
}
