#include "rest_standby.h"
#include <cassert>
#include <cstring>

int main() {
  char clock[8] = {}, date[12] = {};
  assert(!restStandbyDateTime(0, clock, sizeof(clock), date, sizeof(date)));
  // Jan 1, 2026 02:22:28 UTC; seconds and weekday do not appear on screen.
  assert(restStandbyDateTime(1767234148UL, clock, sizeof(clock), date, sizeof(date)));
  assert(strcmp(clock, "02:22") == 0);
  assert(strcmp(date, "2026-01-01") == 0);
}
