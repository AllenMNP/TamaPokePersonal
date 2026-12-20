#pragma once
#include <stdint.h>

// Bounds of visible pixels across every frame of one PMD action.
struct RpsBounds {
  uint8_t left = 0, right = 0, top = 0, bottom = 0;
  bool valid = false;
  uint8_t width() const { return valid ? right - left + 1 : 0; }
};

inline RpsBounds rpsVisibleBounds(const uint8_t *data, uint8_t w, uint8_t h, uint8_t frames) {
  RpsBounds b;
  if (!data || !w || !h || !frames) return b;
  for (uint8_t f = 0; f < frames; f++) {
    const uint8_t *frame = data + (uint32_t)f * w * h;
    for (uint8_t y = 0; y < h; y++) for (uint8_t x = 0; x < w; x++) {
      if (frame[(uint32_t)y * w + x] == 0xFF) continue;
      if (!b.valid) { b.left = b.right = x; b.top = b.bottom = y; b.valid = true; }
      if (x < b.left) b.left = x;
      if (x > b.right) b.right = x;
      if (y < b.top) b.top = y;
      if (y > b.bottom) b.bottom = y;
    }
  }
  return b;
}

// Same scale for this species' Walk, Attack and Hurt actions. Keep two
// opponents in their 186px-wide halves and away from the option row.
inline uint8_t rpsConsistentScale(uint8_t maxVisibleWidth, uint8_t maxVisibleHeight) {
  uint8_t scale = 3;
  while (scale > 1 && ((uint16_t)maxVisibleWidth * scale > 174 ||
                       (uint16_t)maxVisibleHeight * scale > 190)) scale--;
  return scale;
}
