#pragma once
#include <stdint.h>

constexpr uint8_t SLEEP_RECIPE_COUNT = 4;
struct SleepRecipeInfo { const char *name; const char *file; };
static const SleepRecipeInfo SLEEP_RECIPES[SLEEP_RECIPE_COUNT] = {
  {"Bean Ham Salad", "sleep-bean-ham.rgb565"},
  {"Fancy Apple Juice", "sleep-apple-juice.rgb565"},
  {"Lucky Chant Apple Pie", "sleep-apple-pie.rgb565"},
  {"Moomoo Caprese Salad", "sleep-moomoo-caprese.rgb565"}
};
