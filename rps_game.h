#pragma once
#include <stdint.h>

enum RpsMove : uint8_t { RPS_ROCK, RPS_PAPER, RPS_SCISSORS };
// 1 = player wins, -1 = opponent wins, 0 = tie.
inline int8_t rpsOutcome(uint8_t player, uint8_t opponent) {
  if (player >= 3 || opponent >= 3) return 0;
  if (player == opponent) return 0;
  return (player + 3 - opponent) % 3 == 1 ? 1 : -1;
}
inline bool rpsFinished(uint8_t playerWins, uint8_t opponentWins) {
  return playerWins >= 2 || opponentWins >= 2;
}
