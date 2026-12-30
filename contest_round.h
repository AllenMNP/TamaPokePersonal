#pragma once
#include <stdint.h>
#include "move_catalog.h"

static constexpr uint8_t CONTEST_PARTICIPANTS = 3;
static constexpr uint8_t CONTEST_ROUNDS = 3;
static constexpr uint8_t CONTEST_VOLTAGE_BONUS = 5;
static constexpr uint8_t CONTEST_START_VOLTAGE = 3; // temporary hardware test setting
enum ContestPhase : uint8_t { CONTEST_CATEGORY, CONTEST_CHOOSE, CONTEST_LOG, CONTEST_RESULTS };
enum ContestLogKind : uint8_t {
  CONTEST_LOG_APPEAL, CONTEST_LOG_EFFECT, CONTEST_LOG_CHANGE,
  CONTEST_LOG_VOLTAGE, CONTEST_LOG_JUDGE
};
struct ContestLogEntry {
  ContestLogKind kind;
  uint8_t participant, judge;
  uint8_t change = 0;
};
struct ContestVoltageChange { uint8_t judge, before, after; };
struct ContestEvent {
  uint16_t moveId;
  uint8_t appeal; // move appeal including effect, excluding judge awards
  uint8_t judge; // 0..2
  uint8_t judgeBonus; // attendance
  uint8_t voltageBonus; // fifth pip only
  uint8_t voltageBefore, voltageAfter;
  ContestVoltageChange changes[4] = {}; // category change, then up to three effect-10 changes
  uint8_t changeCount = 0;
  uint8_t effectId = 0;
  bool effectTriggered = false; // emit a log card only when the effect activated
};
struct ContestRound {
  uint16_t botMoves[2][MOVE_SLOT_COUNT] = {};
  uint16_t totals[CONTEST_PARTICIPANTS] = {};
  uint16_t roundStartTotals[CONTEST_PARTICIPANTS] = {};
  ContestEvent events[CONTEST_PARTICIPANTS] = {}; // indexed by participant
  uint8_t order[CONTEST_PARTICIPANTS] = {0, 1, 2}; // performance order
  uint16_t lastMove[CONTEST_PARTICIPANTS] = {};
  uint8_t lastEffect[CONTEST_PARTICIPANTS] = {};
  uint8_t nextFirst[CONTEST_PARTICIPANTS] = {}, nextLast[CONTEST_PARTICIPANTS] = {};
  uint8_t doubleNext[CONTEST_PARTICIPANTS] = {};
  bool randomNext = false;
  uint8_t round = 0; // 0..2
  uint8_t visibleEvents = 0;
  uint8_t category = 0; // 1 Cool, 2 Beauty, 3 Cute, 4 Smart, 5 Tough
  uint8_t voltage[3] = {CONTEST_START_VOLTAGE, CONTEST_START_VOLTAGE,
                        CONTEST_START_VOLTAGE};
  ContestPhase phase = CONTEST_CATEGORY;
  void reset() { *this = ContestRound{}; }
  bool selectCategory(uint8_t selected) {
    if (phase != CONTEST_CATEGORY || selected < 1 || selected > 5) return false;
    category = selected;
    phase = CONTEST_CHOOSE;
    return true;
  }
  uint16_t botMove(uint8_t bot) const {
    if (bot >= 2) return 0;
    for (uint8_t attempt = 0; attempt < MOVE_SLOT_COUNT; ++attempt) {
      uint8_t slot = (round + attempt) % MOVE_SLOT_COUNT;
      uint16_t id = botMoves[bot][slot];
      if (canUse(bot + 1, id)) return id;
    }
    return 0; // no legal move; caller must not mutate scoring
  }
  // Cool -> Beauty -> Cute -> Smart -> Tough -> Cool.
  static bool incompatible(uint8_t contest, uint8_t move) {
    if (contest < 1 || contest > 5 || move < 1 || move > 5) return false;
    uint8_t distance = (contest + 5 - move) % 5;
    return distance == 2 || distance == 3;
  }
  bool canUse(uint8_t participant, uint16_t id) const {
    return participant < CONTEST_PARTICIPANTS && id &&
           (round == 0 || id != lastMove[participant] || lastEffect[participant] == 7);
  }
  // randomOrder is a permutation sampled on the device before the turn. It
  // is only used when effect 14 randomized this round's order. Never mutate
  // the contest if an input or a repeat restriction is invalid.
  bool submit(uint16_t playerMove, uint8_t playerAppeal, uint8_t playerType,
              uint8_t playerJudge, const uint8_t (&botAppeal)[2],
              const uint8_t (&botTypes)[2], const uint8_t (&botJudges)[2],
              const uint8_t (&effectIds)[CONTEST_PARTICIPANTS],
              const uint8_t (&randomOrder)[CONTEST_PARTICIPANTS]) {
    if (phase != CONTEST_CHOOSE || round >= CONTEST_ROUNDS || playerJudge >= 3 ||
        botJudges[0] >= 3 || botJudges[1] >= 3 || !canUse(0, playerMove)) return false;
    ContestEvent next[CONTEST_PARTICIPANTS] = {
      {playerMove, playerAppeal, playerJudge, 0, 0, 0, 0}, {}, {}
    };
    for (uint8_t bot = 0; bot < 2; ++bot) {
      uint16_t id = botMove(bot);
      if (!canUse(bot + 1, id)) return false;
      next[bot + 1] = {id, botAppeal[bot], botJudges[bot], 0, 0, 0, 0};
    }
    bool seen[CONTEST_PARTICIPANTS] = {};
    for (uint8_t id : randomOrder) {
      if (id >= CONTEST_PARTICIPANTS || seen[id]) return false;
      seen[id] = true;
    }
    uint8_t visitors[3] = {};
    for (const ContestEvent &event : next) ++visitors[event.judge];
    // Lowest pre-round total first; ties retain player, Mawile, Metagross.
    for (uint8_t i = 0; i < CONTEST_PARTICIPANTS; ++i) {
      order[i] = randomNext ? randomOrder[i] : i;
      roundStartTotals[i] = totals[i];
    }
    if (!randomNext)
      for (uint8_t i = 0; i < CONTEST_PARTICIPANTS; ++i)
        for (uint8_t j = i + 1; j < CONTEST_PARTICIPANTS; ++j)
          if (roundStartTotals[order[j]] < roundStartTotals[order[i]]) {
            uint8_t tmp = order[i]; order[i] = order[j]; order[j] = tmp;
          }
    // Prior effects 1/2 override score (and a randomized order) next turn.
    uint8_t arranged[CONTEST_PARTICIPANTS], used = 0;
    for (uint8_t i : order) if (nextFirst[i]) arranged[used++] = i;
    for (uint8_t i : order) if (!nextFirst[i] && !nextLast[i]) arranged[used++] = i;
    for (uint8_t i : order) if (!nextFirst[i] && nextLast[i]) arranged[used++] = i;
    for (uint8_t i = 0; i < used; ++i) order[i] = arranged[i];
    bool protectUp[3] = {}, protectDown[3] = {};
    bool previousRaised = false, previousMaxed = false;
    uint8_t previousJudge = 255;
    uint16_t preliminary[CONTEST_PARTICIPANTS] = {};
    for (uint8_t turn = 0; turn < CONTEST_PARTICIPANTS; ++turn) {
      uint8_t i = order[turn], effect = effectIds[i];
      ContestEvent &event = next[i];
      uint8_t &meter = voltage[event.judge];
      // Previous performer's judge is measured before this move changes it.
      uint8_t stolen = previousJudge < 3 ? voltage[previousJudge] : 0;
      if (stolen > 4) stolen = 4;
      event.judgeBonus = visitors[event.judge] == 1 ? 3 : visitors[event.judge] == 2 ? 2 : 0;
      event.voltageBefore = meter;
      uint8_t moveType = i == 0 ? playerType : botTypes[i - 1];
      if (moveType == category && meter < 5 && !protectUp[event.judge]) {
        uint8_t before = meter++;
        event.changes[event.changeCount++] = {event.judge, before, meter};
      } else if (incompatible(category, moveType) && meter > 0 && !protectDown[event.judge]) {
        uint8_t before = meter--;
        event.changes[event.changeCount++] = {event.judge, before, meter};
      }
      // Effect 10 is global, but protection is specific to each judge.
      if (effect == 10)
        for (uint8_t judge = 0; judge < 3; ++judge)
          if (voltage[judge] && !protectDown[judge]) {
            uint8_t before = voltage[judge]--;
            event.changes[event.changeCount++] = {judge, before, voltage[judge]};
            event.effectTriggered = true;
          }
      event.voltageAfter = voltage[event.judge];
      if (moveType == category && event.voltageBefore < 5 && meter == 5 &&
          !protectUp[event.judge]) event.voltageBonus = CONTEST_VOLTAGE_BONUS;
      bool raised = event.voltageAfter > event.voltageBefore;
      uint8_t bonus = 0;
      switch (effect) {
        case 4: if (raised) bonus = 2; break;
        case 6: if (visitors[event.judge] == 1) bonus = 3; break;
        case 8: bonus = event.voltageAfter; break; // before fifth-pip reset
        case 9: if (visitors[event.judge] == CONTEST_PARTICIPANTS) bonus = 15; break;
        case 12: bonus = stolen; break;
        case 16: bonus = event.voltageBefore < 4 ? 4 - event.voltageBefore : 0; break;
        case 17: if (turn == 0) bonus = 2; break;
        case 18: if (turn == CONTEST_PARTICIPANTS - 1) bonus = 2; break;
        case 20: if (raised && previousRaised) bonus = 3; break;
        case 21: bonus = turn + 1; break; // also supports a future fourth performer
        case 22: if (previousMaxed) bonus = 3; break;
      }
      event.effectId = effect;
      bool hasNextRound = round + 1 < CONTEST_ROUNDS;
      if (bonus || (hasNextRound && (effect == 1 || effect == 2 || effect == 7 ||
                                    effect == 11 || effect == 14)) ||
          effect == 13 || effect == 19 ||
          (effect == 15 && round == CONTEST_ROUNDS - 1))
        event.effectTriggered = true;
      uint16_t moveAppeal = uint16_t(event.appeal) + bonus;
      // Effect 23 is resolved after everyone's pre-effect-23 round score is
      // known. Keep the pending multiplier until that determination is made.
      event.appeal = moveAppeal > 255 ? 255 : uint8_t(moveAppeal);
      if (effect == 13) protectUp[event.judge] = true;
      if (effect == 19) protectDown[event.judge] = true;
      if (event.voltageBonus) {
        meter = 0; // payout resolves immediately before the next performer
        event.changes[event.changeCount++] = {event.judge, 5, 0};
      }
      previousJudge = event.judge;
      previousRaised = raised;
      previousMaxed = event.voltageBonus != 0;
    }
    // Effect 23 sees the pre-bonus round scores, including other effects and
    // next-turn/final-turn doubling but excluding effect 23's own +3.
    for (uint8_t i = 0; i < CONTEST_PARTICIPANTS; ++i) {
      uint16_t appeal = next[i].appeal;
      if ((round == 2 && effectIds[i] == 15) || doubleNext[i]) appeal *= 2;
      preliminary[i] = appeal + next[i].judgeBonus + next[i].voltageBonus;
    }
    // Ties (including non-users) prevent a unique-lowest reward.
    for (uint8_t i = 0; i < CONTEST_PARTICIPANTS; ++i) if (effectIds[i] == 23) {
      bool lowest = true;
      for (uint8_t j = 0; j < CONTEST_PARTICIPANTS; ++j)
        if (j != i && preliminary[i] >= preliminary[j]) lowest = false;
      if (lowest) {
        next[i].appeal += 3;
        next[i].effectTriggered = true;
      }
    }
    for (uint8_t i = 0; i < CONTEST_PARTICIPANTS; ++i) {
      if ((round == 2 && effectIds[i] == 15) || doubleNext[i])
        next[i].appeal = uint8_t(uint16_t(next[i].appeal) * 2 > 255 ? 255 :
                                 uint16_t(next[i].appeal) * 2);
      events[i] = next[i];
      totals[i] += uint16_t(next[i].appeal) + next[i].judgeBonus + next[i].voltageBonus;
      lastMove[i] = next[i].moveId;
      lastEffect[i] = effectIds[i];
      nextFirst[i] = round + 1 < CONTEST_ROUNDS && effectIds[i] == 1;
      nextLast[i] = round + 1 < CONTEST_ROUNDS && effectIds[i] == 2;
      doubleNext[i] = round + 1 < CONTEST_ROUNDS && effectIds[i] == 11;
    }
    randomNext = round + 1 < CONTEST_ROUNDS &&
                 (effectIds[0] == 14 || effectIds[1] == 14 || effectIds[2] == 14);
    phase = CONTEST_LOG;
    visibleEvents = 1;
    return true;
  }
  // Old call path for fixed-effect simulations; firmware passes real IDs.
  bool submit(uint16_t move, uint8_t appeal, uint8_t type, uint8_t judge,
              const uint8_t (&bots)[2], const uint8_t (&types)[2], const uint8_t (&judges)[2]) {
    const uint8_t effects[3] = {}, randomOrder[3] = {0, 1, 2};
    return submit(move, appeal, type, judge, bots, types, judges, effects, randomOrder);
  }
  // Fifth-pip payout follows the performance that earned it. Attendance
  // awards follow all performances, solo judges before pairs.
  uint8_t awardCount() const {
    bool visited[3] = {};
    for (const ContestEvent &event : events)
      if (event.moveId && event.judgeBonus && event.judge < 3) visited[event.judge] = true;
    return uint8_t(visited[0]) + uint8_t(visited[1]) + uint8_t(visited[2]);
  }
  uint8_t awardJudge(uint8_t ordinal) const {
    for (uint8_t visitors = 1; visitors <= CONTEST_PARTICIPANTS; ++visitors)
      for (uint8_t judge = 0; judge < 3; ++judge) {
        uint8_t count = 0;
        for (const ContestEvent &event : events)
          if (event.moveId && event.judgeBonus && event.judge == judge) ++count;
        if (count == visitors && ordinal-- == 0) return judge;
      }
    return 255;
  }
  uint8_t voltageAwardCount() const {
    uint8_t count = 0;
    for (const ContestEvent &event : events) if (event.voltageBonus) ++count;
    return count;
  }
  uint8_t voltageAwardParticipant(uint8_t ordinal) const {
    for (uint8_t participant : order)
      if (events[participant].voltageBonus && ordinal-- == 0) return participant;
    return 255;
  }
  uint8_t effectEventCount() const {
    uint8_t count = 0;
    for (const ContestEvent &event : events)
      if (event.moveId && event.effectTriggered && event.effectId && event.effectId != 5) ++count;
    return count;
  }
  uint8_t voltageChangeCount() const {
    uint8_t count = 0;
    for (const ContestEvent &event : events) count += event.changeCount;
    return count;
  }
  uint8_t logEventCount() const {
    return CONTEST_PARTICIPANTS + effectEventCount() + voltageChangeCount() +
           awardCount() + voltageAwardCount();
  }
  ContestLogEntry logEvent(uint8_t row) const {
    for (uint8_t turn = 0; turn < CONTEST_PARTICIPANTS; ++turn) {
      uint8_t participant = order[turn];
      if (row == 0) return {CONTEST_LOG_APPEAL, participant, events[participant].judge};
      --row;
      // Effect 23 resolves only after all performances have been scored.
      if (events[participant].moveId && events[participant].effectTriggered &&
          events[participant].effectId != 23 && events[participant].effectId != 5) {
        if (row == 0) return {CONTEST_LOG_EFFECT, participant, events[participant].judge};
        --row;
      }
      const ContestEvent &event = events[participant];
      uint8_t beforeAward = event.changeCount - (event.voltageBonus ? 1 : 0);
      for (uint8_t change = 0; change < beforeAward; ++change) {
        if (row == 0) return {CONTEST_LOG_CHANGE, participant,
                              event.changes[change].judge, change};
        --row;
      }
      if (event.voltageBonus) {
        if (row == 0) return {CONTEST_LOG_VOLTAGE, participant, event.judge};
        --row;
        if (row == 0) return {CONTEST_LOG_CHANGE, participant,
                              event.judge, beforeAward};
        --row;
      }
    }
    for (uint8_t participant : order)
      if (events[participant].moveId && events[participant].effectTriggered &&
          events[participant].effectId == 23) {
        if (row == 0) return {CONTEST_LOG_EFFECT, participant, events[participant].judge};
        --row;
      }
    return {CONTEST_LOG_JUDGE, 255, awardJudge(row)};
  }
  uint16_t shownTotal(uint8_t participant) const {
    if (participant >= CONTEST_PARTICIPANTS) return 0;
    if (phase != CONTEST_LOG) return totals[participant];
    uint16_t value = roundStartTotals[participant];
    for (uint8_t row = 0; row < visibleEvents; ++row) {
      ContestLogEntry entry = logEvent(row);
      if (entry.kind == CONTEST_LOG_APPEAL && entry.participant == participant)
        value += events[participant].appeal;
      else if (entry.kind == CONTEST_LOG_VOLTAGE && entry.participant == participant)
        value += events[participant].voltageBonus;
      else if (entry.kind == CONTEST_LOG_JUDGE && entry.judge == events[participant].judge)
        value += events[participant].judgeBonus;
    }
    return value;
  }
  bool revealNext() {
    if (phase != CONTEST_LOG || visibleEvents >= logEventCount()) return false;
    ++visibleEvents;
    return true;
  }
  bool advance() {
    if (phase != CONTEST_LOG || visibleEvents != logEventCount()) return false;
    visibleEvents = 0;
    if (++round == CONTEST_ROUNDS) phase = CONTEST_RESULTS;
    else phase = CONTEST_CHOOSE;
    return true;
  }
  uint8_t place(uint8_t position) const {
    uint8_t ranking[CONTEST_PARTICIPANTS] = {0, 1, 2};
    for (uint8_t i = 0; i < CONTEST_PARTICIPANTS; ++i)
      for (uint8_t j = i + 1; j < CONTEST_PARTICIPANTS; ++j)
        if (totals[ranking[j]] > totals[ranking[i]]) {
          uint8_t tmp = ranking[i]; ranking[i] = ranking[j]; ranking[j] = tmp;
        }
    return position < CONTEST_PARTICIPANTS ? ranking[position] : 255;
  }
};

template <typename Catalog>
bool contestBotMoves(Catalog &catalog, uint16_t dex, uint16_t (&slots)[MOVE_SLOT_COUNT]) {
  for (uint8_t i = 0; i < MOVE_SLOT_COUNT; ++i) slots[i] = 0;
  return fillInitialMoves(catalog, dex, 100, slots) && slots[0];
}
