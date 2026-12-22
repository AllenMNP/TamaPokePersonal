#include "../gather_flow.h"
#include "../berry_catalog.h"
#include <cassert>
#include <cstdint>

int main() {
  assert(GATHER_DURATION_MS == 20000UL);
  assert(GATHER_WALK_IN_MS == 6500UL);
  assert(gatherPhase(0) == GATHER_WALK_IN);
  assert(gatherPetX(0) == -90);
  assert(gatherPetX(1200) > -40); // appears promptly after starting
  assert(gatherPhase(GATHER_WALK_IN_MS) == GATHER_HOP1);
  assert(gatherPetX(GATHER_WALK_IN_MS) == 233);
  assert(gatherPhase(GATHER_HOP1_END_MS) == GATHER_WALK_LEFT);
  assert(gatherPetX((GATHER_HOP1_END_MS + GATHER_WALK_LEFT_END_MS) / 2) >= 196);
  assert(gatherPetX((GATHER_HOP1_END_MS + GATHER_WALK_LEFT_END_MS) / 2) <= 197);
  assert(gatherPetX(GATHER_WALK_LEFT_END_MS) == 160);
  assert(gatherPhase(GATHER_WALK_LEFT_END_MS) == GATHER_HOP2);
  assert(gatherHopStart(GATHER_HOP2) == GATHER_WALK_LEFT_END_MS);
  assert(gatherPhase(GATHER_HOP2_END_MS) == GATHER_WALK_RIGHT);
  assert(gatherPetX(GATHER_WALK_RIGHT_END_MS) == 306);
  assert(gatherPhase(GATHER_WALK_RIGHT_END_MS) == GATHER_HOP3);
  assert(gatherHopStart(GATHER_HOP3) == GATHER_WALK_RIGHT_END_MS);
  assert(gatherPhase(GATHER_HOP3_END_MS) == GATHER_WALK_OUT);
  assert(gatherPetX((GATHER_HOP3_END_MS + GATHER_DURATION_MS) / 2) == 108);
  assert(gatherPhase(GATHER_DURATION_MS) == GATHER_DONE);
  assert(gatherPetX(GATHER_DURATION_MS) == -90);

  assert(STANDARD_BERRY_COUNT == 18);
  assert(BERRY_COUNT == 19);
  assert(BERRY_NAMES[oran][0] == 'o');
  assert(BERRY_NAMES[belue][0] == 'b');
  const uint8_t expected[7][3] = {
    {oran, pecha, cheri}, {pamtre, oran, pecha}, {chesto, lum, yache},
    {grepa, bluk, belue}, {durin, mago, cheri},
    {rawst, persim, wiki}, {leppa, figy, sitrus}
  };
  for (int island = 1; island < 7; ++island) {
    uint8_t choices[3];
    selectIslandBerries(island, choices, [](int) { return 0; });
    for (int i = 0; i < 3; ++i) assert(choices[i] == expected[island][i]);
  }
  uint8_t randomChoices[3];
  int next = 0;
  selectIslandBerries(0, randomChoices, [&](int n) { return next++ % n; });
  assert(randomChoices[0] != randomChoices[1]);
  assert(randomChoices[1] != randomChoices[2]);
  assert(randomChoices[0] != randomChoices[2]);

  uint8_t slots[GATHER_REWARD_SLOTS];
  int call = 0;
  // The first berry is Cheri; each extra roll succeeds and can duplicate it.
  rollGatherRewards(slots, [&](int n) { ++call; return n == 3 ? 2 : 0; });
  assert(call == 1 + 2 * (GATHER_REWARD_SLOTS - 1));
  for (uint8_t slot : slots) assert(slot == 2);
  rollGatherRewards(slots, [](int n) { return n == 3 ? 1 : 50; });
  assert(slots[0] == 1);
  for (int i = 1; i < GATHER_REWARD_SLOTS; ++i) assert(slots[i] == 255);
  // Exact boundary: 49 earns a berry, 50 does not. Independent successes
  // fill the next free slot instead of leaving holes in the reward display.
  int rolls = 0;
  rollGatherRewards(slots, [&](int n) {
    if (n == 3) return 0;
    return (rolls++ % 2 == 0) ? 49 : 50;
  });
  for (int i = 0; i < 5; ++i) assert(slots[i] == 0);
  for (int i = 5; i < GATHER_REWARD_SLOTS; ++i) assert(slots[i] == 255);

  // Reward slots are indices into the three selected island berries, not IDs.
  const uint8_t choices[3] = {pamtre, oran, pecha};
  uint8_t earned[GATHER_REWARD_SLOTS] = {};
  slots[0] = 0; slots[1] = 2; slots[2] = 0; slots[3] = 255;
  assert(gatherEarnedBerries(slots, choices, earned) == 3);
  assert(earned[0] == pamtre && earned[1] == pecha && earned[2] == pamtre);
  slots[1] = 3; // unexpected slot must not index past the island choices
  assert(gatherEarnedBerries(slots, choices, earned) == 2);
  assert(earned[0] == pamtre && earned[1] == pamtre);
  return 0;
}
