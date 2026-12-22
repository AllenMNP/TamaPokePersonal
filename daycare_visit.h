#pragma once
#include <stdint.h>

// One-shot Daycare entrance. Positions are in display pixels, anchored at feet.
// Unsigned subtraction keeps the timeline correct across millis() rollover.
enum DaycareVisitPhase : uint8_t { DAYCARE_APPROACH, DAYCARE_HOP, DAYCARE_WAIT };
struct DaycareVisitPose {
  int16_t x;
  int16_t groundY;
  DaycareVisitPhase phase;
  uint32_t phaseMs;
};

inline DaycareVisitPose daycareVisitPose(uint32_t now, uint32_t startedAt, uint32_t hopMs) {
  const uint32_t elapsed = now - startedAt;
  if (elapsed < 4000) {
    return {231, (int16_t)(500 - (int32_t)elapsed * 165 / 4000),
            DAYCARE_APPROACH, elapsed};
  }
  if (elapsed < 5000) {
    const uint32_t t = elapsed - 4000;
    return {231, (int16_t)(335 - (int32_t)t * 25 / 1000),
            DAYCARE_APPROACH, elapsed};
  }
  if (elapsed < 6000 && elapsed - 5000 < hopMs)
    return {231, 310, DAYCARE_HOP, elapsed - 5000};
  return {231, 310, DAYCARE_WAIT, elapsed - 5000};
}
