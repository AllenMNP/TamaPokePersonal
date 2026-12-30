#include "contest_round.h"
#include <cassert>

static ContestRound setup(uint8_t voltage = 0) {
  ContestRound round;
  round.botMoves[0][0] = 45;
  round.botMoves[0][1] = 46;
  round.botMoves[0][2] = 47;
  round.botMoves[1][0] = 55;
  round.botMoves[1][1] = 56;
  round.botMoves[1][2] = 57;
  assert(round.selectCategory(1));
  for (uint8_t &v : round.voltage) v = voltage;
  return round;
}
static bool play(ContestRound &r, uint8_t playerEffect, uint8_t bot1Effect = 5,
                 uint8_t bot2Effect = 5, uint8_t playerType = 2,
                 uint8_t bot1Type = 2, uint8_t bot2Type = 2,
                 uint8_t playerJudge = 0, uint8_t bot1Judge = 1, uint8_t bot2Judge = 2,
                 uint16_t playerMove = 33) {
  const uint8_t appeal[2] = {2, 2}, types[2] = {bot1Type, bot2Type};
  const uint8_t judges[2] = {bot1Judge, bot2Judge};
  const uint8_t effects[3] = {playerEffect, bot1Effect, bot2Effect};
  const uint8_t order[3] = {2, 0, 1};
  return r.submit(playerMove, 2, playerType, playerJudge, appeal, types, judges,
                  effects, order);
}
static void next(ContestRound &r) {
  while (r.revealNext()) {}
  assert(r.advance());
}
int main() {
  // Every effect has an ID in the source data and a testable scoring rule.
  { auto r = setup(); assert(play(r, 4, 5, 5, 1)); assert(r.events[0].appeal == 4);
    assert(r.logEvent(0).kind == CONTEST_LOG_APPEAL);
    assert(r.logEvent(1).kind == CONTEST_LOG_EFFECT && r.logEvent(1).participant == 0);
    assert(r.shownTotal(0) == 4); // effect is included in the move, not awarded again
    assert(r.revealNext() && r.shownTotal(0) == 4);
  }
  { auto r = setup(); assert(play(r, 4)); assert(r.events[0].appeal == 2);
    assert(!r.events[0].effectTriggered && r.effectEventCount() == 0);
    assert(r.logEvent(1).kind == CONTEST_LOG_APPEAL && r.logEvent(1).participant == 1);
  }
  { auto r = setup(); assert(play(r, 5)); assert(r.effectEventCount() == 0); }
  { auto r = setup(); assert(play(r, 1)); next(r);
    assert(play(r, 5, 5, 5, 2, 2, 2, 0, 1, 2, 34)); next(r);
    assert(play(r, 1, 5, 5, 2, 2, 2, 0, 1, 2, 35));
    assert(!r.events[0].effectTriggered); // no next round to go first in
    assert(r.effectEventCount() == 0);
    assert(r.logEvent(1).kind == CONTEST_LOG_APPEAL);
  }
  { auto r = setup(); assert(play(r, 6)); assert(r.events[0].appeal == 5); }
  { auto r = setup(); assert(play(r, 6, 5, 5, 2, 2, 2, 0, 0)); assert(r.events[0].appeal == 2); }
  { auto r = setup(3); assert(play(r, 8, 5, 5, 1)); assert(r.events[0].appeal == 6); }
  { auto r = setup(4); assert(play(r, 8, 5, 5, 1)); assert(r.events[0].appeal == 7);
    assert(r.events[0].voltageBonus == 5 && r.voltage[0] == 0); }
  { auto r = setup(); assert(play(r, 9, 5, 5, 2, 2, 2, 0, 0, 0)); assert(r.events[0].appeal == 17); }
  { auto r = setup(2); assert(play(r, 10));
    assert(r.voltage[0] == 1 && r.voltage[1] == 1 && r.voltage[2] == 1);
    assert(r.events[0].changeCount == 3);
    assert(r.logEvent(1).kind == CONTEST_LOG_EFFECT);
    for (uint8_t i = 0; i < 3; ++i) {
      assert(r.logEvent(2 + i).kind == CONTEST_LOG_CHANGE);
      assert(r.logEvent(2 + i).judge == i);
      assert(r.events[0].changes[i].before == 2 && r.events[0].changes[i].after == 1);
    }
    assert(r.logEvent(5).kind == CONTEST_LOG_APPEAL);
  }
  { auto r = setup(2); assert(play(r, 10, 5, 5, 1));
    assert(r.events[0].changeCount == 4); // rise chosen judge, then drop all three
    assert(r.events[0].changes[0].judge == 0 && r.events[0].changes[0].after == 3);
    assert(r.events[0].changes[1].judge == 0 && r.events[0].changes[1].after == 2);
  }
  { auto r = setup(3); assert(play(r, 12)); assert(r.events[0].appeal == 2); // first: no previous judge
    assert(r.voltage[1] == 3); }
  { auto r = setup(3); assert(play(r, 5, 12, 5, 2, 2, 2, 0, 0, 2));
    assert(r.events[1].appeal == 5); // previous judge 0 has three pips
  }
  { auto r = setup(3); assert(play(r, 16)); assert(r.events[0].appeal == 3); }
  { auto r = setup(0); assert(play(r, 16)); assert(r.events[0].appeal == 6); }
  { auto r = setup(); assert(play(r, 17)); assert(r.events[0].appeal == 4); }
  { auto r = setup(); assert(play(r, 5, 5, 18)); assert(r.events[0].appeal == 2);
    assert(r.events[2].appeal == 4); // effect 18 on the last performer
  }
  { auto r = setup(); assert(play(r, 5, 5, 20, 1, 1, 1, 0, 1, 2));
    assert(r.events[2].appeal == 5); // two rises, different judges
  }
  { auto r = setup(); assert(play(r, 21, 21, 21));
    assert(r.events[0].appeal == 3 && r.events[1].appeal == 4 && r.events[2].appeal == 5);
  }
  { auto r = setup(4); assert(play(r, 5, 22, 5, 1, 2, 2, 0, 1, 2));
    assert(r.events[0].voltageBonus == 5 && r.voltage[0] == 0);
    assert(r.events[1].appeal == 5); // previous fifth pip counts despite reset
  }
  { auto r = setup(); assert(play(r, 23, 6, 6));
    assert(r.events[0].appeal == 5); // base 2 +3, unique lowest round score
    assert(r.effectEventCount() == 3); // all three activated effects
    assert(r.logEvent(0).kind == CONTEST_LOG_APPEAL);
    assert(r.logEvent(1).kind == CONTEST_LOG_APPEAL); // effect 23 deferred
    assert(r.logEvent(5).kind == CONTEST_LOG_EFFECT && r.logEvent(5).participant == 0);
  }
  { auto r = setup(); assert(play(r, 23, 23, 6));
    assert(r.events[0].appeal == 2 && r.events[1].appeal == 2); // tie prevents both
    assert(!r.events[0].effectTriggered && !r.events[1].effectTriggered);
    assert(r.effectEventCount() == 1); // only effect 6 activated
  }
  { auto r = setup(); assert(play(r, 11)); next(r);
    assert(play(r, 23, 6, 6, 2, 2, 2, 0, 1, 2, 34));
    assert(r.events[0].appeal == 10); // (base 2 + unique-lowest 3) doubled
    assert(r.events[0].judgeBonus == 3); // judge bonus never doubled
  }
  // Future turn modifiers and the normal repeat restriction.
  { auto r = setup(); assert(play(r, 5)); next(r);
    assert(!play(r, 5, 5, 5, 2, 2, 2, 0, 1, 2, 33));
    assert(r.phase == CONTEST_CHOOSE && r.totals[0] == 5);
  }
  { auto r = setup(); assert(play(r, 7)); next(r);
    assert(play(r, 5, 5, 5, 2, 2, 2, 0, 1, 2, 33));
  }
  { auto r = setup(); assert(play(r, 1, 2, 14)); next(r);
    assert(play(r, 5, 5, 5, 2, 2, 2, 0, 1, 2, 34));
    assert(r.order[0] == 0 && r.order[2] == 1); // first/last override random
  }
  { auto r = setup(); assert(play(r, 5, 5, 14)); next(r);
    assert(play(r, 5, 5, 5, 2, 2, 2, 0, 1, 2, 34));
    assert(r.order[0] == 2 && r.order[1] == 0 && r.order[2] == 1);
  }
  { auto r = setup(); assert(play(r, 11)); next(r);
    assert(play(r, 5, 5, 5, 2, 2, 2, 0, 1, 2, 34));
    assert(r.events[0].appeal == 4 && r.events[0].judgeBonus == 3);
  }
  { auto r = setup(); assert(play(r, 5)); next(r);
    assert(play(r, 5, 5, 5, 2, 2, 2, 0, 1, 2, 34)); next(r);
    assert(play(r, 15, 5, 5, 2, 2, 2, 0, 1, 2, 35));
    assert(r.events[0].appeal == 4); // round three, not necessarily last
  }
  // Protect only the chosen judge, only against later performers in this round.
  { auto r = setup(2); assert(play(r, 13, 5, 5, 2, 1, 1, 0, 0, 1));
    assert(r.voltage[0] == 2 && r.voltage[1] == 3);
    next(r);
    assert(play(r, 5, 5, 5, 1, 1, 1, 0, 0, 1, 34));
    assert(r.events[0].voltageBefore == 2 && r.events[0].voltageAfter == 3);
    assert(r.events[1].voltageAfter == 4); // protection expired after prior round
  }
  { auto r = setup(2); assert(play(r, 19, 10, 5, 2, 2, 2, 0, 1, 2));
    assert(r.voltage[0] == 2 && r.voltage[1] == 1 && r.voltage[2] == 1);
  }
}
