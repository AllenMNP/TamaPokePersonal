#pragma once
#include <stdint.h>

struct ConditionPoint { int16_t x, y; };
// Clockwise: Cool, Beauty, Cute, Smart, Tough. Full-scale outer vertices.
constexpr ConditionPoint CONDITION_OUTER[5] = {
  {233, 115}, {324, 172}, {290, 272}, {176, 272}, {142, 172}
};
constexpr ConditionPoint CONDITION_CENTER = {233, 189};
inline ConditionPoint conditionPoint(uint8_t stat, uint8_t index) {
  if (index >= 5) return CONDITION_CENTER;
  const ConditionPoint outer = CONDITION_OUTER[index];
  return {(int16_t)(CONDITION_CENTER.x +
                    ((int32_t)outer.x - CONDITION_CENTER.x) * stat / 255),
          (int16_t)(CONDITION_CENTER.y +
                    ((int32_t)outer.y - CONDITION_CENTER.y) * stat / 255)};
}
