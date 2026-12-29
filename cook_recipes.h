#pragma once
#include <stdint.h>
#include "ingredient_catalog.h"

// Eight dishes per scrollable category: Cool, Tough, Beauty, Smart, Cute.
enum : uint8_t { COOK_RECIPES_PER_CATEGORY = 8, COOK_CATEGORY_COUNT = 5,
                 COOK_RECIPE_COUNT = COOK_RECIPES_PER_CATEGORY * COOK_CATEGORY_COUNT };
struct CookRecipeInfo {
  const char *name;
  const char *file;
  const char *flavor;
  uint8_t condition; // Cool, Beauty, Cute, Smart, Tough
};
static const CookRecipeInfo COOK_RECIPES[COOK_RECIPE_COUNT] = {
  {"Inferno Corn Curry", "cook-inferno.rgb565", "SPICY", 0},
  {"Dizzy Punch Spicy Curry", "cook-dizzy.rgb565", "SPICY", 0},
  {"Slowpoke Tail Pepper Salad", "cook-pepper.rgb565", "SPICY", 0},
  {"Zing Zap Spiced Cola", "cook-zingzap.rgb565", "SPICY", 0},
  {"Greengrass Curry Bun", "cook-curry-bun.rgb565", "SPICY", 0},
  {"Superpower Extreme Salad", "cook-superpower.rgb565", "SPICY", 0},
  {"Ember Ginger Tea", "cook-ember.rgb565", "SPICY", 0},
  {"Bulldoze Guacamole and Chips", "cook-bulldoze.rgb565", "SPICY", 0},
  {"Moomoo Caprese Salad", "cook-caprese.rgb565", "SOUR", 4},
  {"Apple Acid Yogurt Salad", "cook-apple-acid.rgb565", "SOUR", 4},
  {"Stalwart Vegetable Juice", "cook-vegetable.rgb565", "SOUR", 4},
  {"Fancy Apple Juice", "cook-juice.rgb565", "SOUR", 4},
  {"Solar Power Tomato Curry", "cook-solar.rgb565", "SOUR", 4},
  {"Hidden Power Perk-Up Stew", "cook-hidden.rgb565", "SOUR", 4},
  {"Snoozy Tomato Salad", "cook-snoozy.rgb565", "SOUR", 4},
  {"Petal Dance Chocolate Tart", "cook-petal.rgb565", "SOUR", 4},
  {"Fury Attack Corn Salad", "cook-fury.rgb565", "DRY", 1},
  {"Drought Katsu Curry", "cook-drought.rgb565", "DRY", 1},
  {"Snow Cloak Caesar Salad", "cook-snowcloak.rgb565", "DRY", 1},
  {"Craft Soda Pop", "cook-soda.rgb565", "DRY", 1},
  {"Flower Gift Macarons", "cook-macarons.rgb565", "DRY", 1},
  {"Seed Bomb Naan and Curry", "cook-seedbomb.rgb565", "DRY", 1},
  {"Teatime Corn Scones", "cook-scones.rgb565", "DRY", 1},
  {"Grass Knot Salad Wrap", "cook-grassknot.rgb565", "DRY", 1},
  {"Ninja Salad", "cook-ninja.rgb565", "BITTER", 3},
  {"Spore Mushroom Curry", "cook-spore.rgb565", "BITTER", 3},
  {"Bulk Up Bean Curry", "cook-bulkup.rgb565", "BITTER", 3},
  {"Neroli's Restorative Tea", "cook-neroli.rgb565", "BITTER", 3},
  {"Mold Breaker Corn Tiramisu", "cook-tiramisu.rgb565", "BITTER", 3},
  {"Clodsire Eclair", "cook-eclair.rgb565", "BITTER", 3},
  {"Immunity Leek Salad", "cook-immunity.rgb565", "BITTER", 3},
  {"Early Bird Coffee Jelly", "cook-coffee-jelly.rgb565", "BITTER", 3},
  {"Soft Potato Chowder", "cook-chowder.rgb565", "SWEET", 2},
  {"Waterveil Tofu Salad", "cook-tofu.rgb565", "SWEET", 2},
  {"Cut Sukiyaki Curry", "cook-sukiyaki.rgb565", "SWEET", 2},
  {"Fancy Apple Curry", "cook-apple-curry.rgb565", "SWEET", 2},
  {"Slowpoke Tail Roll Cake", "cook-rollcake.rgb565", "SWEET", 2},
  {"Honey Gather Chocolate Waffles", "cook-waffles.rgb565", "SWEET", 2},
  {"Scary Face Pancakes", "cook-pancakes.rgb565", "SWEET", 2},
  {"Sweet Scent Chocolate Cake", "cook-chocolate-cake.rgb565", "SWEET", 2}
};
static constexpr uint8_t COOK_CONDITION_GAIN = 5;
inline bool canCookRecipe(const uint16_t (&ingredients)[INGREDIENT_COUNT]) {
  return ingredients[milk] >= 1 && ingredients[apple] >= 1 &&
         ingredients[egg] >= 1 && ingredients[cacao] >= 1;
}
