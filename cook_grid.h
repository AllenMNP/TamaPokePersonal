#pragma once
#include <stdint.h>

constexpr uint8_t COOK_GRID_PER_PAGE = 8;
constexpr uint8_t COOK_GRID_PAGE_COUNT = 5;
constexpr int16_t COOK_GRID_X[2] = {86, 240};
constexpr int16_t COOK_GRID_TOP = 103;
constexpr int16_t COOK_GRID_BOTTOM = 359;
constexpr int16_t COOK_GRID_ROW_STEP = 133;
constexpr int16_t COOK_GRID_W = 140;
constexpr int16_t COOK_GRID_H = 122;
constexpr int16_t COOK_GRID_MAX_SCROLL =
    (COOK_GRID_PER_PAGE / 2 - 1) * COOK_GRID_ROW_STEP + COOK_GRID_H -
    (COOK_GRID_BOTTOM - COOK_GRID_TOP);

inline int8_t cookGridRecipeAt(int16_t x, int16_t y, uint8_t page, uint8_t count,
                               int16_t scroll = 0) {
  if (page >= COOK_GRID_PAGE_COUNT || y < COOK_GRID_TOP || y >= COOK_GRID_BOTTOM ||
      scroll < 0 || scroll > COOK_GRID_MAX_SCROLL) return -1;
  int16_t contentY = y - COOK_GRID_TOP + scroll;
  uint8_t row = contentY / COOK_GRID_ROW_STEP;
  if (row >= COOK_GRID_PER_PAGE / 2 || contentY % COOK_GRID_ROW_STEP >= COOK_GRID_H)
    return -1;
  for (uint8_t col = 0; col < 2; ++col) {
    if (x < COOK_GRID_X[col] || x >= COOK_GRID_X[col] + COOK_GRID_W) continue;
    uint8_t index = page * COOK_GRID_PER_PAGE + row * 2 + col;
    return index < count ? index : -1;
  }
  return -1;
}
