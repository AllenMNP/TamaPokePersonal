#include "contest_round.h"
#include <cassert>
#include <cstdio>

struct Reader {
  FILE *file;
  bool read(uint32_t offset, void *out, size_t size) {
    return fseek(file, offset, SEEK_SET) == 0 && fread(out, 1, size, file) == size;
  }
};
static void revealAll(ContestRound &round) {
  while (round.revealNext()) {}
  assert(round.visibleEvents == round.logEventCount());
  assert(!round.revealNext());
}
int main() {
  FILE *file = fopen("../tools/sdcard/contest-moves-dp-v2.bin", "rb");
  assert(file);
  Reader reader{file}; MoveCatalog<Reader> catalog(reader);
  assert(catalog.begin());
  ContestRound state;
  assert(contestBotMoves(catalog, 303, state.botMoves[0]));
  assert(contestBotMoves(catalog, 376, state.botMoves[1]));
  const uint8_t appeal[2] = {2, 3}, types[2] = {1, 2};
  const uint8_t separate[2] = {1, 2}, pair[2] = {0, 1}, together[2] = {0, 0};
  assert(!state.submit(33, 1, 1, 0, appeal, types, separate));
  assert(!state.selectCategory(0) && !state.selectCategory(6));
  assert(state.selectCategory(1) && !state.selectCategory(2));
  for (uint8_t v : state.voltage) assert(v == CONTEST_START_VOLTAGE);
  for (uint8_t &v : state.voltage) v = 0; // test low-voltage progression
  assert(!state.submit(33, 1, 1, 3, appeal, types, separate));
  assert(state.totals[0] == 0);
  // Three different judges: each gets solo attendance. Both matching
  // moves create their own Voltage-change event immediately after appeal.
  assert(state.submit(33, 1, 1, 0, appeal, types, separate));
  assert(state.order[0] == 0 && state.order[1] == 1 && state.order[2] == 2);
  assert(state.voltage[0] == 1 && state.voltage[1] == 1 && state.voltage[2] == 0);
  assert(state.events[0].changeCount == 1 && state.events[1].changeCount == 1);
  assert(state.events[2].changeCount == 0);
  assert(state.events[0].changes[0].judge == 0 &&
         state.events[0].changes[0].before == 0 && state.events[0].changes[0].after == 1);
  assert(state.logEventCount() == 8); // appeals 3, changes 2, awards 3
  assert(state.logEvent(0).kind == CONTEST_LOG_APPEAL);
  assert(state.logEvent(1).kind == CONTEST_LOG_CHANGE && state.logEvent(1).judge == 0);
  assert(state.logEvent(2).kind == CONTEST_LOG_APPEAL);
  assert(state.logEvent(3).kind == CONTEST_LOG_CHANGE && state.logEvent(3).judge == 1);
  assert(state.logEvent(4).kind == CONTEST_LOG_APPEAL);
  assert(state.logEvent(5).kind == CONTEST_LOG_JUDGE);
  assert(state.shownTotal(0) == 1); // voltage card never pays appeal again
  assert(state.revealNext() && state.shownTotal(0) == 1);
  revealAll(state);
  assert(state.totals[0] == 4 && state.totals[1] == 5 && state.totals[2] == 6);
  assert(state.shownTotal(0) == state.totals[0]);
  assert(state.advance() && state.round == 1);
  // Pair on Judge 1, solo Judge 2. Attendance awards remain separate.
  assert(state.submit(45, 1, 1, 0, appeal, types, pair));
  assert(state.events[0].judgeBonus == 2 && state.events[1].judgeBonus == 2);
  assert(state.events[2].judgeBonus == 3);
  assert(state.awardJudge(0) == 1 && state.awardJudge(1) == 0);
  assert(state.voltage[0] == 3 && state.voltage[1] == 1);
  revealAll(state);
  assert(state.totals[0] == 7 && state.totals[1] == 9 && state.totals[2] == 12);
  assert(state.advance());
  // Fifth pip: change event 4->5, immediate +5 award, then later
  // performer on the same judge starts at 0. No attendance award.
  assert(state.submit(98, 1, 1, 0, appeal, types, together));
  for (const ContestEvent &event : state.events) assert(event.judgeBonus == 0);
  assert(state.events[1].voltageBonus == 5);
  assert(state.events[1].changes[0].before == 4 && state.events[1].changes[0].after == 5);
  assert(state.events[2].voltageBefore == 0 && state.events[2].changeCount == 0);
  assert(state.logEventCount() == 7); // 3 appeals + rise + award + reset + earlier change
  assert(state.logEvent(2).kind == CONTEST_LOG_APPEAL && state.logEvent(2).participant == 1);
  assert(state.logEvent(3).kind == CONTEST_LOG_CHANGE && state.logEvent(3).participant == 1);
  assert(state.logEvent(4).kind == CONTEST_LOG_VOLTAGE && state.logEvent(4).participant == 1);
  assert(state.logEvent(5).kind == CONTEST_LOG_CHANGE &&
         state.events[1].changes[state.logEvent(5).change].before == 5 &&
         state.events[1].changes[state.logEvent(5).change].after == 0);
  assert(state.logEvent(6).kind == CONTEST_LOG_APPEAL && state.logEvent(6).participant == 2);
  while (state.visibleEvents < 4) assert(state.revealNext());
  assert(state.shownTotal(1) == 11);
  assert(state.revealNext() && state.shownTotal(1) == 16);
  revealAll(state);
  assert(state.voltage[0] == 0 && state.totals[1] == 16);
  assert(state.advance() && state.phase == CONTEST_RESULTS);
  assert(state.place(0) == 1 && state.place(1) == 2 && state.place(2) == 0);
  // Opposite moves lower voltage; neutral ones create no change event.
  state.reset();
  assert(ContestRound::incompatible(1, 4) && ContestRound::incompatible(1, 3));
  assert(!ContestRound::incompatible(1, 2) && !ContestRound::incompatible(1, 5));
  for (uint8_t slot = 0; slot < MOVE_SLOT_COUNT; ++slot) {
    state.botMoves[0][slot] = 33 + slot;
    state.botMoves[1][slot] = 43 + slot;
  }
  assert(state.selectCategory(1));
  state.voltage[0] = 2;
  const uint8_t opposing[2] = {4, 2};
  assert(state.submit(33, 1, 4, 0, appeal, opposing, together));
  assert(state.voltage[0] == 0);
  assert(state.events[0].changes[0].before == 2 && state.events[0].changes[0].after == 1);
  assert(state.events[1].changes[0].before == 1 && state.events[1].changes[0].after == 0);
  assert(state.events[2].changeCount == 0);
  revealAll(state); assert(state.advance());
  // Reverse score order is decided before the round and reflected in the log.
  state.totals[0] = 12; state.totals[1] = 3; state.totals[2] = 8;
  state.voltage[0] = 4;
  assert(state.submit(45, 1, 1, 0, appeal, types, together));
  assert(state.order[0] == 1 && state.order[1] == 2 && state.order[2] == 0);
  assert(state.logEvent(0).participant == 1);
  assert(state.events[1].voltageBonus == 5 && state.events[1].voltageBefore == 4);
  assert(state.events[1].changes[0].after == 5);
  assert(state.logEvent(1).kind == CONTEST_LOG_CHANGE);
  assert(state.logEvent(2).kind == CONTEST_LOG_VOLTAGE);
  assert(state.logEvent(3).kind == CONTEST_LOG_CHANGE); // reset 5->0
  assert(state.logEvent(4).kind == CONTEST_LOG_APPEAL && state.logEvent(4).participant == 2);
  revealAll(state); assert(state.advance());
  assert(state.submit(98, 1, 1, 0, appeal, types, together));
  assert(state.voltageAwardCount() == 0);
  fclose(file);
}
