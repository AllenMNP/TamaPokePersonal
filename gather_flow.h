#pragma once
#include <stdint.h>
#include "berry_catalog.h"

// The preview journey is elapsed-time based so slow frames do not extend it.
#define GATHER_DURATION_MS 20000UL
#define GATHER_WALK_IN_MS 6500UL
#define GATHER_HOP_MS 750UL
#define GATHER_HOP1_END_MS (GATHER_WALK_IN_MS + GATHER_HOP_MS)
#define GATHER_WALK_LEFT_END_MS 8750UL
#define GATHER_HOP2_END_MS (GATHER_WALK_LEFT_END_MS + GATHER_HOP_MS)
#define GATHER_WALK_RIGHT_END_MS 11800UL
#define GATHER_HOP3_END_MS (GATHER_WALK_RIGHT_END_MS + GATHER_HOP_MS)
#define GATHER_REWARD_SLOTS 9

enum GatherPhase : uint8_t {
  GATHER_WALK_IN, GATHER_HOP1, GATHER_WALK_LEFT, GATHER_HOP2,
  GATHER_WALK_RIGHT, GATHER_HOP3, GATHER_WALK_OUT, GATHER_DONE
};

inline GatherPhase gatherPhase(uint32_t elapsed) {
  if (elapsed < GATHER_WALK_IN_MS) return GATHER_WALK_IN;
  if (elapsed < GATHER_HOP1_END_MS) return GATHER_HOP1;
  if (elapsed < GATHER_WALK_LEFT_END_MS) return GATHER_WALK_LEFT;
  if (elapsed < GATHER_HOP2_END_MS) return GATHER_HOP2;
  if (elapsed < GATHER_WALK_RIGHT_END_MS) return GATHER_WALK_RIGHT;
  if (elapsed < GATHER_HOP3_END_MS) return GATHER_HOP3;
  if (elapsed < GATHER_DURATION_MS) return GATHER_WALK_OUT;
  return GATHER_DONE;
}

inline uint32_t gatherHopStart(GatherPhase phase) {
  if (phase == GATHER_HOP1) return GATHER_WALK_IN_MS;
  if (phase == GATHER_HOP2) return GATHER_WALK_LEFT_END_MS;
  return GATHER_WALK_RIGHT_END_MS; // GATHER_HOP3
}

inline int16_t gatherMove(int startX, int endX, uint32_t elapsed,
                          uint32_t startMs, uint32_t endMs) {
  // Use signed arithmetic: leftward travel has a negative delta, and mixing
  // it with unsigned elapsed time wraps the position far off-screen.
  return (int16_t)(startX + ((int32_t)(endX - startX) * (int32_t)(elapsed - startMs)) /
                            (int32_t)(endMs - startMs));
}

// Start just outside the display; with 2x PMD art the first pixels appear
// shortly after departure, rather than spending several seconds off-screen.
inline int16_t gatherPetX(uint32_t elapsed) {
  switch (gatherPhase(elapsed)) {
    case GATHER_WALK_IN: return gatherMove(-90, 233, elapsed, 0, GATHER_WALK_IN_MS);
    case GATHER_HOP1: return 233;
    case GATHER_WALK_LEFT: return gatherMove(233, 160, elapsed, GATHER_HOP1_END_MS, GATHER_WALK_LEFT_END_MS);
    case GATHER_HOP2: return 160;
    case GATHER_WALK_RIGHT: return gatherMove(160, 306, elapsed, GATHER_HOP2_END_MS, GATHER_WALK_RIGHT_END_MS);
    case GATHER_HOP3: return 306;
    case GATHER_WALK_OUT: return gatherMove(306, -90, elapsed, GATHER_HOP3_END_MS, GATHER_DURATION_MS);
    default: return -90;
  }
}

// Minimum one berry. Each of the eight extra chances is independent (50%).
// Pack successful rolls at the front so empty cells never separate rewards;
// duplicates are allowed and 255 marks unused slots at the end.
template <typename Roll>
inline void rollGatherRewards(uint8_t (&slots)[GATHER_REWARD_SLOTS], Roll roll) {
  for (uint8_t &slot : slots) slot = 255;
  uint8_t count = 0;
  slots[count++] = (uint8_t)roll(3);
  for (uint8_t chance = 1; chance < GATHER_REWARD_SLOTS; ++chance)
    if (roll(100) < 50) slots[count++] = (uint8_t)roll(3);
}

// Resolve the same slots used by the results screen to persistent berry IDs.
// The reward list is packed and 255 marks the first unused slot.
inline uint8_t gatherEarnedBerries(const uint8_t (&slots)[GATHER_REWARD_SLOTS],
                                   const uint8_t (&choices)[3],
                                   uint8_t (&earned)[GATHER_REWARD_SLOTS]) {
  uint8_t count = 0;
  for (uint8_t slot : slots) {
    if (slot == 255) break;
    if (slot < 3 && choices[slot] < BERRY_COUNT) earned[count++] = choices[slot];
  }
  return count;
}
