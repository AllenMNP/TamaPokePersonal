#pragma once
#include <stdint.h>

static constexpr int16_t MOVE_LIST_TOP = 102;
static constexpr int16_t MOVE_LIST_BOTTOM = 268;
static constexpr int16_t MOVE_LIST_ROW_STEP = 43;
static constexpr int16_t MOVE_LIST_ROW_H = 38;
static constexpr int16_t MOVE_KNOWN_TOP = 278;
static constexpr int16_t MOVE_KNOWN_ROW_STEP = 47;
static constexpr int16_t MOVE_KNOWN_ROW_H = 43;
static constexpr int16_t MOVE_KNOWN_X[2] = {87, 239};
static constexpr int16_t MOVE_KNOWN_W = 140;
static constexpr int16_t MOVE_LIST_X = 87;
static constexpr int16_t MOVE_LIST_W = 292;
static constexpr int16_t MOVE_MODAL_X = 74;
static constexpr int16_t MOVE_MODAL_Y = 104;
static constexpr int16_t MOVE_MODAL_W = 318;
static constexpr int16_t MOVE_MODAL_H = 265;
static constexpr int16_t MOVE_DETAIL_BACK_X = 155;
static constexpr int16_t MOVE_DETAIL_BACK_W = 156;
static constexpr int16_t MOVE_MODAL_BUTTON_Y = 311;
static constexpr int16_t MOVE_MODAL_BUTTON_H = 42;
static constexpr int MOVE_EFFECT_LINE_CHARS = 22; // size-2 text, 264 px within 318px modal

// Wrap at words, never split a word; returns the next offset or -1 at end.
inline int moveEffectLine(const char *text, int offset, char (&line)[MOVE_EFFECT_LINE_CHARS + 1]) {
  if (!text || !text[offset]) { line[0] = 0; return -1; }
  int length = 0;
  int lastSpace = -1;
  while (text[offset + length] && length < MOVE_EFFECT_LINE_CHARS) {
    if (text[offset + length] == ' ') lastSpace = length;
    ++length;
  }
  if (text[offset + length] && lastSpace > 0) length = lastSpace;
  for (int i = 0; i < length; ++i) line[i] = text[offset + i];
  line[length] = 0;
  offset += length;
  while (text[offset] == ' ') ++offset;
  return text[offset] ? offset : -1;
}

inline bool moveDetailBackAt(int x, int y) {
  return x >= MOVE_DETAIL_BACK_X && x < MOVE_DETAIL_BACK_X + MOVE_DETAIL_BACK_W &&
         y >= MOVE_MODAL_BUTTON_Y && y < MOVE_MODAL_BUTTON_Y + MOVE_MODAL_BUTTON_H;
}

inline int moveListMaxScroll(int count) {
  int height = count ? (count - 1) * MOVE_LIST_ROW_STEP + MOVE_LIST_ROW_H : 0;
  return height > MOVE_LIST_BOTTOM - MOVE_LIST_TOP ?
         height - (MOVE_LIST_BOTTOM - MOVE_LIST_TOP) : 0;
}
inline int moveListAt(int x, int y, int scroll, int count) {
  if (x < MOVE_LIST_X || x >= MOVE_LIST_X + MOVE_LIST_W || y < MOVE_LIST_TOP || y >= MOVE_LIST_BOTTOM ||
      scroll < 0 || scroll > moveListMaxScroll(count)) return -1;
  int content = y - MOVE_LIST_TOP + scroll;
  int slot = content / MOVE_LIST_ROW_STEP;
  return slot < count && content % MOVE_LIST_ROW_STEP < MOVE_LIST_ROW_H ? slot : -1;
}
inline int moveKnownAt(int x, int y) {
  if (y < MOVE_KNOWN_TOP || y >= MOVE_KNOWN_TOP + 2 * MOVE_KNOWN_ROW_STEP) return -1;
  int relative = y - MOVE_KNOWN_TOP;
  if (relative % MOVE_KNOWN_ROW_STEP >= MOVE_KNOWN_ROW_H) return -1;
  for (int col = 0; col < 2; ++col)
    if (x >= MOVE_KNOWN_X[col] && x < MOVE_KNOWN_X[col] + MOVE_KNOWN_W)
      return (relative / MOVE_KNOWN_ROW_STEP) * 2 + col;
  return -1;
}
// Modal buttons (both details and final confirmation): left BACK, right SELECT/REPLACE.
inline int moveModalButtonAt(int x, int y) {
  if (y < 311 || y >= 353) return -1;
  if (x >= 100 && x < 223) return 0;
  if (x >= 243 && x < 366) return 1;
  return -1;
}
