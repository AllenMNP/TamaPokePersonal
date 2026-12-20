#include "../rps_sprite.h"
#include <cassert>
#include <vector>

int main() {
  // A padded Attack canvas must not make the visible Pokémon smaller.
  std::vector<uint8_t> attack(72 * 88 * 2, 0xFF);
  for (int frame = 0; frame < 2; frame++)
    for (int y = 16; y < 53; y++) for (int x = 18; x < 55; x++)
      attack[frame * 72 * 88 + y * 72 + x] = 0;
  RpsBounds b = rpsVisibleBounds(attack.data(), 72, 88, 2);
  assert(b.valid && b.left == 18 && b.right == 54 && b.top == 16 && b.bottom == 52);
  assert(rpsConsistentScale(b.width(), b.bottom - b.top + 1) == 3);
  assert(rpsConsistentScale(70, 80) == 2); // only large visible art is scaled down
  assert(!rpsVisibleBounds(nullptr, 72, 88, 2).valid);
}
