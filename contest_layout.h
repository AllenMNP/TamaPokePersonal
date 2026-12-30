#pragma once
#include <stdint.h>
#include "contest_round.h"

// Fixed, read-only prototype: all interactive content stays inside the round
// 466x466 display's central safe area.
static constexpr int16_t CONTEST_CATEGORY_X = 100;
static constexpr int16_t CONTEST_CATEGORY_TOP = 90;
static constexpr int16_t CONTEST_CATEGORY_STEP = 58;
static constexpr int16_t CONTEST_CATEGORY_W = 266;
static constexpr int16_t CONTEST_CATEGORY_H = 50;
inline int8_t contestCategoryAt(int16_t x, int16_t y) {
  if (x < CONTEST_CATEGORY_X || x >= CONTEST_CATEGORY_X + CONTEST_CATEGORY_W ||
      y < CONTEST_CATEGORY_TOP || y >= CONTEST_CATEGORY_TOP + 5 * CONTEST_CATEGORY_STEP) return -1;
  int16_t offset = y - CONTEST_CATEGORY_TOP;
  return offset % CONTEST_CATEGORY_STEP < CONTEST_CATEGORY_H ? offset / CONTEST_CATEGORY_STEP : -1;
}
static constexpr int16_t CONTEST_MOVE_X[2] = {100, 224};
static constexpr int16_t CONTEST_MOVE_Y[2] = {265, 340};
static constexpr int16_t CONTEST_MOVE_W = 116;
static constexpr int16_t CONTEST_MOVE_H = 63;
static constexpr int16_t CONTEST_JUDGE_X[3] = {88, 188, 288};
static constexpr int16_t CONTEST_JUDGE_W = 90;
static constexpr int16_t CONTEST_JUDGE_TOP = 109;
static constexpr int16_t CONTEST_JUDGE_H = 100;
static constexpr int16_t CONTEST_VOLTAGE_MAX = 5;
static constexpr int16_t CONTEST_VOLTAGE_INSET = 14;
static constexpr int16_t CONTEST_VOLTAGE_STEP = 15;
static constexpr int16_t CONTEST_VOLTAGE_RADIUS = 5;

static constexpr int16_t CONTEST_MODAL_X = 76;
static constexpr int16_t CONTEST_MODAL_Y = 105;
static constexpr int16_t CONTEST_MODAL_W = 314;
static constexpr int16_t CONTEST_MODAL_H = 260;
static constexpr int16_t CONTEST_MODAL_BUTTON_Y = CONTEST_MODAL_Y + 206;
static constexpr int16_t CONTEST_MODAL_BUTTON_H = 40;
static constexpr int16_t CONTEST_MODAL_BUTTON_X[4] = {85, 161, 237, 313};
static constexpr int16_t CONTEST_MODAL_BUTTON_W = 68;
static constexpr int16_t CONTEST_LOG_TOP = 104;
static constexpr int16_t CONTEST_LOG_BOTTOM = 375;
static constexpr int16_t CONTEST_LOG_APPEAL_H = 156;
static constexpr int16_t CONTEST_LOG_GAP = 8;
inline int contestLogRowHeight(const ContestRound &round, uint8_t row) {
  if (row >= round.logEventCount()) return 0;
  ContestLogEntry entry = round.logEvent(row);
  if (entry.kind == CONTEST_LOG_APPEAL) return CONTEST_LOG_APPEAL_H;
  if (entry.kind == CONTEST_LOG_VOLTAGE) return 84;
  if (entry.kind == CONTEST_LOG_CHANGE) return 84;
  if (entry.kind == CONTEST_LOG_EFFECT) return 146; // two-line heading + three size-2 effect lines
  uint8_t judge = entry.judge;
  if (judge >= 3) return 0;
  int recipients = 0;
  for (const ContestEvent &event : round.events)
    if (event.moveId && event.judge == judge && event.judgeBonus) ++recipients;
  // Heading at +11; recipient lines at +40, +70. Keep bottom padding.
  return 54 + recipients * 30;
}
inline int contestLogRowOffset(const ContestRound &round, uint8_t row) {
  int offset = 0;
  for (uint8_t i = 0; i < row && i < round.logEventCount(); ++i)
    offset += contestLogRowHeight(round, i) + CONTEST_LOG_GAP;
  return offset;
}
inline int contestLogMaxScroll(const ContestRound &round) {
  int count = round.visibleEvents;
  if (count > round.logEventCount()) count = round.logEventCount();
  int height = count ? contestLogRowOffset(round, count - 1) +
                       contestLogRowHeight(round, count - 1) : 0;
  int viewport = CONTEST_LOG_BOTTOM - CONTEST_LOG_TOP;
  return height > viewport ? height - viewport : 0;
}
static constexpr int16_t CONTEST_ACTION_X = 141;
static constexpr int16_t CONTEST_ACTION_Y = 385;
static constexpr int16_t CONTEST_ACTION_W = 184;
static constexpr int16_t CONTEST_ACTION_H = 44;
inline bool contestActionAt(int16_t x, int16_t y) {
  return x >= CONTEST_ACTION_X && x < CONTEST_ACTION_X + CONTEST_ACTION_W &&
         y >= CONTEST_ACTION_Y && y < CONTEST_ACTION_Y + CONTEST_ACTION_H;
}
// 0 = outside buttons; 1 = BACK; 2/3/4 = Judge 1/2/3.
inline int8_t contestModalActionAt(int16_t x, int16_t y) {
  if (y < CONTEST_MODAL_BUTTON_Y || y >= CONTEST_MODAL_BUTTON_Y + CONTEST_MODAL_BUTTON_H)
    return 0;
  for (uint8_t i = 0; i < 4; ++i)
    if (x >= CONTEST_MODAL_BUTTON_X[i] && x < CONTEST_MODAL_BUTTON_X[i] + CONTEST_MODAL_BUTTON_W)
      return i + 1;
  return 0;
}
// Match the drawn 2x2 tiles exactly; gaps are not moves.
inline int8_t contestMoveAt(int16_t x, int16_t y) {
  for (uint8_t row = 0; row < 2; ++row)
    for (uint8_t col = 0; col < 2; ++col)
      if (x >= CONTEST_MOVE_X[col] && x < CONTEST_MOVE_X[col] + CONTEST_MOVE_W &&
          y >= CONTEST_MOVE_Y[row] && y < CONTEST_MOVE_Y[row] + CONTEST_MOVE_H)
        return row * 2 + col;
  return -1;
}
