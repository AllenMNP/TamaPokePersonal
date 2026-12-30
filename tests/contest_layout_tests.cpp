#include "contest_layout.h"
#include <cassert>

int main() {
  for (int category = 0; category < 5; ++category) {
    int y = CONTEST_CATEGORY_TOP + category * CONTEST_CATEGORY_STEP;
    assert(contestCategoryAt(CONTEST_CATEGORY_X, y) == category);
    assert(contestCategoryAt(CONTEST_CATEGORY_X + CONTEST_CATEGORY_W - 1,
                             y + CONTEST_CATEGORY_H - 1) == category);
    assert(contestCategoryAt(CONTEST_CATEGORY_X, y + CONTEST_CATEGORY_H) == -1);
  }
  assert(contestCategoryAt(168, 405) == -1);
  assert(CONTEST_CATEGORY_TOP + 4 * CONTEST_CATEGORY_STEP + CONTEST_CATEGORY_H < 405);
  assert(CONTEST_VOLTAGE_MAX == 5);
  assert(CONTEST_JUDGE_TOP >= 95);
  assert(CONTEST_JUDGE_TOP + CONTEST_JUDGE_H < CONTEST_MOVE_Y[0]);
  for (int i = 0; i < 3; ++i) {
    int x = CONTEST_JUDGE_X[i];
    assert(x >= 85 && x + CONTEST_JUDGE_W <= 380);
    assert(x + CONTEST_VOLTAGE_INSET - CONTEST_VOLTAGE_RADIUS >= x);
    assert(x + CONTEST_VOLTAGE_INSET + 4 * CONTEST_VOLTAGE_STEP +
           CONTEST_VOLTAGE_RADIUS < x + CONTEST_JUDGE_W);
    if (i) assert(CONTEST_JUDGE_X[i - 1] + CONTEST_JUDGE_W < x);
  }
  assert(CONTEST_MOVE_Y[0] + CONTEST_MOVE_H < CONTEST_MOVE_Y[1]);
  assert(CONTEST_MOVE_Y[1] + CONTEST_MOVE_H < 405);
  assert(CONTEST_LOG_TOP >= 90 && CONTEST_LOG_BOTTOM < CONTEST_ACTION_Y);
  ContestRound log;
  log.events[0] = {33, 1, 0, 2, 0, 0, 1};
  log.events[1] = {45, 1, 0, 2, 0, 1, 2};
  log.events[2] = {33, 1, 1, 3, 0, 0, 1};
  log.phase = CONTEST_LOG;
  assert(log.logEventCount() == 5);
  assert(contestLogRowHeight(log, 0) == CONTEST_LOG_APPEAL_H);
  // Effect description uses three size-2 lines below the two-line heading.
  assert(73 + 2 * 22 + 16 < 146);
  log.events[0].effectId = 4;
  assert(log.logEvent(1).kind == CONTEST_LOG_EFFECT);
  assert(contestLogRowHeight(log, 1) == 146);
  log.events[0].effectId = 0;
  assert(contestLogRowHeight(log, 3) == 84);  // solo Judge 2
  assert(contestLogRowHeight(log, 4) == 114); // Judge 1 rewards the pair
  assert(contestLogRowOffset(log, 3) == 3 * (CONTEST_LOG_APPEAL_H + CONTEST_LOG_GAP));
  assert(contestLogRowOffset(log, 4) == contestLogRowOffset(log, 3) + 84 + CONTEST_LOG_GAP);
  log.visibleEvents = 1;
  assert(contestLogMaxScroll(log) == 0);
  log.visibleEvents = 3;
  assert(contestLogMaxScroll(log) == contestLogRowOffset(log, 2) +
                                     CONTEST_LOG_APPEAL_H - (CONTEST_LOG_BOTTOM - CONTEST_LOG_TOP));
  log.visibleEvents = 5;
  assert(contestLogMaxScroll(log) == contestLogRowOffset(log, 4) + 114 -
                                     (CONTEST_LOG_BOTTOM - CONTEST_LOG_TOP));
  // Fifth-pip award follows its Voltage-change card, both before the next appeal.
  log.events[0].changes[0] = {0, 4, 5};
  log.events[0].changes[1] = {0, 5, 0};
  log.events[0].changeCount = 2;
  log.events[0].voltageBonus = 5;
  assert(log.logEventCount() == 8);
  assert(log.logEvent(1).kind == CONTEST_LOG_CHANGE);
  assert(contestLogRowHeight(log, 1) == 84);
  assert(log.logEvent(2).kind == CONTEST_LOG_VOLTAGE);
  assert(contestLogRowHeight(log, 2) == 84);
  assert(log.logEvent(3).kind == CONTEST_LOG_CHANGE); // reset to zero
  assert(log.logEvent(4).kind == CONTEST_LOG_APPEAL);
  assert(contestLogRowOffset(log, 4) == CONTEST_LOG_APPEAL_H + CONTEST_LOG_GAP + 3 * (84 + CONTEST_LOG_GAP));
  assert(CONTEST_ACTION_Y >= 106 + 2 * 92 + 80);
  assert(CONTEST_ACTION_Y + CONTEST_ACTION_H < 435);
  assert(contestActionAt(CONTEST_ACTION_X, CONTEST_ACTION_Y));
  assert(contestActionAt(CONTEST_ACTION_X + CONTEST_ACTION_W - 1,
                         CONTEST_ACTION_Y + CONTEST_ACTION_H - 1));
  assert(!contestActionAt(CONTEST_ACTION_X - 1, CONTEST_ACTION_Y));
  assert(!contestActionAt(CONTEST_ACTION_X, CONTEST_ACTION_Y - 1));
  // Bottom button corners remain within the 466px circular screen.
  int dx = 233 - CONTEST_ACTION_X;
  int dy = CONTEST_ACTION_Y + CONTEST_ACTION_H - 233;
  assert(dx * dx + dy * dy < 233 * 233);
  for (int slot = 0; slot < 4; ++slot) {
    int x = CONTEST_MOVE_X[slot % 2], y = CONTEST_MOVE_Y[slot / 2];
    assert(contestMoveAt(x, y) == slot);
    assert(contestMoveAt(x + CONTEST_MOVE_W - 1, y + CONTEST_MOVE_H - 1) == slot);
    assert(contestMoveAt(x + CONTEST_MOVE_W, y) == -1);
  }
  assert(contestMoveAt(0, 0) == -1);
  assert(CONTEST_MODAL_X >= 70 && CONTEST_MODAL_X + CONTEST_MODAL_W <= 396);
  assert(CONTEST_MODAL_Y >= 85 && CONTEST_MODAL_Y + CONTEST_MODAL_H < 390);
  assert(CONTEST_MODAL_BUTTON_Y > CONTEST_MODAL_Y + 109 + 2 * 32 + 16);
  assert(CONTEST_MODAL_BUTTON_Y + CONTEST_MODAL_BUTTON_H < CONTEST_MODAL_Y + CONTEST_MODAL_H);
  for (int i = 0; i < 4; ++i) {
    int x = CONTEST_MODAL_BUTTON_X[i];
    assert(x >= CONTEST_MODAL_X && x + CONTEST_MODAL_BUTTON_W <= CONTEST_MODAL_X + CONTEST_MODAL_W);
    assert(contestModalActionAt(x, CONTEST_MODAL_BUTTON_Y) == i + 1);
    assert(contestModalActionAt(x + CONTEST_MODAL_BUTTON_W - 1,
                                CONTEST_MODAL_BUTTON_Y + CONTEST_MODAL_BUTTON_H - 1) == i + 1);
    assert(contestModalActionAt(x + CONTEST_MODAL_BUTTON_W, CONTEST_MODAL_BUTTON_Y) == 0);
  }
  assert(contestModalActionAt(CONTEST_MODAL_BUTTON_X[1], CONTEST_MODAL_BUTTON_Y - 1) == 0);
  assert(contestModalActionAt(CONTEST_MOVE_X[0], CONTEST_MOVE_Y[0]) == 0);
}
