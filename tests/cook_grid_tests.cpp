#include "cook_grid.h"
#include "cook_recipes.h"
#include <cassert>

int main() {
  assert(COOK_GRID_PAGE_COUNT == COOK_CATEGORY_COUNT);
  assert(COOK_GRID_PER_PAGE == COOK_RECIPES_PER_CATEGORY);
  assert(COOK_GRID_MAX_SCROLL > 0);
  for (uint8_t page = 0; page < COOK_GRID_PAGE_COUNT; ++page) {
    for (uint8_t slot = 0; slot < COOK_GRID_PER_PAGE; ++slot) {
      int16_t x = COOK_GRID_X[slot % 2] + 4;
      int16_t y = COOK_GRID_TOP + (slot / 2) * COOK_GRID_ROW_STEP + 4;
      int16_t scroll = y >= COOK_GRID_BOTTOM ? COOK_GRID_MAX_SCROLL : 0;
      assert(cookGridRecipeAt(x, y - scroll, page, COOK_RECIPE_COUNT, scroll) ==
             page * COOK_GRID_PER_PAGE + slot);
    }
  }
  assert(cookGridRecipeAt(90, 105, COOK_GRID_PAGE_COUNT, COOK_RECIPE_COUNT) == -1);
  assert(cookGridRecipeAt(85, 105, 0, COOK_RECIPE_COUNT) == -1);
  assert(cookGridRecipeAt(230, 105, 0, COOK_RECIPE_COUNT) == -1); // column gap
  assert(cookGridRecipeAt(90, 226, 0, COOK_RECIPE_COUNT) == -1); // row gap
  assert(cookGridRecipeAt(90, COOK_GRID_BOTTOM, 0, COOK_RECIPE_COUNT) == -1);
  assert(cookGridRecipeAt(90, 105, 0, COOK_RECIPE_COUNT, -1) == -1);
  assert(cookGridRecipeAt(90, 105, 0, COOK_RECIPE_COUNT, COOK_GRID_MAX_SCROLL + 1) == -1);
  assert(cookGridRecipeAt(90, 105, 0, 0) == -1);
}
