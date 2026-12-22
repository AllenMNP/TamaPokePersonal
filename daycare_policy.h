#pragma once
#include <stdint.h>

constexpr uint16_t DAYCARE_COST = 10;
// The RTC stores local wall time as an epoch; no valid RTC means no paid stay.
inline uint32_t daycareClosingEpoch(uint32_t now) {
  if (!now) return 0;
  uint32_t close = (now / 86400UL) * 86400UL + 20UL * 3600UL;
  return now < close ? close : 0;
}
inline bool daycareProtected(uint32_t now, uint32_t end) {
  return now && end && now < end;
}
