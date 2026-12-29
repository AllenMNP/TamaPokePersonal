#pragma once
#include <stdint.h>

// Never reorder the first four IDs: existing NVS inventories and backups use them.
enum IngredientId : uint8_t {
  egg, apple, milk, cacao,
  large_leek, tasty_mushroom, soft_potato, fiery_herb, bean_sausage,
  honey, pure_oil, warming_ginger, snoozy_tomato, slowpoke_tail,
  greengrass_soybeans, greengrass_corn, rousing_coffee, plump_pumpkin,
  glossy_avocado, snackable_nuts, INGREDIENT_COUNT
};
static constexpr uint8_t LEGACY_INGREDIENT_COUNT = 4;
static const char *const INGREDIENT_IDS[INGREDIENT_COUNT] = {
  "egg", "apple", "milk", "cacao", "large_leek", "tasty_mushroom", "soft_potato",
  "fiery_herb", "bean_sausage", "honey", "pure_oil", "warming_ginger",
  "snoozy_tomato", "slowpoke_tail", "greengrass_soybeans", "greengrass_corn",
  "rousing_coffee", "plump_pumpkin", "glossy_avocado", "snackable_nuts"
};
static const char *const INGREDIENT_NAMES[INGREDIENT_COUNT] = {
  "Egg", "Apple", "Milk", "Cacao", "Large Leek", "Tasty Mushroom",
  "Soft Potato", "Fiery Herb", "Bean Sausage", "Honey", "Pure Oil",
  "Warming Ginger", "Snoozy Tomato", "Slowpoke Tail", "Greengrass Soybeans",
  "Greengrass Corn", "Rousing Coffee", "Plump Pumpkin", "Glossy Avocado",
  "Snackable Nuts"
};
static const char *const INGREDIENT_FILES[INGREDIENT_COUNT] = {
  "fancyegg", "fancyapple", "moomoomilk", "soothingcacao",
  "largeleek", "tastymushroom", "softpotato", "fieryherb", "beansausage",
  "honey", "pureoil", "warmingginger", "snoozytomato", "slowpoketail",
  "greengrasssoybeans", "greengrasscorn", "rousingcoffee", "plumppumpkin",
  "glossyavocado", "snackablenuts"
};
static constexpr uint16_t INGREDIENT_PRICE = 1;
static constexpr uint16_t SHOP_MAX_QUANTITY = 99;
static constexpr uint16_t SHOP_MAX_COINS = 9999;
