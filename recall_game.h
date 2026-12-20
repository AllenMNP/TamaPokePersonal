#pragma once
#include <stdint.h>
#include "dex.h"

// Full type names for Recall prompts; battle chips use compact labels.
inline const char *recallTypeName(uint8_t type) {
  static const char *const names[] = {
    "", "NORMAL", "FIRE", "WATER", "ELECTRIC", "GRASS", "ICE",
    "FIGHTING", "POISON", "GROUND", "FLYING", "PSYCHIC", "BUG",
    "ROCK", "GHOST", "DRAGON", "DARK", "STEEL", "FAIRY"
  };
  return type < sizeof(names) / sizeof(names[0]) ? names[type] : "";
}

// Case-insensitive, otherwise exact matching against the English Dex name.
inline bool recallNameEquals(const char *answer, const char *name) {
  if (!answer || !name) return false;
  while (*answer && *name) {
    char a = *answer++, b = *name++;
    if (a >= 'a' && a <= 'z') a -= 'a' - 'A';
    if (b >= 'a' && b <= 'z') b -= 'a' - 'A';
    // HO_OH is the only Dex name with an underscore; SPACE enters it.
    if (a != b && !(a == ' ' && b == '_')) return false;
  }
  return *answer == '\0' && *name == '\0';
}

inline bool recallNameEligible(const char *name) {
  if (!name) return false;
  for (; *name; ++name) if (*name >= '0' && *name <= '9') return false;
  return true;
}

inline bool recallTypeMatches(uint8_t primary, uint8_t secondary,
                              uint8_t expectedPrimary, uint8_t expectedSecondary) {
  return primary == expectedPrimary && secondary == expectedSecondary;
}

inline bool recallUsed(const uint8_t *used, int16_t dex) {
  return dex > 0 && (used[(dex - 1) >> 3] & (1U << ((dex - 1) & 7))) != 0;
}
inline void recallMarkUsed(uint8_t *used, int16_t dex) {
  if (dex > 0) used[(dex - 1) >> 3] |= 1U << ((dex - 1) & 7);
}
