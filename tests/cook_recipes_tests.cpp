#include "cook_recipes.h"
#include <cassert>
#include <cstring>

int main() {
  uint16_t stock[INGREDIENT_COUNT] = {1, 1, 1, 1};
  assert(canCookRecipe(stock));
  for (uint8_t id = 0; id < INGREDIENT_COUNT; ++id) {
    stock[id] = 0;
    assert(canCookRecipe(stock) == (id >= LEGACY_INGREDIENT_COUNT));
    stock[id] = 1;
  }
  assert(COOK_RECIPE_COUNT == 40);
  assert(COOK_CATEGORY_COUNT == 5 && COOK_RECIPES_PER_CATEGORY == 8);
  const uint8_t expected[] = {0, 4, 1, 3, 2};
  const char *flavors[] = {"SPICY", "SOUR", "DRY", "BITTER", "SWEET"};
  for (uint8_t recipe = 0; recipe < COOK_RECIPE_COUNT; ++recipe) {
    uint8_t page = recipe / COOK_RECIPES_PER_CATEGORY;
    assert(COOK_RECIPES[recipe].condition == expected[page]);
    assert(strcmp(COOK_RECIPES[recipe].flavor, flavors[page]) == 0);
    assert(strncmp(COOK_RECIPES[recipe].file, "cook-", 5) == 0);
    assert(COOK_RECIPES[recipe].name[0] != '\0');
  }
  assert(COOK_CONDITION_GAIN == 5);
}
