#include "../guess_game.h"
#include <cassert>
#include <set>

int main() {
  int16_t choices[4] = {};
  uint8_t answer = 99;
  uint16_t seed = 0;
  auto rng = [&seed](uint16_t limit) { return (uint16_t)((seed++ * 7) % limit); };
  auto available = [](int16_t dex) { return dex % 2 == 0; };
  assert(makeGuessQuestion(choices, answer, 20, available, rng));
  assert(answer < 4);
  std::set<int16_t> unique(choices, choices + 4);
  assert(unique.size() == 4);
  for (int16_t dex : choices) assert(dex >= 1 && dex <= 20 && available(dex));
  assert(guessAnswerCorrect(answer, answer));
  assert(!guessAnswerCorrect((answer + 1) % 4, answer));
  assert(!guessAnswerCorrect(4, answer));
  assert(!makeGuessQuestion(choices, answer, 6, available, rng));
}
