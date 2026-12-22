#pragma once
#include <stdint.h>

enum IngredientId : uint8_t { egg, apple, milk, cacao, INGREDIENT_COUNT };
// Stable inventory IDs; SD icon filenames retain the original source names.
static const char *const INGREDIENT_IDS[INGREDIENT_COUNT] = {"egg", "apple", "milk", "cacao"};
static const char *const INGREDIENT_NAMES[INGREDIENT_COUNT] = {"Egg", "Apple", "Milk", "Cacao"};
static const char *const INGREDIENT_FILES[INGREDIENT_COUNT] = {
  "fancyegg", "fancyapple", "moomoomilk", "soothingcacao"
};
static constexpr uint16_t INGREDIENT_PRICE = 1;
static constexpr uint16_t SHOP_MAX_QUANTITY = 99;
static constexpr uint16_t SHOP_MAX_COINS = 9999;
