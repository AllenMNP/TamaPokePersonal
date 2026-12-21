#pragma once
#include <stdint.h>

// IDs are stable and match the /berries/<name>.rgb565 file stems on microSD.
enum BerryId : uint8_t {
  belue, bluk, cheri, chesto, durin, figy, grepa, leppa, lum,
  mago, oran, pamtre, pecha, persim, rawst, sitrus, wiki, yache,
  STANDARD_BERRY_COUNT, verybigmago = STANDARD_BERRY_COUNT, BERRY_COUNT
};
static const char *const BERRY_NAMES[BERRY_COUNT] = {
  "belue", "bluk", "cheri", "chesto", "durin", "figy", "grepa", "leppa", "lum",
  "mago", "oran", "pamtre", "pecha", "persim", "rawst", "sitrus", "wiki", "yache", "verybigmago"
};
// Island order matches GATHER_ISLAND_PIXELS: Greengrass, Beach, Canyon,
// City, Lake, Snow, Mountain. Canyon assignment supplied by the player.
static const uint8_t ISLAND_BERRIES[7][3] = {
  {oran, pecha, cheri},          // Grasslands: replaced with random picks on selection
  {pamtre, oran, pecha},         // Beach
  {chesto, lum, yache},          // Canyon
  {grepa, bluk, belue},         // City
  {durin, mago, cheri},         // Lake
  {rawst, persim, wiki},        // Snow
  {leppa, figy, sitrus},        // Mountain
};

template <typename Roll>
inline void selectIslandBerries(uint8_t island, uint8_t (&choices)[3], Roll roll) {
  for (uint8_t i = 0; i < 3; ++i) {
    if (island != 0) { choices[i] = ISLAND_BERRIES[island][i]; continue; }
    // Draw three distinct berries from the normal list (no oversized variant).
    uint8_t candidate;
    bool used;
    do {
      candidate = (uint8_t)roll(STANDARD_BERRY_COUNT);
      used = false;
      for (uint8_t j = 0; j < i; ++j) if (choices[j] == candidate) used = true;
    } while (used);
    choices[i] = candidate;
  }
}
