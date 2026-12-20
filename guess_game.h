#pragma once
#include <stdint.h>

// Uniformly choose four distinct species with thumbnails, then pick one as the
// silhouette. A new question is generated after every correct answer.
template <typename HasThumb, typename RandomBelow>
bool makeGuessQuestion(int16_t (&choices)[4], uint8_t &answer, int16_t dexCount,
                       HasThumb hasThumb, RandomBelow randomBelow) {
  uint16_t seen = 0;
  for (int16_t dex = 1; dex <= dexCount; dex++) {
    if (!hasThumb(dex)) continue;
    ++seen;
    if (seen <= 4) choices[seen - 1] = dex;
    else {
      uint16_t slot = randomBelow(seen);
      if (slot < 4) choices[slot] = dex;
    }
  }
  if (seen < 4) return false;
  answer = randomBelow(4);
  return true;
}

inline bool guessAnswerCorrect(uint8_t picked, uint8_t correct) {
  return picked < 4 && picked == correct;
}
