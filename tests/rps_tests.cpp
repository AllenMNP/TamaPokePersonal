#include "../rps_game.h"
#include <cassert>

int main() {
  for (uint8_t move = 0; move < 3; ++move) {
    assert(rpsOutcome(move, move) == 0);
    assert(rpsOutcome(move, (move + 2) % 3) == 1);
    assert(rpsOutcome(move, (move + 1) % 3) == -1);
  }
  assert(!rpsFinished(1, 1));
  assert(!rpsFinished(1, 0));
  assert(rpsFinished(2, 1));
  assert(rpsFinished(0, 2));
}
