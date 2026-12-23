#include "cook_recipes.h"
#include <cassert>
#include <cstring>

int main() {
  uint16_t stock[INGREDIENT_COUNT] = {1, 1, 1, 1};
  assert(canCookRecipe(stock));
  for (uint8_t id = 0; id < INGREDIENT_COUNT; ++id) {
    stock[id] = 0;
    assert(!canCookRecipe(stock));
    stock[id] = 1;
  }
  const uint8_t expected[] = {0, 4, 1, 3, 2};
  for (uint8_t recipe = 0; recipe < COOK_RECIPE_COUNT; ++recipe) {
    assert(COOK_RECIPES[recipe].condition == expected[recipe]);
    assert(COOK_RECIPES[recipe].flavor[0] != '\0');
    assert(strncmp(COOK_RECIPES[recipe].file, "cook-", 5) == 0);
  }
  assert(COOK_CONDITION_GAIN == 5);
}
