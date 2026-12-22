#include "../inventory_list.h"
#include <cassert>
#include <cstdint>

int main() {
  uint16_t counts[BERRY_COUNT] = {};
  uint8_t ids[BERRY_COUNT] = {};
  assert(ownedBerryIds(counts, ids) == 0);
  assert(berryMaxScroll(0, 286, 94, 80) == 0);
  counts[oran] = 3;
  counts[verybigmago] = 65535;
  assert(ownedBerryIds(counts, ids) == 2);
  assert(ids[0] == oran && ids[1] == verybigmago);
  assert(berryMaxScroll(2, 286, 94, 80) == 0);
  for (uint8_t i = 0; i < BERRY_COUNT; ++i) counts[i] = i + 1;
  assert(ownedBerryIds(counts, ids) == BERRY_COUNT);
  for (uint8_t i = 0; i < BERRY_COUNT; ++i) assert(ids[i] == i);
  assert(berryMaxScroll(3, 286, 94, 80) == 0);
  assert(berryMaxScroll(4, 286, 94, 80) == 76);
  assert(berryMaxScroll(BERRY_COUNT, 286, 94, 80) == 1486);
  counts[1] = 0;
  counts[2] = 0;
  assert(ownedBerryIds(counts, ids) == BERRY_COUNT - 2);
  assert(ids[0] == 0 && ids[1] == 3 && ids[2] == 4);
}
