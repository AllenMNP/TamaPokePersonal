#pragma once
#include <stdint.h>
#include "rps_sprite.h"

// drawPmdActM centers each full action frame, including transparent padding.
// Align the visible edges (across all frames) instead, so randomly chosen
// species remain separated even when their frame dimensions differ.
inline int16_t daycareFacingCenter(int16_t leftCenter, uint8_t leftFrameWidth,
                                   const RpsBounds &leftBounds, uint8_t rightFrameWidth,
                                   const RpsBounds &rightBounds, uint8_t scale = 2,
                                   uint8_t gap = 5) {
  int16_t leftVisibleEnd = leftCenter - (int16_t)leftFrameWidth * scale / 2 +
                           (int16_t)(leftBounds.right + 1) * scale;
  return leftVisibleEnd + gap + (int16_t)rightFrameWidth * scale / 2 -
         (int16_t)rightBounds.left * scale;
}
