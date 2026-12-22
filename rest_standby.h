#pragma once
#include <stdint.h>
#include <stdio.h>
#include <time.h>

// The device RTC stores local wall-clock fields in epoch form (no timezone sync).
// Keep formatting independent of firmware UI for native regression tests.
inline bool restStandbyDateTime(uint32_t epoch, char *clock, size_t clockSize,
                                char *date, size_t dateSize) {
  if (!epoch || !clock || !date || clockSize < 6 || dateSize < 11) return false;
  time_t value = epoch;
  struct tm broken = {};
  if (!gmtime_r(&value, &broken)) return false;
  snprintf(clock, clockSize, "%02d:%02d", broken.tm_hour, broken.tm_min);
  snprintf(date, dateSize, "%04d-%02d-%02d", broken.tm_year + 1900,
           broken.tm_mon + 1, broken.tm_mday);
  return true;
}
