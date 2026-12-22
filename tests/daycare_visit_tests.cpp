#include "daycare_visit.h"
#include "daycare_selection.h"
#include <cassert>
#include <cstdint>

int main() {
  assert(!daycareEligibleDex(0) && !daycareEligibleDex(DEX_COUNT + 1));
  assert(daycareEligibleDex(1));
  assert(!daycareEligibleDex(385)); // Jirachi
  for (uint16_t dex = 1; dex <= DEX_COUNT; ++dex)
    assert(daycareEligibleDex(dex) == (DEX_TBL[dex].rarity != R_LEGENDARIO));
  const uint32_t start = 1000;
  auto enter = daycareVisitPose(start, start, 500);
  assert(enter.phase == DAYCARE_APPROACH && enter.x == 231 && enter.groundY == 500);
  auto bridge = daycareVisitPose(start + 4000, start, 500);
  assert(bridge.phase == DAYCARE_APPROACH && bridge.x == 231 && bridge.groundY == 335);
  auto lateApproach = daycareVisitPose(start + 4500, start, 500);
  assert(lateApproach.phase == DAYCARE_APPROACH && lateApproach.x == 231);
  auto hop = daycareVisitPose(start + 5000, start, 500);
  assert(hop.phase == DAYCARE_HOP && hop.x == 231 && hop.groundY == 310);
  assert(daycareVisitPose(start + 5499, start, 500).phase == DAYCARE_HOP);
  assert(daycareVisitPose(start + 5500, start, 500).phase == DAYCARE_WAIT);
  auto settled = daycareVisitPose(start + 6000, start, 500);
  assert(settled.phase == DAYCARE_WAIT && settled.x == 231 && settled.groundY == 310);
  assert(daycareVisitPose(start + 5000, start, 0).phase == DAYCARE_WAIT); // missing Hop
  // millis rollover must not restart the entrance.
  const uint32_t wrappedStart = UINT32_MAX - 2000;
  assert(daycareVisitPose(wrappedStart + 5000, wrappedStart, 500).phase == DAYCARE_HOP);
}
