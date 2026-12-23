#include "berry_flavors.h"
#include <cassert>

int main() {
  assert(berryFlavorChoice(cheri, 55) == 0); // Cool
  assert(berryFlavorChoice(pecha, 99) == 2); // Cute
  assert(berryFlavorChoice(rawst, 5) == 3); // Smart
  assert(berryFlavorChoice(yache, 0) == 1); // Beauty
  assert(berryFlavorChoice(yache, 1) == 4); // Tough
  assert(berryFlavorChoice(oran, 0) == 0);
  assert(berryFlavorChoice(oran, 1) == 1);
  assert(berryFlavorChoice(oran, 2) == 2);
  assert(berryFlavorChoice(oran, 3) == 3);
  assert(berryFlavorChoice(oran, 4) == 4);
  assert(berryFlavorChoice(verybigmago, 0) == 5);
  assert(berryFlavorChoice(BERRY_COUNT, 0) == 5);
  // Every berry in the player's inventory has at least one eligible flavor.
  for (uint8_t id = 0; id < STANDARD_BERRY_COUNT; ++id) {
    assert(BERRY_FLAVOR_MASK[id] != 0);
    for (uint8_t roll = 0; roll < 20; ++roll)
      assert(BERRY_FLAVOR_MASK[id] & (1u << berryFlavorChoice(id, roll)));
  }
}
