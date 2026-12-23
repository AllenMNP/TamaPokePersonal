#pragma once
#include <stdint.h>
#include "ingredient_catalog.h"

// The array order matches the requested Cook menu, not the condition chart.
enum CookRecipe : uint8_t {
  COOK_LILLIGANT, COOK_PACHIRISU, COOK_BRIONNE, COOK_TEDDIURSA,
  COOK_LITWICK, COOK_RECIPE_COUNT
};
struct CookRecipeInfo {
  const char *name;
  const char *file;
  const char *flavor;
  uint8_t condition; // Cool, Beauty, Cute, Smart, Tough
};
static const CookRecipeInfo COOK_RECIPES[COOK_RECIPE_COUNT] = {
  {"Lilligant Tea", "cook-lilligant.rgb565", "SPICY", 0},
  {"Pachirisu Float", "cook-pachirisu.rgb565", "SOUR", 4},
  {"Brionne Soda", "cook-brionne.rgb565", "DRY", 1},
  {"Teddiursa Coffee", "cook-teddiursa.rgb565", "BITTER", 3},
  {"Litwick Cocoa", "cook-litwick.rgb565", "SWEET", 2}
};
static constexpr uint8_t COOK_CONDITION_GAIN = 5;
inline bool canCookRecipe(const uint16_t (&ingredients)[INGREDIENT_COUNT]) {
  return ingredients[milk] >= 1 && ingredients[apple] >= 1 &&
         ingredients[egg] >= 1 && ingredients[cacao] >= 1;
}
