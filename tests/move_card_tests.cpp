#include "move_card.h"
#include <cassert>
#include <cstring>

int main() {
  assert(MOVE_LIST_BOTTOM < MOVE_KNOWN_TOP);
  assert(MOVE_KNOWN_TOP + MOVE_KNOWN_ROW_STEP + MOVE_KNOWN_ROW_H < 380);
  assert(MOVE_KNOWN_X[0] == MOVE_LIST_X);
  assert(MOVE_KNOWN_X[1] + MOVE_KNOWN_W == MOVE_LIST_X + MOVE_LIST_W);
  assert(MOVE_KNOWN_TOP >= MOVE_LIST_BOTTOM);
  assert(moveListMaxScroll(0) == 0);
  assert(moveListMaxScroll(2) == 0);
  assert(moveListMaxScroll(20) > 0);
  assert(moveListAt(100, MOVE_LIST_TOP, 0, 20) == 0);
  assert(moveListAt(100, MOVE_LIST_TOP + MOVE_LIST_ROW_H, 0, 20) == -1);
  assert(moveListAt(100, MOVE_LIST_BOTTOM, 0, 20) == -1);
  assert(moveListAt(100, MOVE_LIST_TOP + 1, MOVE_LIST_ROW_STEP, 20) == 1);
  assert(moveListAt(100, MOVE_LIST_TOP, -1, 20) == -1);
  for (int slot = 0; slot < 4; ++slot) {
    int x = MOVE_KNOWN_X[slot % 2], y = MOVE_KNOWN_TOP + slot / 2 * MOVE_KNOWN_ROW_STEP;
    assert(moveKnownAt(x, y) == slot);
    assert(moveKnownAt(x + MOVE_KNOWN_W - 1, y + MOVE_KNOWN_ROW_H - 1) == slot);
    assert(moveKnownAt(x, y + MOVE_KNOWN_ROW_H) == -1);
  }
  assert(moveKnownAt(234, MOVE_KNOWN_TOP) == -1);
  assert(moveKnownAt(233, 415) == -1);
  assert(moveModalButtonAt(100, 311) == 0);
  assert(moveModalButtonAt(365, 352) == 1);
  assert(moveModalButtonAt(233, 330) == -1);
  assert(moveModalButtonAt(100, 310) == -1);
  assert(moveDetailBackAt(MOVE_DETAIL_BACK_X, MOVE_MODAL_BUTTON_Y));
  assert(moveDetailBackAt(MOVE_DETAIL_BACK_X + MOVE_DETAIL_BACK_W - 1,
                          MOVE_MODAL_BUTTON_Y + MOVE_MODAL_BUTTON_H - 1));
  assert(!moveDetailBackAt(350, MOVE_MODAL_BUTTON_Y)); // no SELECT on known move
  assert(!moveDetailBackAt(MOVE_DETAIL_BACK_X, MOVE_MODAL_BUTTON_Y - 1));
  char line[MOVE_EFFECT_LINE_CHARS + 1];
  const char *effect = "Enables the user to perform first in the next turn.";
  int next = moveEffectLine(effect, 0, line);
  assert(next > 0 && strlen(line) <= MOVE_EFFECT_LINE_CHARS);
  assert(line[strlen(line) - 1] != ' ');
  int rows = 1;
  while (next >= 0) {
    next = moveEffectLine(effect, next, line);
    assert(strlen(line) <= MOVE_EFFECT_LINE_CHARS);
    ++rows;
  }
  assert(rows <= 3);
}
