#pragma once
#include "berry_catalog.h"

// Generation III Berry Tag flavors; Yache uses the later-generation Dry/Sour
// values as requested. Very Big Mago is custom and has no documented flavor.
// Bit order matches contestCondition: Cool, Beauty, Cute, Smart, Tough.
enum : uint8_t {
  FLAVOR_COOL = 1u << 0, FLAVOR_BEAUTY = 1u << 1,
  FLAVOR_CUTE = 1u << 2, FLAVOR_SMART = 1u << 3,
  FLAVOR_TOUGH = 1u << 4
};
constexpr uint8_t BERRY_FLAVOR_MASK[BERRY_COUNT] = {
  FLAVOR_COOL | FLAVOR_TOUGH,                         // Belue
  FLAVOR_BEAUTY | FLAVOR_CUTE,                        // Bluk
  FLAVOR_COOL,                                        // Cheri
  FLAVOR_BEAUTY,                                      // Chesto
  FLAVOR_SMART | FLAVOR_TOUGH,                        // Durin
  FLAVOR_COOL,                                        // Figy
  FLAVOR_BEAUTY | FLAVOR_CUTE | FLAVOR_TOUGH,         // Grepa
  FLAVOR_COOL | FLAVOR_CUTE | FLAVOR_SMART | FLAVOR_TOUGH, // Leppa
  FLAVOR_COOL | FLAVOR_BEAUTY | FLAVOR_CUTE | FLAVOR_SMART | FLAVOR_TOUGH, // Lum
  FLAVOR_CUTE,                                        // Mago
  FLAVOR_COOL | FLAVOR_BEAUTY | FLAVOR_CUTE | FLAVOR_SMART | FLAVOR_TOUGH, // Oran
  FLAVOR_BEAUTY | FLAVOR_CUTE,                        // Pamtre
  FLAVOR_CUTE,                                        // Pecha
  FLAVOR_COOL | FLAVOR_BEAUTY | FLAVOR_CUTE | FLAVOR_SMART | FLAVOR_TOUGH, // Persim
  FLAVOR_SMART,                                       // Rawst
  FLAVOR_COOL | FLAVOR_BEAUTY | FLAVOR_CUTE | FLAVOR_SMART | FLAVOR_TOUGH, // Sitrus
  FLAVOR_BEAUTY,                                      // Wiki
  FLAVOR_BEAUTY | FLAVOR_TOUGH,                       // Yache
  0                                                   // Very Big Mago: unclassified
};

inline uint8_t berryFlavorCount(uint8_t berry) {
  if (berry >= BERRY_COUNT) return 0;
  uint8_t count = 0;
  for (uint8_t i = 0; i < 5; ++i)
    if (BERRY_FLAVOR_MASK[berry] & (1u << i)) ++count;
  return count;
}

inline uint8_t berryFlavorChoice(uint8_t berry, uint8_t roll) {
  uint8_t count = berryFlavorCount(berry);
  if (!count) return 5;
  uint8_t mask = BERRY_FLAVOR_MASK[berry];
  uint8_t chosen = roll % count;
  for (uint8_t i = 0; i < 5; ++i)
    if ((mask & (1u << i)) && chosen-- == 0) return i;
  return 5;
}
