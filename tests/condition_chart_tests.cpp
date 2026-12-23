#include "condition_chart.h"
#include <cassert>

int main() {
  const uint8_t mudkip[] = {50, 100, 150, 200, 250};
  for (uint8_t i = 0; i < 5; ++i) {
    auto zero = conditionPoint(0, i);
    auto max = conditionPoint(255, i);
    assert(zero.x == CONDITION_CENTER.x && zero.y == CONDITION_CENTER.y);
    assert(max.x == CONDITION_OUTER[i].x && max.y == CONDITION_OUTER[i].y);
    auto preview = conditionPoint(mudkip[i], i);
    assert(preview.x >= (CONDITION_CENTER.x < max.x ? CONDITION_CENTER.x : max.x));
    assert(preview.x <= (CONDITION_CENTER.x > max.x ? CONDITION_CENTER.x : max.x));
    assert(preview.y >= (CONDITION_CENTER.y < max.y ? CONDITION_CENTER.y : max.y));
    assert(preview.y <= (CONDITION_CENTER.y > max.y ? CONDITION_CENTER.y : max.y));
  }
}
