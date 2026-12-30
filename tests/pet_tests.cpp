#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "pet.h"
#include "species_chirp.h"
#include "time_utils.h"
#include "dayphase.h"
#include "daycare_policy.h"
#include "cook_recipes.h"
#include "thumb_format.h"
#include "gather_flow.h"

uint32_t gMockMillis = 0;
SerialMock Serial;

static int failures = 0;

#define EXPECT_TRUE(expr) do { \
  if (!(expr)) { \
    std::cerr << "FEHLER: " << __FILE__ << ":" << __LINE__ << ": " << #expr << "\n"; \
    failures++; \
  } \
} while (0)

#define EXPECT_EQ(actual, expected) do { \
  auto a = (actual); \
  auto e = (expected); \
  if (!(a == e)) { \
    std::cerr << "FEHLER: " << __FILE__ << ":" << __LINE__ << ": " << #actual \
              << " war " << +a << ", erwartet " << +e << "\n"; \
    failures++; \
  } \
} while (0)

static Pet hatchedPet(int16_t dex) {
  Pet pet;
  pet.chooseStarter(dex);
  pet.eggTap();
  pet.eggTap();
  pet.eggTap();
  return pet;
}

static void testEggHatchesChosenStarter() {
  Pet pet = hatchedPet(4);

  EXPECT_TRUE(!pet.isEgg());
  EXPECT_EQ(pet.speciesId, 4);
  EXPECT_TRUE(pet.isRegistered(4));
  EXPECT_EQ(pet.registeredCount(), 1);
}

static void testBattleStatsUseBaseGenesLevelAndTraining() {
  Pet pet = hatchedPet(4);
  pet.ageMinutes = 15 * MINUTES_PER_LEVEL;
  pet.geneAtk = 110;
  pet.geneDef = 90;
  pet.geneSpe = 100;
  pet.trAtk = 7;
  pet.trDef = 3;
  pet.trSpe = 11;

  EXPECT_EQ(pet.level(), 16);
  EXPECT_EQ(pet.atkStat(), 52 * 110 / 100 + 16 + 7);
  EXPECT_EQ(pet.defStat(), 43 * 90 / 100 + 16 + 3);
  EXPECT_EQ(pet.speStat(), 65 + 16 + 11);
}

static void testEvolutionRequiresLevelAndHealthyStats() {
  Pet pet = hatchedPet(4);
  pet.ageMinutes = 15 * MINUTES_PER_LEVEL;
  pet.fullness = 39;

  // Drei von vier Werten ueber 40 reichen jetzt aus.
  EXPECT_TRUE(pet.canEvolveNow());
  EXPECT_TRUE(pet.wantEvolveButton());

  pet.joy = 39;
  EXPECT_TRUE(!pet.canEvolveNow());

  pet.fullness = 40;
  pet.joy = 41;
  EXPECT_TRUE(pet.canEvolveNow());
  EXPECT_TRUE(pet.wantEvolveButton());

  pet.evolve();
  EXPECT_EQ(pet.prevSpeciesId, 4);
  EXPECT_EQ(pet.speciesId, 5);
  EXPECT_TRUE(pet.isRegistered(5));
}

static void testEvolveOfferStaysWhenStatsDipAndReoffersAtCap() {
  Pet pet = hatchedPet(56);  // Menki
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
  pet.ageMinutes = 26 * MINUTES_PER_LEVEL;  // Lv.27
  EXPECT_TRUE(!pet.evolutionUnlocked());
  EXPECT_TRUE(!pet.wantEvolveButton());

  pet.ageMinutes = 27 * MINUTES_PER_LEVEL;  // Lv.28
  pet.joy = 10;
  pet.energy = 10;
  EXPECT_TRUE(pet.evolutionUnlocked());
  EXPECT_TRUE(pet.wantEvolveButton());
  EXPECT_TRUE(!pet.canEvolveNow());

  pet.declineEvolve();
  EXPECT_TRUE(!pet.wantEvolveButton());
  pet.resetEvolutionDeferral();
  EXPECT_TRUE(pet.wantEvolveButton());
  pet.declineEvolve();
  pet.ageMinutes = 28 * MINUTES_PER_LEVEL;  // Lv.29
  pet.joy = 80;
  pet.energy = 80;
  EXPECT_TRUE(pet.wantEvolveButton());
  EXPECT_TRUE(pet.canEvolveNow());

  pet.ageMinutes = 99UL * MINUTES_PER_LEVEL;  // Lv.100
  pet.declineEvolve();
  EXPECT_TRUE(!pet.wantEvolveButton());
  pet.ageMinutes += 1440;
  EXPECT_TRUE(pet.wantEvolveButton());
}

static void testGolbatShowsEvolveCtaWithoutBond() {
  Pet pet = hatchedPet(42);  // Golbat -> Crobat via bond
  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
  pet.bond = 10;
  pet.ageMinutes = 99UL * MINUTES_PER_LEVEL;  // Lv.100

  EXPECT_TRUE(pet.hasEvolutionPath(42));
  EXPECT_TRUE(pet.evolutionLevelReached());
  EXPECT_TRUE(pet.wantEvolveButton());
  EXPECT_TRUE(pet.evolutionNeedsMoreBond());
  EXPECT_TRUE(!pet.evolutionUnlocked());
  EXPECT_TRUE(!pet.canEvolveNow());
  EXPECT_TRUE(!pet.canFarewellNow());

  pet.bond = 50;
  EXPECT_TRUE(!pet.evolutionNeedsMoreBond());
  EXPECT_TRUE(pet.evolutionUnlocked());
  EXPECT_TRUE(pet.canEvolveNow());
}

static void testCareMistakeDelaysEvolution() {
  Pet pet = hatchedPet(4);
  pet.ageMinutes = 15 * MINUTES_PER_LEVEL;
  pet.careMistakes = 1;

  EXPECT_TRUE(!pet.canEvolveNow());

  pet.ageMinutes = 16 * MINUTES_PER_LEVEL;
  EXPECT_TRUE(pet.canEvolveNow());
}

static void testTrainingRewardsClampAndAffectNeeds() {
  Pet pet = hatchedPet(7);
  pet.trAtk = 95;
  pet.energy = 50;
  pet.fullness = 50;
  pet.weight = 30;

  uint8_t gain = pet.trainStrength(100);

  EXPECT_EQ(gain, 18);
  EXPECT_EQ(pet.trAtk, 100);
  EXPECT_EQ(pet.energy, 38);
  EXPECT_EQ(pet.fullness, 45);
  EXPECT_EQ(pet.weight, 0);
}

static void testCatchRewardTrainsSpeedAndRecord() {
  Pet pet = hatchedPet(7);
  pet.trSpe = 98;
  pet.energy = 20;
  pet.fullness = 9;
  pet.catchHi = 12;

  uint8_t gain = pet.applyCatchResult(18);

  EXPECT_EQ(gain, 6);
  EXPECT_EQ(pet.trSpe, 100);
  EXPECT_EQ(pet.catchHi, 18);
  EXPECT_TRUE(pet.energy >= 5);
  EXPECT_TRUE(pet.fullness >= 5);

  pet.applyCatchResult(5);
  EXPECT_EQ(pet.catchHi, 18);
}

static void testGuessRecordsWithoutCatchingPokemon() {
  Pet pet = hatchedPet(7);
  pet.catchHi = 2;
  uint16_t caught = pet.caughtCount();
  EXPECT_EQ(pet.applyGuessResult(6), 2);
  EXPECT_EQ(pet.catchHi, 6);
  EXPECT_EQ(pet.caughtCount(), caught);
  pet.applyGuessResult(3);
  EXPECT_EQ(pet.catchHi, 6);
}

static void testRpsJoyAndEnergyReward() {
  Pet winner = hatchedPet(4);
  winner.joy = 35;
  winner.energy = 60;
  winner.applyRpsResult(true);
  EXPECT_EQ(winner.joy, 85);
  EXPECT_EQ(winner.energy, 50);

  Pet loser = hatchedPet(4);
  loser.joy = 85;
  loser.energy = 8;
  loser.applyRpsResult(false);
  EXPECT_EQ(loser.joy, 100);
  EXPECT_EQ(loser.energy, 5);
}

static void testMemoRewardTrainsDefenseAndRecord() {
  Pet pet = hatchedPet(1);
  pet.trDef = 99;
  pet.energy = 12;
  pet.fullness = 7;
  pet.memoHi = 4;
  pet.bond = 1;

  uint8_t gain = pet.applyMemoResult(9);

  EXPECT_EQ(gain, 4);
  EXPECT_EQ(pet.trDef, 100);
  EXPECT_EQ(pet.memoHi, 9);
  EXPECT_TRUE(pet.energy >= 5);
  EXPECT_TRUE(pet.fullness >= 5);
  EXPECT_TRUE(pet.bond >= 3);

  pet.applyMemoResult(3);
  EXPECT_EQ(pet.memoHi, 9);
}

static void testCleanRewardImprovesHygieneAndRecord() {
  Pet pet = hatchedPet(7);
  pet.hygiene = 40;
  pet.energy = 12;
  pet.poops = 2;
  pet.cleanHi = 5;

  uint8_t gain = pet.applyCleanResult(9);

  EXPECT_EQ(gain, 4);
  EXPECT_EQ(pet.hygiene, 87);
  EXPECT_EQ(pet.cleanHi, 9);
  EXPECT_EQ(pet.poops, 1);
  EXPECT_TRUE(pet.energy >= 8);
}

static void testTypeRewardTrainsAttackAndRecord() {
  Pet pet = hatchedPet(4);
  pet.trAtk = 99;
  pet.energy = 12;
  pet.fullness = 7;
  pet.typeHi = 3;

  uint8_t gain = pet.applyTypeResult(12);

  EXPECT_EQ(gain, 3);
  EXPECT_EQ(pet.trAtk, 100);
  EXPECT_EQ(pet.typeHi, 12);
  EXPECT_TRUE(pet.energy >= 8);
  EXPECT_TRUE(pet.fullness >= 5);
}

static void testPetEventsRewardAndClamp() {
  Pet pet = hatchedPet(4);
  pet.fullness = 95;
  pet.joy = 98;

  EXPECT_TRUE(pet.applyPetEvent(PET_EVENT_BERRY));
  EXPECT_EQ(pet.fullness, 100);
  EXPECT_EQ(pet.joy, 100);

  pet.bond = 99;
  pet.joy = 95;
  EXPECT_TRUE(pet.applyPetEvent(PET_EVENT_HEART));
  EXPECT_EQ(pet.bond, 100);
  EXPECT_EQ(pet.joy, 100);

  pet.energy = 98;
  pet.hygiene = 50;
  pet.joy = 97;
  EXPECT_TRUE(pet.applyPetEvent(PET_EVENT_SPARKLE));
  EXPECT_EQ(pet.joy, 100);
  EXPECT_EQ(pet.hygiene, 53);
}

static void testPetEventsBlockedForEggAndCeremony() {
  Pet egg;
  EXPECT_TRUE(!egg.applyPetEvent(PET_EVENT_BERRY));

  Pet pet = hatchedPet(7);
  pet.ceremony = CER_FAREWELL;
  EXPECT_TRUE(!pet.applyPetEvent(PET_EVENT_HEART));
}

static void testPersonalityIsDerivedWithoutMutating() {
  Pet pet = hatchedPet(4);
  uint8_t joy = pet.joy;
  uint8_t energy = pet.energy;
  uint8_t fullness = pet.fullness;
  uint16_t wins = pet.battleWins;

  EXPECT_EQ(pet.personality(), PERS_BALANCED);
  EXPECT_EQ(pet.joy, joy);
  EXPECT_EQ(pet.energy, energy);
  EXPECT_EQ(pet.fullness, fullness);
  EXPECT_EQ(pet.battleWins, wins);

  Pet playful = hatchedPet(7);
  playful.catchHi = 18;
  EXPECT_EQ(playful.personality(), PERS_PLAYFUL);

  Pet brave = hatchedPet(25);
  brave.battleWins = 8;
  EXPECT_EQ(brave.personality(), PERS_BRAVE);

  Pet calm = hatchedPet(1);
  calm.bond = 45;
  calm.careMistakes = 1;
  EXPECT_EQ(calm.personality(), PERS_CALM);

  Pet lazy = hatchedPet(6);
  lazy.weight = 72;
  lazy.battleWins = 20;
  EXPECT_EQ(lazy.personality(), PERS_LAZY);
}

static void testDailyGoalsProgressAndReset() {
  Pet pet = hatchedPet(4);
  pet.setClock(86400);
  pet.ensureDailyGoals();

  EXPECT_EQ(pet.dailyGoalType[0], DAILY_GOAL_CARE);
  EXPECT_EQ(pet.dailyGoalType[1], DAILY_GOAL_PLAY);
  EXPECT_EQ(pet.dailyGoalType[2], DAILY_GOAL_CATCH);
  EXPECT_TRUE(!pet.dailyGoalComplete(0));

  pet.feedCandy();
  EXPECT_EQ(pet.dailyGoalProgress[0], 1);
  EXPECT_TRUE(pet.dailyGoalComplete(0));

  pet.playResult(10);
  EXPECT_EQ(pet.dailyGoalProgress[1], 1);
  EXPECT_TRUE(pet.dailyGoalComplete(1));

  pet.applyCatchResult(3);
  EXPECT_EQ(pet.dailyGoalProgress[2], 3);
  EXPECT_TRUE(!pet.dailyGoalComplete(2));
  pet.applyCatchResult(3);
  EXPECT_EQ(pet.dailyGoalProgress[2], 5);
  EXPECT_TRUE(pet.dailyGoalComplete(2));

  pet.setClock(2 * 86400);
  pet.ensureDailyGoals();
  EXPECT_EQ(pet.dailyGoalDay, 2U);
  EXPECT_EQ(pet.dailyGoalDone, 0);
  EXPECT_EQ(pet.dailyGoalProgress[0], 0);
}

static void testDailyBattleGoalCompletesOnWinOnly() {
  Pet pet = hatchedPet(4);
  pet.setClock(3 * 86400);
  pet.ensureDailyGoals();

  EXPECT_EQ(pet.dailyGoalType[2], DAILY_GOAL_BATTLE);
  pet.applyBattleLoss();
  EXPECT_EQ(pet.dailyGoalProgress[2], 0);
  EXPECT_TRUE(!pet.dailyGoalComplete(2));

  pet.applyBattleWin(66, false);
  EXPECT_EQ(pet.dailyGoalProgress[2], 1);
  EXPECT_TRUE(pet.dailyGoalComplete(2));
}

static void testCaughtDexIsSeparateFromRaisedDex() {
  Pet pet = hatchedPet(4);

  EXPECT_EQ(pet.caughtCount(), 0);
  EXPECT_EQ(pet.knownDexCount(), 1);
  EXPECT_TRUE(!pet.isRegistered(66));

  pet.registerCaught(66);
  EXPECT_TRUE(pet.isCaught(66));
  EXPECT_TRUE(!pet.isRegistered(66));
  EXPECT_EQ(pet.caughtCount(), 1);
  EXPECT_EQ(pet.knownDexCount(), 2);

  pet.registerCaught(66);
  EXPECT_EQ(pet.caughtCount(), 1);
  EXPECT_EQ(pet.knownDexCount(), 2);
}

static void testCaughtPokemonAdvanceDailyCatchGoal() {
  Pet pet = hatchedPet(4);
  pet.setClock(86400);
  pet.ensureDailyGoals();

  EXPECT_EQ(pet.dailyGoalType[2], DAILY_GOAL_CATCH);
  EXPECT_EQ(pet.dailyGoalProgress[2], 0);

  pet.registerCaught(66);
  EXPECT_EQ(pet.dailyGoalProgress[2], 1);
  EXPECT_TRUE(!pet.dailyGoalComplete(2));

  pet.registerCaught(67);
  EXPECT_EQ(pet.dailyGoalProgress[2], 2);
  EXPECT_TRUE(!pet.dailyGoalComplete(2));
}

static void testDexRewardsApplyOnceAndCap() {
  Pet pet = hatchedPet(4);
  pet.joy = 98;

  for (int16_t dex = 10; dex <= 18; dex++) pet.registerCaught(dex);

  EXPECT_EQ(pet.knownDexCount(), 10);
  EXPECT_EQ(pet.dexRewardMask & 0x01, 0x01);
  EXPECT_EQ(pet.joy, 100);
  uint16_t mask = pet.dexRewardMask;
  uint8_t joy = pet.joy;

  EXPECT_EQ(pet.applyDexRewards(), 0);
  EXPECT_EQ(pet.dexRewardMask, mask);
  EXPECT_EQ(pet.joy, joy);

  for (int16_t dex = 19; dex <= 33; dex++) pet.registerCaught(dex);
  EXPECT_EQ(pet.knownDexCount(), 25);
  EXPECT_TRUE((pet.dexRewardMask & 0x02) != 0);
  EXPECT_TRUE(pet.bond > 0);
}

static void testCollectionRanksAndFrameSelection() {
  Pet pet = hatchedPet(4);
  EXPECT_EQ(pet.collectionRank(), 0);
  EXPECT_EQ(pet.unlockedCollectionFrameCount(), 1);
  EXPECT_TRUE(pet.setCollectionFrame(0));
  EXPECT_TRUE(!pet.setCollectionFrame(1));

  for (int16_t dex = 5; dex <= 13; dex++) pet.registerCaught(dex);
  EXPECT_EQ(pet.knownDexCount(), 10);
  EXPECT_EQ(pet.collectionRank(), 1);
  EXPECT_EQ(pet.unlockedCollectionFrameCount(), 2);
  EXPECT_TRUE(pet.setCollectionFrame(1));
  EXPECT_EQ(pet.collectionFrame, 1);
  EXPECT_TRUE(!pet.setCollectionFrame(2));

  for (int16_t dex = 14; dex <= 28; dex++) pet.registerCaught(dex);
  EXPECT_EQ(pet.knownDexCount(), 25);
  EXPECT_EQ(pet.collectionRank(), 2);
  EXPECT_TRUE(pet.setCollectionFrame(2));
  EXPECT_EQ(pet.collectionFrame, 2);

  pet.registerCaught(28);  // bereits bekannt: kein doppelter Fortschritt
  EXPECT_EQ(pet.knownDexCount(), 25);
}

static void testSpeciesChirpProfilesAreValidAndIndividual() {
  uint16_t previousSignature = 0;
  for (int16_t dex = 1; dex <= DEX_COUNT; dex++) {
    SpeciesChirpProfile profile{};
    EXPECT_TRUE(speciesChirpProfile(dex, &profile));
    EXPECT_EQ(profile.count, 4);
    for (uint8_t i = 0; i < profile.count; i++) {
      EXPECT_TRUE(profile.notes[i].frequency >= 140 && profile.notes[i].frequency <= 2600);
      EXPECT_TRUE(profile.notes[i].durationMs >= 50 && profile.notes[i].durationMs <= 110);
      EXPECT_TRUE(profile.notes[i].volume >= 70 && profile.notes[i].volume <= 100);
      EXPECT_TRUE(profile.notes[i].wave <= CHIRP_SOFT);
    }
    uint16_t signature = profile.notes[2].frequency;
    EXPECT_TRUE(dex == 1 || signature != previousSignature);
    previousSignature = signature;
  }
  SpeciesChirpProfile invalid{};
  EXPECT_TRUE(!speciesChirpProfile(0, &invalid));
  EXPECT_TRUE(!speciesChirpProfile(DEX_COUNT + 1, &invalid));
  EXPECT_TRUE(!speciesChirpProfile(25, nullptr));
}

static void testPetInteractionCooldownAndPersonalityBonus() {
  Pet pet = hatchedPet(1);
  pet.ageMinutes = 20;
  pet.joy = 50;
  pet.bond = 10;

  uint8_t first = pet.interactPet(true);
  EXPECT_TRUE((first & PET_INTERACT_JOY) != 0);
  EXPECT_TRUE((first & PET_INTERACT_BOND) != 0);
  EXPECT_EQ(pet.joy, 52);
  EXPECT_EQ(pet.bond, 11);

  uint8_t again = pet.interactPet(true);
  EXPECT_EQ(again, PET_INTERACT_NONE);
  EXPECT_EQ(pet.joy, 52);
  EXPECT_EQ(pet.bond, 11);

  pet.ageMinutes = 30;
  pet.catchHi = 18;  // playful: more joy
  uint8_t later = pet.interactPet(false);
  EXPECT_TRUE((later & PET_INTERACT_JOY) != 0);
  EXPECT_EQ(pet.joy, 56);
}

static void testNewPetResetsInteractionAndDecisionDeferrals() {
  Pet pet = hatchedPet(4);
  pet.ageMinutes = 500;
  EXPECT_TRUE(pet.interactPet(false) != PET_INTERACT_NONE);
  pet.ageMinutes = 15 * MINUTES_PER_LEVEL;
  pet.declineEvolve();

  pet.newEgg();
  pet.chooseStarter(4);
  pet.eggTap();
  pet.eggTap();
  pet.eggTap();
  pet.ageMinutes = 1;
  EXPECT_TRUE(pet.interactPet(false) != PET_INTERACT_NONE);
  pet.ageMinutes = 15 * MINUTES_PER_LEVEL;
  EXPECT_TRUE(pet.wantEvolveButton());

  pet.newEgg();
  pet.chooseStarter(6);
  pet.eggTap();
  pet.eggTap();
  pet.eggTap();
  pet.ageMinutes = FAREWELL_AGE_MIN;
  pet.declineFarewell();
  pet.newEgg();
  pet.chooseStarter(6);
  pet.eggTap();
  pet.eggTap();
  pet.eggTap();
  pet.ageMinutes = FAREWELL_AGE_MIN;
  EXPECT_TRUE(pet.wantFarewellButton());
}

static void testLevelCapsAtOneHundred() {
  Pet pet = hatchedPet(4);
  pet.ageMinutes = 99UL * MINUTES_PER_LEVEL;
  EXPECT_EQ(pet.level(), 100);
  pet.ageMinutes = 300UL * MINUTES_PER_LEVEL;
  EXPECT_EQ(pet.level(), 100);
}

static void testCeremonyCompletesToNewEgg() {
  Pet pet = hatchedPet(6);
#ifdef TAMAPOKE_LOCAL_TEST
  pet.addTestCoins(7);
#endif
  gMockMillis = 100;
  pet.startFarewell();
  EXPECT_EQ(pet.ceremony, CER_FAREWELL);
  gMockMillis += CEREMONY_MS + 1;
  EXPECT_TRUE(pet.update(gMockMillis));
  EXPECT_TRUE(pet.isEgg());
  EXPECT_EQ(pet.lastEnd, CER_FAREWELL);
  EXPECT_EQ(pet.coins, 0);
  gMockMillis = 0;
}

static void testDeadlineHelpersHandleMillisRollover() {
  uint32_t beforeWrap = UINT32_MAX - 20U;
  uint32_t deadline = beforeWrap + 40U;
  EXPECT_TRUE(deadlineActive(beforeWrap, deadline));
  EXPECT_TRUE(!deadlineReached(beforeWrap, deadline));
  EXPECT_EQ(deadlineRemaining(beforeWrap, deadline), 40U);
  uint32_t afterWrap = 20U;
  EXPECT_TRUE(!deadlineActive(afterWrap, deadline));
  EXPECT_TRUE(deadlineReached(afterWrap, deadline));
  EXPECT_EQ(deadlineRemaining(afterWrap, deadline), 0U);
}

static void testCatchChanceAndRolls() {
  Pet pet = hatchedPet(4);
  pet.bond = 40;

  uint8_t common = pet.catchChanceForWild(66, 5, 5, false);
  uint8_t rare = pet.catchChanceForWild(95, 5, 5, false);
  uint8_t highLevel = pet.catchChanceForWild(66, 12, 5, false);
  uint8_t close = pet.catchChanceForWild(66, 5, 5, true);

  EXPECT_TRUE(common > rare);
  EXPECT_TRUE(highLevel < common);
  EXPECT_TRUE(close > common);
  EXPECT_EQ(pet.catchChanceForWild(144, 5, 5, true), 0);

  EXPECT_TRUE(pet.tryCatchWild(66, 5, 5, false, common - 1));
  EXPECT_TRUE(pet.isCaught(66));
  EXPECT_TRUE(!pet.tryCatchWild(95, 5, 5, false, 99));
  EXPECT_TRUE(!pet.isCaught(95));
  EXPECT_TRUE(!pet.tryCatchWild(144, 5, 5, true, 0));
  EXPECT_TRUE(!pet.isCaught(144));
}

static void testRespectCatchIsLimitedAndHasNoCareReward() {
  Pet pet = hatchedPet(4);
  pet.bond = 40;
  pet.joy = 50;

  uint8_t normal = pet.catchChanceForWild(66, 5, 5, true);
  uint8_t respect = pet.respectCatchChanceForWild(66, 5, 5);

  EXPECT_TRUE(respect < normal);
  EXPECT_TRUE(respect >= 5);
  EXPECT_TRUE(respect <= 25);
  EXPECT_EQ(pet.respectCatchChanceForWild(144, 5, 5), 0);

  EXPECT_TRUE(pet.tryRespectCatchWild(66, 5, 5, respect - 1));
  EXPECT_TRUE(pet.isCaught(66));
  EXPECT_EQ(pet.joy, 50);
  EXPECT_EQ(pet.bond, 40);
}

static void testCareBonusCapsStreakContribution() {
  Pet pet;
  pet.streak = 99;
  pet.bond = 100;

  EXPECT_EQ(pet.careBonus(), 14);
}

static void testFarewellAndRunawayReadiness() {
  Pet pet = hatchedPet(6);
  pet.ageMinutes = FAREWELL_AGE_MIN;

  EXPECT_TRUE(pet.canFarewellNow());

  pet.sleeping = true;
  EXPECT_TRUE(!pet.canFarewellNow());

  pet.sleeping = false;
  pet.dbgRunawayReady();
  EXPECT_TRUE(pet.canRunawayNow());
}

static void testBattleRewardsAndProgression() {
  Pet pet = hatchedPet(25);
  pet.trDef = 99;
  pet.joy = 50;
  pet.energy = 25;
  pet.fullness = 12;
  pet.bond = 4;

  BattleReward common = pet.applyBattleWin(66, false);  // MACHOP: high ATK -> trains DEF

  EXPECT_EQ(common.stat, BATTLE_REWARD_DEF);
  EXPECT_EQ(common.amount, 1);
  EXPECT_EQ(pet.trDef, 100);
  EXPECT_EQ(pet.joy, 58);
  EXPECT_EQ(pet.energy, 20);
  EXPECT_EQ(pet.fullness, 10);
  EXPECT_TRUE(pet.bond >= 6);
  EXPECT_EQ(pet.battleWins, 1);
  EXPECT_EQ(pet.battleStreak, 1);
  EXPECT_EQ(pet.bestBattleStreak, 1);

  pet.trAtk = 98;
  BattleReward rare = pet.applyBattleWin(95, false);  // ONIX: rare, high DEF -> trains ATK

  EXPECT_EQ(rare.stat, BATTLE_REWARD_ATK);
  EXPECT_EQ(rare.amount, 2);
  EXPECT_EQ(pet.trAtk, 100);
  EXPECT_EQ(pet.battleWins, 2);
  EXPECT_EQ(pet.battleStreak, 2);
  EXPECT_EQ(pet.bestBattleStreak, 2);

  BattleReward close = pet.applyBattleWin(100, true);  // VOLTORB: high SPE -> trains SPE
  EXPECT_EQ(close.stat, BATTLE_REWARD_SPE);
  EXPECT_EQ(close.amount, 2);
  EXPECT_EQ(pet.battleStreak, 3);
  EXPECT_EQ(pet.bestBattleStreak, 3);

  pet.joy = 21;
  pet.energy = 22;
  pet.fullness = 11;
  pet.applyBattleLoss();

  EXPECT_EQ(pet.battleLosses, 1);
  EXPECT_EQ(pet.battleStreak, 0);
  EXPECT_EQ(pet.bestBattleStreak, 3);
  EXPECT_EQ(pet.joy, 20);
  EXPECT_EQ(pet.energy, 20);
  EXPECT_EQ(pet.fullness, 10);
}

static void testExpeditionStartAndClaim() {
  Pet pet = hatchedPet(4);
  pet.energy = 100;

  EXPECT_TRUE(pet.canStartExpedition(15, 1000));
  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 2));
  EXPECT_EQ(pet.energy, 88);
  EXPECT_EQ(pet.expeditionEndEpoch, 1900u);
  EXPECT_EQ(pet.expeditionRewardItem, EXP_ITEM_CARE);
  EXPECT_TRUE(pet.expeditionActive(1899));
  EXPECT_TRUE(!pet.expeditionReady(1899));
  EXPECT_TRUE(!pet.startExpedition(30, 1100, 0));
  EXPECT_EQ(pet.claimExpedition(1899), EXP_ITEM_NONE);

  EXPECT_EQ(pet.claimExpedition(1900), EXP_ITEM_CARE);
  EXPECT_EQ(pet.itemCounts[EXP_ITEM_CARE], 1);
  EXPECT_EQ(pet.expeditionEndEpoch, 0u);
  EXPECT_EQ(pet.expeditionRewardItem, EXP_ITEM_NONE);
}

static void testHoennExpeditionSitesSealsAndMedal() {
  Pet pet = hatchedPet(252);
  pet.energy = 100;
  EXPECT_TRUE(!pet.startExpedition(15, 1000, 99, 0, EXP_SITE_NONE));
  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 0, EXP_SITE_COAST));
  EXPECT_EQ(pet.expeditionRewardItem, EXP_ITEM_ENERGY);
  EXPECT_EQ(pet.claimExpedition(1900), EXP_ITEM_ENERGY);
  EXPECT_TRUE(pet.hasHoennSeal(EXP_SITE_COAST));
  EXPECT_EQ(pet.hoennSealCount(), 1);

  pet.energy = 100;
  EXPECT_TRUE(pet.startExpedition(15, 2000, 0, 3, EXP_SITE_VOLCANO));
  EXPECT_EQ(pet.expeditionRewardItem, EXP_ITEM_TRAIN);
  EXPECT_EQ(pet.claimExpedition(2900), EXP_ITEM_TRAIN);
  EXPECT_TRUE(pet.hasHoennSeal(EXP_SITE_VOLCANO));

  pet.energy = 100;
  EXPECT_TRUE(pet.startExpedition(15, 3000, 99, 0, EXP_SITE_FOREST));
  EXPECT_EQ(pet.expeditionRewardItem, EXP_ITEM_CARE);
  EXPECT_EQ(pet.claimExpedition(3900), EXP_ITEM_CARE);
  EXPECT_EQ(pet.hoennSealCount(), 3);
  EXPECT_TRUE(!pet.hasMedal(MED_HOENN_EXPLORER)); // retired ninth medal
  uint8_t backup[Pet::BACKUP_MAX_BYTES] = {};
  size_t backupSize = pet.exportBackup(backup, sizeof(backup));
  Pet restored;
  EXPECT_TRUE(restored.importBackup(backup, backupSize));
  EXPECT_EQ(restored.hoennSealCount(), 3);
  EXPECT_TRUE(!restored.hasMedal(MED_HOENN_EXPLORER));
  // Older saves may already contain the ninth medal; preserve it on backup.
  pet.medals |= MED_HOENN_EXPLORER;
  backupSize = pet.exportBackup(backup, sizeof(backup));
  EXPECT_TRUE(restored.importBackup(backup, backupSize));
  EXPECT_TRUE(restored.hasMedal(MED_HOENN_EXPLORER));
}

static void testExpeditionRequirementsAndTrainingChances() {
  Pet egg;
  EXPECT_TRUE(!egg.canStartExpedition(15, 1000));
  EXPECT_EQ(egg.itemCounts[0], 0);

  Pet pet = hatchedPet(1);
  pet.energy = 100;
  EXPECT_EQ(Pet::expeditionEnergyCost(15), 12);
  EXPECT_EQ(Pet::expeditionEnergyCost(30), 20);
  EXPECT_EQ(Pet::expeditionEnergyCost(60), 32);
  EXPECT_EQ(Pet::expeditionEnergyCost(20), 255);
  EXPECT_EQ(pet.expeditionTrainingChance(15), 8);
  EXPECT_EQ(pet.expeditionTrainingChance(30), 15);
  EXPECT_EQ(pet.expeditionTrainingChance(60), 25);

  pet.fullness = pet.joy = pet.energy = pet.hygiene = 60;
  pet.bond = 20;
  EXPECT_EQ(pet.expeditionTrainingChance(15), 13);
  EXPECT_EQ(pet.expeditionTrainingChance(30), 22);
  EXPECT_EQ(pet.expeditionTrainingChance(60), 35);

  pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
  pet.bond = 50;
  EXPECT_EQ(pet.expeditionTrainingChance(15), 18);
  EXPECT_EQ(pet.expeditionTrainingChance(30), 30);
  EXPECT_EQ(pet.expeditionTrainingChance(60), 45);

  pet.sleeping = true;
  EXPECT_TRUE(!pet.canStartExpedition(15, 1000));
  pet.sleeping = false;
  pet.energy = 11;
  EXPECT_TRUE(!pet.canStartExpedition(15, 1000));
  pet.energy = 100;
  pet.ceremony = CER_FAREWELL;
  EXPECT_TRUE(!pet.canStartExpedition(15, 1000));
  pet.ceremony = CER_NONE;
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) pet.itemCounts[i] = EXP_ITEM_MAX;
  EXPECT_TRUE(pet.expeditionInventoryFull());
  EXPECT_TRUE(!pet.canStartExpedition(15, 1000));
}

static void testExpeditionItemsCapAndConsumeSafely() {
  Pet pet = hatchedPet(7);
  pet.itemCounts[EXP_ITEM_SNACK] = 1;
  pet.fullness = 90;
  pet.joy = 98;
  EXPECT_TRUE(pet.useExpeditionItem(EXP_ITEM_SNACK));
  EXPECT_EQ(pet.fullness, 100);
  EXPECT_EQ(pet.joy, 100);
  EXPECT_EQ(pet.itemCounts[EXP_ITEM_SNACK], 0);

  pet.itemCounts[EXP_ITEM_ENERGY] = 1;
  pet.energy = 80;
  EXPECT_TRUE(pet.useExpeditionItem(EXP_ITEM_ENERGY));
  EXPECT_EQ(pet.energy, 100);

  pet.itemCounts[EXP_ITEM_CARE] = 1;
  pet.hygiene = 80;
  pet.poops = 1;
  EXPECT_TRUE(pet.useExpeditionItem(EXP_ITEM_CARE));
  EXPECT_EQ(pet.hygiene, 100);
  EXPECT_EQ(pet.poops, 0);

  pet.itemCounts[EXP_ITEM_TRAIN] = 1;
  pet.trAtk = 99;
  EXPECT_TRUE(!pet.useExpeditionItem(EXP_ITEM_TRAIN));
  EXPECT_EQ(pet.itemCounts[EXP_ITEM_TRAIN], 1);
  EXPECT_TRUE(pet.useExpeditionItem(EXP_ITEM_TRAIN, TRAIN_STAT_ATK));
  EXPECT_EQ(pet.trAtk, 100);
  EXPECT_EQ(pet.itemCounts[EXP_ITEM_TRAIN], 0);

  pet.itemCounts[EXP_ITEM_TRAIN] = 1;
  pet.trAtk = pet.trDef = pet.trSpe = 100;
  EXPECT_TRUE(!pet.useExpeditionItem(EXP_ITEM_TRAIN, TRAIN_STAT_DEF));
  EXPECT_EQ(pet.itemCounts[EXP_ITEM_TRAIN], 1);
}

static void testExpeditionHudStates() {
  Pet egg;
  EXPECT_EQ(egg.expeditionHudState(1000), EXP_HUD_HIDDEN);

  Pet pet = hatchedPet(4);
  EXPECT_EQ(pet.expeditionHudState(1000), EXP_HUD_HIDDEN);

  pet.itemCounts[EXP_ITEM_SNACK] = 2;
  pet.itemCounts[EXP_ITEM_TRAIN] = 1;
  EXPECT_EQ(pet.expeditionItemCount(), 3);
  EXPECT_EQ(pet.expeditionHudState(1000), EXP_HUD_BAG);

  pet.expeditionEndEpoch = 1100;
  pet.expeditionRewardItem = EXP_ITEM_CARE;
  EXPECT_EQ(pet.expeditionHudState(1099), EXP_HUD_ACTIVE);
  EXPECT_EQ(pet.expeditionHudState(1100), EXP_HUD_READY);

  pet.ceremony = CER_FAREWELL;
  EXPECT_EQ(pet.expeditionHudState(1100), EXP_HUD_HIDDEN);
}

static const uint32_t kNoonEpoch = 1767276000UL;   // 2026-01-01 14:00 UTC
static const uint32_t kNightEpoch = 1767225600UL;  // 2026-01-01 00:00 UTC
static const uint32_t kMorningEpoch = 1767254400UL; // 2026-01-01 08:00 UTC

static void testDayphaseHelpers() {
  EXPECT_EQ(sceneHourFromEpoch(0), 13);
  EXPECT_EQ(sceneHourFromEpoch(kNoonEpoch), 14);
  EXPECT_EQ(sceneHourFromEpoch(kNightEpoch), 0);
  EXPECT_EQ(sceneHourFromEpoch(kMorningEpoch), 8);
  EXPECT_EQ(dayPhaseFromEpoch(kMorningEpoch), 0);
  EXPECT_EQ(dayPhaseFromEpoch(kNoonEpoch), 1);
  EXPECT_EQ(dayPhaseFromEpoch(kNightEpoch), 3);
  EXPECT_EQ(nightFoodDrop(kNoonEpoch), 2);
  EXPECT_EQ(nightFoodDrop(kNightEpoch), 1);
  EXPECT_TRUE(isVisualNight(20, false));
  EXPECT_TRUE(!isVisualNight(14, false));
  EXPECT_TRUE(isVisualNight(14, true));
}

static void testNightHungerDropsSlowerWhenAwake() {
  Pet dayPet = hatchedPet(4);
  dayPet.fullness = 80;
  dayPet.sleeping = false;
  dayPet.lastSeenEpoch = kNoonEpoch;
  gMockMillis = 0;
  EXPECT_TRUE(dayPet.update(PET_TICK_MS));
  EXPECT_EQ(dayPet.fullness, 80);  // no fractional point until a scheduled drop

  Pet nightPet = hatchedPet(4);
  nightPet.fullness = 80;
  nightPet.sleeping = false;
  nightPet.lastSeenEpoch = kNightEpoch;
  gMockMillis = 0;
  EXPECT_TRUE(nightPet.update(PET_TICK_MS));
  EXPECT_EQ(nightPet.fullness, 80);
  gMockMillis = 0;
}

static void testOfflineNightHungerUsesHourOfEachMinute() {
  Pet pet = hatchedPet(4);
  pet.setClock(kNightEpoch);
  pet.fullness = 80;
  pet.sleeping = false;
  pet.syncClock(kNightEpoch + 5UL * 60UL);
  EXPECT_EQ(pet.fullness, 78);

  Pet dayPet = hatchedPet(4);
  dayPet.setClock(kNoonEpoch);
  dayPet.fullness = 80;
  dayPet.sleeping = false;
  dayPet.syncClock(kNoonEpoch + 5UL * 60UL);
  EXPECT_EQ(dayPet.fullness, 76);
}

static void testPoopChanceOnlyEveryThirtyMinutes() {
  Pet pet = hatchedPet(4);
  pet.ageMinutes = 0;
  pet.fullness = 100;
  pet.poops = 0;
  pet.lastSeenEpoch = kNoonEpoch;
  pet.update(29UL * PET_TICK_MS);
  EXPECT_EQ(pet.poops, 0);
  pet.update(30UL * PET_TICK_MS);
  EXPECT_EQ(pet.poops, 1);  // test RNG always returns 0 (<15)
  pet.update(59UL * PET_TICK_MS);
  EXPECT_EQ(pet.poops, 1);
  pet.update(60UL * PET_TICK_MS);
  EXPECT_EQ(pet.poops, 2);
  pet.fullness = 100;  // the chance requires HNG above 40
  pet.update(90UL * PET_TICK_MS);
  EXPECT_EQ(pet.poops, 3);  // cap remains in effect
  pet.update(120UL * PET_TICK_MS);
  EXPECT_EQ(pet.poops, 3);
}

static void testAwakeBaselineDrainTimes() {
  struct Band { uint32_t age; uint8_t level; uint8_t hours[4]; };
  const Band bands[] = {
    { 0, 1, { 2, 6, 6, 4 } },
    { 2520, 12, { 4, 14, 10, 6 } },
    { 7920, 37, { 6, 12, 12, 8 } },
    { 16800, 78, { 10, 8, 12, 10 } },
  };
  for (const auto &band : bands) {
    for (int stat = 0; stat < 4; stat++) {
      Pet pet = hatchedPet(4);
      pet.ageMinutes = band.age;
      pet.lastSeenEpoch = kNoonEpoch;
      pet.fullness = pet.energy = pet.hygiene = pet.joy = 100;
      EXPECT_EQ(pet.level(), band.level);
      int minutes = band.hours[stat] * 60;
      for (int i = 1; i <= minutes; i++) {
        pet.poops = 0;
        if (stat == 3) pet.fullness = pet.hygiene = 100; // isolate JOY
        pet.update((uint32_t)i * PET_TICK_MS);
        uint8_t value = stat == 0 ? pet.fullness : stat == 1 ? pet.energy :
                        stat == 2 ? pet.hygiene : pet.joy;
        // A full duration contains exactly 100 scheduled drops. The pet's
        // existing age phase may put the final drop a few minutes earlier.
        if (i == minutes) EXPECT_EQ(value, 0);
      }
    }
  }
}

static void testNeedsBandBoundaries() {
  struct Case { uint8_t level; uint8_t hours[4]; };
  const Case cases[] = {
    { 10, { 2, 6, 6, 4 } }, { 11, { 4, 14, 10, 6 } },
    { 35, { 4, 14, 10, 6 } }, { 36, { 6, 12, 12, 8 } },
    { 75, { 6, 12, 12, 8 } }, { 76, { 10, 8, 12, 10 } },
  };
  for (const auto &test : cases) {
    for (int stat = 0; stat < 4; stat++) {
      Pet pet = hatchedPet(4);
      pet.ageMinutes = (uint32_t)(test.level - 1) * MINUTES_PER_LEVEL + 1;
      pet.lastSeenEpoch = kNoonEpoch;
      pet.fullness = pet.energy = pet.hygiene = pet.joy = 100;
      EXPECT_EQ(pet.level(), test.level);
      for (int minute = 1; minute <= 120; minute++) {
        pet.poops = 0;
        if (stat == 2) pet.fullness = 0; // no new poops during HYG measurement
        if (stat == 3) pet.fullness = pet.hygiene = 100;
        pet.update((uint32_t)minute * PET_TICK_MS);
      }
      EXPECT_EQ(pet.level(), test.level);  // no crossing into next band
      uint8_t value = stat == 0 ? pet.fullness : stat == 1 ? pet.energy :
                      stat == 2 ? pet.hygiene : pet.joy;
      int expected = 100 - 12000 / (test.hours[stat] * 60);
      EXPECT_TRUE(abs((int)value - expected) <= 1);
    }
  }
}

static void testSlowerDrainDuringSleepAndOffline() {
  Pet sleepingPet = hatchedPet(4);
  sleepingPet.ageMinutes = 0;
  sleepingPet.sleeping = true;
  sleepingPet.fullness = sleepingPet.joy = sleepingPet.hygiene = 100;
  sleepingPet.update(12UL * PET_TICK_MS);
  EXPECT_EQ(sleepingPet.fullness, 99);
  EXPECT_EQ(sleepingPet.joy, 99);
  EXPECT_EQ(sleepingPet.hygiene, 100);
  sleepingPet.update(24UL * PET_TICK_MS);
  EXPECT_EQ(sleepingPet.hygiene, 99);

  Pet offline = hatchedPet(4);
  offline.ageMinutes = 0;
  offline.setClock(kNoonEpoch);
  offline.fullness = offline.joy = offline.energy = offline.hygiene = 100;
  offline.syncClock(kNoonEpoch + 24UL * 60UL);
  EXPECT_EQ(offline.fullness, 80);
  EXPECT_EQ(offline.joy, 90);
  EXPECT_EQ(offline.energy, 94);
  EXPECT_EQ(offline.hygiene, 94);
}

static void testShakePlayHasCooldownAndDailyCap() {
  Pet pet = hatchedPet(4);
  pet.joy = 50;
  pet.lastSeenEpoch = kNoonEpoch;
  gMockMillis = 1000;
  EXPECT_TRUE(pet.applyShake());
  EXPECT_EQ(pet.joy, 53);
  EXPECT_TRUE(!pet.applyShake());
  gMockMillis += 25000;
  EXPECT_TRUE(pet.applyShake());
  EXPECT_EQ(pet.joy, 56);

  pet.sleeping = true;
  gMockMillis += 25000;
  EXPECT_TRUE(!pet.applyShake());
  pet.sleeping = false;

  for (int i = 0; i < 6; i++) {
    gMockMillis += 25000;
    EXPECT_TRUE(pet.applyShake());
  }
  gMockMillis += 25000;
  EXPECT_TRUE(!pet.applyShake());
  gMockMillis = 0;
}

static void testWalkGivesCappedJoyAndBond() {
  Pet pet = hatchedPet(4);
  pet.joy = 40;
  pet.bond = 10;
  pet.lastSeenEpoch = kNoonEpoch;
  EXPECT_EQ(pet.applyWalk(40), 1);
  EXPECT_EQ(pet.joy, 41);
  EXPECT_EQ(pet.applyWalk(40 * 10), 5);
  EXPECT_EQ(pet.joy, 46);

  Pet bonded = hatchedPet(4);
  bonded.bond = 10;
  bonded.lastSeenEpoch = kNoonEpoch;
  bonded.applyWalk(150);
  EXPECT_EQ(bonded.bond, 11);
  bonded.applyWalk(150);
  EXPECT_EQ(bonded.bond, 12);
  bonded.applyWalk(150);
  EXPECT_EQ(bonded.bond, 12);

  Pet egg;
  egg.speciesId = -1;
  EXPECT_EQ(egg.applyWalk(80), 0);
}

static void testStepCounterRewardsAndDailyReset() {
  Pet pet = hatchedPet(4);
  pet.lastSeenEpoch = kNoonEpoch;
  pet.joy = 40;

  pet.applyWalk(500);
  EXPECT_EQ(pet.stepsToday, 500U);
  EXPECT_EQ(pet.stepsTotal, 500U);
  EXPECT_TRUE(pet.stepGoalComplete(0));
  EXPECT_EQ(pet.itemCounts[EXP_ITEM_SNACK], 1);

  pet.applyWalk(1500);
  EXPECT_EQ(pet.stepsToday, 2000U);
  EXPECT_TRUE(pet.stepGoalComplete(1));
  EXPECT_EQ(pet.itemCounts[EXP_ITEM_ENERGY], 1);

  pet.applyWalk(3000);
  EXPECT_EQ(pet.stepsToday, 5000U);
  EXPECT_TRUE(pet.stepGoalComplete(2));
  EXPECT_EQ(pet.itemCounts[EXP_ITEM_TRAIN], 1);
  EXPECT_EQ(pet.stepCatchBonus(), 5);
  EXPECT_EQ(pet.stepShinyChancePer4096(), 31);

  Pet longWalk = hatchedPet(7);
  longWalk.lastSeenEpoch = kNoonEpoch;
  longWalk.applyWalk(10000);
  EXPECT_EQ(longWalk.stepTrailRank(), 1);
  EXPECT_EQ(longWalk.stepShinyChancePer4096(), 33);
  longWalk.applyWalk(40000);
  EXPECT_EQ(longWalk.stepTrailRank(), 2);
  EXPECT_EQ(longWalk.stepCatchBonus(), 5);

  // Ein neuer RTC-Tag loescht nur den Tageswert, nicht den Gesamtwert.
  pet.setClock(kNoonEpoch + 86400UL);
  EXPECT_EQ(pet.stepsToday, 0U);
  EXPECT_EQ(pet.stepsTotal, 5000U);
  EXPECT_TRUE(!pet.stepGoalComplete(0));
}

static void testStepCounterWorksForEggAndShinyCatchRegistration() {
  Pet egg;
  egg.lastSeenEpoch = kNoonEpoch;
  EXPECT_EQ(egg.applyWalk(80), 0);
  EXPECT_EQ(egg.stepsToday, 80U);
  EXPECT_EQ(egg.stepsTotal, 80U);

  Pet pet = hatchedPet(4);
  EXPECT_TRUE(pet.tryCatchWild(25, 1, pet.level(), true, 0, true));
  EXPECT_TRUE(pet.isCaught(25));
  EXPECT_TRUE(pet.isShinyRegistered(25));
}

static void testMorningGreetingOncePerDay() {
  Pet pet = hatchedPet(4);
  pet.joy = 40;
  pet.lastSeenEpoch = kMorningEpoch;
  EXPECT_TRUE(pet.takeMorningGreeting());
  EXPECT_EQ(pet.joy, 42);
  EXPECT_TRUE(!pet.takeMorningGreeting());

  pet.lastSeenEpoch = kNoonEpoch;
  EXPECT_TRUE(!pet.takeMorningGreeting());
}

static bool hasEvolutionTarget(const Pet &pet, int16_t target) {
  for (uint8_t i = 0; i < pet.evolutionOptionCount(); i++)
    if (pet.evolutionOption(i) == target) return true;
  return false;
}

static void testGen2EvolutionBranches() {
  Pet eevee = hatchedPet(133);
  eevee.ageMinutes = 30 * MINUTES_PER_LEVEL;
  eevee.bond = 50;
  eevee.lastSeenEpoch = 1767276000UL;  // daytime
  EXPECT_EQ(eevee.evolutionOptionCount(), 4);
  EXPECT_TRUE(hasEvolutionTarget(eevee, 134));
  EXPECT_TRUE(hasEvolutionTarget(eevee, 135));
  EXPECT_TRUE(hasEvolutionTarget(eevee, 136));
  EXPECT_TRUE(hasEvolutionTarget(eevee, 196));
  EXPECT_TRUE(!hasEvolutionTarget(eevee, 197));

  eevee.lastSeenEpoch = 1767225600UL;  // night
  EXPECT_EQ(eevee.evolutionOptionCount(), 4);
  EXPECT_TRUE(hasEvolutionTarget(eevee, 197));
  EXPECT_TRUE(!hasEvolutionTarget(eevee, 196));

  Pet tyrogue = hatchedPet(236);
  tyrogue.ageMinutes = 20 * MINUTES_PER_LEVEL;
  tyrogue.geneAtk = tyrogue.geneDef = 100;
  tyrogue.trAtk = 80;
  EXPECT_EQ(tyrogue.evolutionOptionCount(), 1);
  EXPECT_EQ(tyrogue.evolutionOption(0), 106);
  tyrogue.trDef = 80;
  EXPECT_EQ(tyrogue.evolutionOptionCount(), 1);
  EXPECT_EQ(tyrogue.evolutionOption(0), 237);
}

static void testGen2StarterFamiliesAndDexCompletion() {
  EXPECT_EQ(DEX_TBL[152].evolvesTo, 153);
  EXPECT_EQ(DEX_TBL[153].evolvesTo, 154);
  EXPECT_EQ(DEX_TBL[155].evolvesTo, 156);
  EXPECT_EQ(DEX_TBL[156].evolvesTo, 157);
  EXPECT_EQ(DEX_TBL[158].evolvesTo, 159);
  EXPECT_EQ(DEX_TBL[159].evolvesTo, 160);
  EXPECT_EQ(DEX_TBL[152].bHp, 45);
  EXPECT_EQ(DEX_TBL[157].bSpe, 100);
  EXPECT_EQ(DEX_TBL[160].bAtk, 105);

  Pet pet = hatchedPet(152);
  EXPECT_EQ(pet.speciesId, 152);
  EXPECT_TRUE(pet.isRegistered(152));
  EXPECT_TRUE(!pet.isRegistered(160));

  for (int16_t dex = 1; dex <= DEX_COUNT; dex++) pet.registerCaught(dex);
  EXPECT_EQ(pet.knownDexCount(), DEX_COUNT);
  EXPECT_EQ(pet.collectionRank(), 10);
  EXPECT_EQ(pet.nextDexGoal(), DEX_COUNT);
  EXPECT_EQ(pet.unlockedCollectionFrameCount(), 11);
  EXPECT_TRUE(pet.setCollectionFrame(10));
}

static void testGen3DataAndEvolutionBranches() {
  EXPECT_EQ(DEX_TBL[252].evolvesTo, 253);
  EXPECT_EQ(DEX_TBL[255].evolvesTo, 256);
  EXPECT_EQ(DEX_TBL[258].evolvesTo, 259);
  EXPECT_EQ(DEX_TBL[299].evolvesTo, 0);  // Nosepass -> Probopass is Gen 4
  EXPECT_EQ(DEX_TBL[386].bAtk, 150);
  EXPECT_EQ(DEX_TBL[386].type1, TYPE_PSYCHIC);

  Pet wurmple = hatchedPet(265);
  wurmple.ageMinutes = 7 * MINUTES_PER_LEVEL;
  EXPECT_TRUE(hasEvolutionTarget(wurmple, 266));
  EXPECT_TRUE(hasEvolutionTarget(wurmple, 268));

  Pet nincada = hatchedPet(290);
  nincada.ageMinutes = 20 * MINUTES_PER_LEVEL;
  EXPECT_TRUE(hasEvolutionTarget(nincada, 291));
  EXPECT_TRUE(hasEvolutionTarget(nincada, 292));

  Pet azurill = hatchedPet(298);
  azurill.ageMinutes = 10 * MINUTES_PER_LEVEL;
  azurill.bond = 50;
  EXPECT_EQ(azurill.evolutionOptionCount(), 1);
  EXPECT_EQ(azurill.evolutionOption(0), 183);

  Pet feebas = hatchedPet(349);
  feebas.ageMinutes = 30 * MINUTES_PER_LEVEL;
  feebas.bond = 50;
  EXPECT_EQ(feebas.evolutionOptionCount(), 1);
  EXPECT_EQ(feebas.evolutionOption(0), 350);

  Pet clamperl = hatchedPet(366);
  clamperl.ageMinutes = 40 * MINUTES_PER_LEVEL;
  EXPECT_TRUE(hasEvolutionTarget(clamperl, 367));
  EXPECT_TRUE(hasEvolutionTarget(clamperl, 368));

  const int16_t highLevelEvolutions[][2] = {
    {305, 306}, {329, 330}, {364, 365}, {372, 373}, {375, 376}
  };
  const uint8_t expectedLevels[] = {42, 45, 44, 50, 45};
  for (size_t i = 0; i < sizeof(highLevelEvolutions) / sizeof(highLevelEvolutions[0]); i++) {
    Pet candidate = hatchedPet(highLevelEvolutions[i][0]);
    uint8_t required = candidate.evolutionRequiredLevelFor(highLevelEvolutions[i][1]);
    EXPECT_EQ(required, expectedLevels[i]);
    candidate.ageMinutes = (uint32_t)(required - 1) * MINUTES_PER_LEVEL;
    EXPECT_TRUE(hasEvolutionTarget(candidate, highLevelEvolutions[i][1]));
  }

  EXPECT_EQ(wurmple.evolutionRequiredLevelFor(266), 7);
  EXPECT_EQ(wurmple.evolutionRequiredLevelFor(268), 7);
  EXPECT_EQ(clamperl.evolutionRequiredLevelFor(367), 40);
  EXPECT_EQ(clamperl.evolutionRequiredLevelFor(368), 40);
}

static std::vector<uint8_t> validThumbBlob() {
  return {
    'T', 'P', 'T', 'H', 2, 0,
    14, 0, 0, 0, 20, 0, 0, 0,
    1, 1, 1, 0x34, 0x12, 0,
    1, 1, 1, 0x78, 0x56, 0xFF
  };
}

static void testThumbBlobValidation() {
  std::vector<uint8_t> blob = validThumbBlob();
  uint16_t count = 0;
  EXPECT_TRUE(validateThumbBlob(blob.data(), blob.size(), DEX_COUNT, &count));
  EXPECT_EQ(count, 2);

  std::vector<uint8_t> truncated = blob;
  truncated.pop_back();
  EXPECT_TRUE(!validateThumbBlob(truncated.data(), truncated.size(), DEX_COUNT));

  std::vector<uint8_t> badOffset = blob;
  badOffset[6] = 2;
  EXPECT_TRUE(!validateThumbBlob(badOffset.data(), badOffset.size(), DEX_COUNT));

  std::vector<uint8_t> badPixel = blob;
  badPixel.back() = 1;
  EXPECT_TRUE(!validateThumbBlob(badPixel.data(), badPixel.size(), DEX_COUNT));

  EXPECT_TRUE(!validateThumbBlob(blob.data(), blob.size(), 1));
}

static void testSaveBackupRoundTripAndValidation() {
  Pet original;
  original.speciesId = 252;
  original.shiny = true;
  original.fullness = 47;
  original.stepsTotal = 123456;
  original.stepsToday = 321;
  original.registerCaught(384, true);
  original.rename("SEBACKUP");
  uint8_t blob[Pet::BACKUP_MAX_BYTES] = {};
  size_t size = original.exportBackup(blob, sizeof(blob));
  EXPECT_TRUE(size > 16 && size <= sizeof(blob));
  Pet restored;
  EXPECT_TRUE(restored.importBackup(blob, size));
  EXPECT_EQ(restored.speciesId, 252);
  EXPECT_TRUE(restored.shiny);
  EXPECT_EQ(restored.fullness, 47);
  EXPECT_EQ(restored.stepsTotal, 123456U);
  EXPECT_TRUE(restored.isCaught(384));
  EXPECT_TRUE(restored.isShinyRegistered(384));
  EXPECT_TRUE(!restored.importBackup(blob, size - 1));
  blob[size - 1] ^= 0x01;
  EXPECT_TRUE(!restored.importBackup(blob, size));
}

static void testExpeditionWalkingBonus() {
  const uint8_t durations[] = {15, 30, 60};
  const uint16_t goals[] = {250, 500, 1000};
  for (uint8_t d=0; d<3; ++d) for (uint8_t site=0; site<3; ++site) {
    Pet p=hatchedPet(252); p.energy=100;
    p.applyWalk(30, 999);
    EXPECT_TRUE(p.startExpedition(durations[d], 1000, 99, 3, (ExpeditionSite)site, 99));
    EXPECT_EQ(p.expeditionSteps, 0);
    p.applyWalk(5, 999); EXPECT_EQ(p.expeditionSteps, 0);
    p.applyWalk(goals[d]-1, 1001); EXPECT_TRUE(!p.expeditionWalkBonusEarned());
    p.applyWalk(1, p.expeditionEndEpoch-1); EXPECT_TRUE(p.expeditionWalkBonusEarned());
    p.applyWalk(30, p.expeditionEndEpoch); EXPECT_EQ(p.expeditionSteps, goals[d]);
    uint8_t bytes[Pet::BACKUP_MAX_BYTES]; size_t n=p.exportBackup(bytes,sizeof(bytes));
    Pet restored; EXPECT_TRUE(restored.importBackup(bytes,n));
    EXPECT_EQ(restored.expeditionSteps, goals[d]); EXPECT_EQ(restored.expeditionBonusItem,p.expeditionBonusItem);
    restored.expeditionSteps=0; restored.begin();
    EXPECT_EQ(restored.expeditionSteps, goals[d]);
    auto bonus=(ExpeditionItem)p.expeditionBonusItem;
    uint8_t before=p.itemCounts[bonus];
    EXPECT_TRUE(p.claimExpedition(p.expeditionEndEpoch)!=EXP_ITEM_NONE);
    EXPECT_TRUE(p.itemCounts[bonus]>before); EXPECT_EQ(p.expeditionMinutes,0);
    EXPECT_EQ(p.claimExpedition(99999), EXP_ITEM_NONE);
  }
  for (uint8_t d=0;d<3;++d) {
    uint8_t threshold=d==0?10:d==1?15:20;
    for(uint8_t roll : {uint8_t(threshold-1),threshold}) {
      Pet p=hatchedPet(252); p.energy=100;
      EXPECT_TRUE(p.startExpedition(durations[d],1000,99,3,EXP_SITE_COAST,roll));
      EXPECT_EQ(p.expeditionBonusItem,roll<threshold?EXP_ITEM_TRAIN:EXP_ITEM_ENERGY);
    }
  }
  Pet p=hatchedPet(252);p.energy=100;
  EXPECT_TRUE(p.startExpedition(15,86300,99,3,EXP_SITE_VOLCANO,99));
  p.applyWalk(125,86350);p.lastSeenEpoch=86450;p.applyWalk(125,86450);
  EXPECT_EQ(p.expeditionSteps,250);
  p.trAtk=p.trDef=p.trSpe=100;p.energy=90;
  EXPECT_TRUE(p.claimExpedition(p.expeditionEndEpoch)!=EXP_ITEM_NONE); EXPECT_EQ(p.energy,100);

  // Public 1.36.1 snapshot had no Hoenn fields and no appended walking fields.
  uint8_t bytes[Pet::BACKUP_MAX_BYTES];size_t n=p.exportBackup(bytes,sizeof(bytes));
  // Reconstruct the old four-ingredient v3 trailer and verify coins don't
  // become a fifth ingredient when restoring it.
  const size_t v3Size = n - sizeof(int16_t) - MOVE_SLOT_COUNT * sizeof(uint16_t) -
                        (INGREDIENT_COUNT - LEGACY_INGREDIENT_COUNT) * sizeof(uint16_t);
  std::vector<uint8_t> v3(bytes, bytes + v3Size);
  memcpy(v3.data() + v3Size - 2, bytes + n - 2, 2);
  v3[4] = 3; v3[5] = 0; v3[6] = v3Size & 255; v3[7] = v3Size >> 8;
  memset(v3.data() + 8, 0, 4); uint32_t v3Hash = 2166136261UL;
  for (uint8_t b : v3) v3Hash = (v3Hash ^ b) * 16777619UL;
  memcpy(v3.data() + 8, &v3Hash, 4);
  Pet v3Restored;
  EXPECT_TRUE(v3Restored.importBackup(v3.data(), v3.size()));
  EXPECT_EQ(v3Restored.coins, p.coins);
  EXPECT_EQ(v3Restored.ingredientCounts[egg], p.ingredientCounts[egg]);
  EXPECT_EQ(v3Restored.ingredientCounts[large_leek], 0);
  // Strip the wallet/inventory trailer to construct a v2 snapshot.
  const size_t v2Size = n - sizeof(int16_t) - MOVE_SLOT_COUNT * sizeof(uint16_t) -
                        (BERRY_COUNT + INGREDIENT_COUNT + 1) * sizeof(uint16_t);
  std::vector<uint8_t> v2(bytes, bytes + v2Size);
  v2[4]=2; v2[5]=0; v2[6]=v2.size()&255; v2[7]=v2.size()>>8;
  memset(v2.data()+8,0,4); uint32_t v2Hash=2166136261UL;
  for(uint8_t b:v2) v2Hash=(v2Hash^b)*16777619UL;
  memcpy(v2.data()+8,&v2Hash,4);
  Pet v2Restored;
  EXPECT_TRUE(v2Restored.importBackup(v2.data(),v2.size()));
  EXPECT_EQ(v2Restored.coins,0); EXPECT_EQ(v2Restored.ingredientCounts[apple],0);
  std::vector<uint8_t> legacy(bytes, bytes + v2Size - 4);
  legacy.erase(legacy.begin()+35,legacy.begin()+37);
  legacy[4]=1;legacy[5]=0;legacy[6]=legacy.size()&255;legacy[7]=legacy.size()>>8;
  memset(legacy.data()+8,0,4);uint32_t hash=2166136261UL;
  for(uint8_t b:legacy)hash=(hash^b)*16777619UL;
  memcpy(legacy.data()+8,&hash,4);Pet old;
  EXPECT_TRUE(old.importBackup(legacy.data(),legacy.size()));EXPECT_EQ(old.expeditionMinutes,0);
  legacy.back()^=1;EXPECT_TRUE(!old.importBackup(legacy.data(),legacy.size()));
  Pet late=hatchedPet(252);late.energy=100;
  EXPECT_TRUE(late.startExpedition(15,1000,99,3,EXP_SITE_COAST,99));
  late.applyWalk(500,1900);EXPECT_EQ(late.expeditionSteps,0);
  late.applyWalk(250,1899);late.itemCounts[EXP_ITEM_ENERGY]=EXP_ITEM_MAX;late.energy=95;
  EXPECT_TRUE(late.claimExpedition(1900)!=EXP_ITEM_NONE);EXPECT_EQ(late.energy,100);
  // A newer/unknown backup version is rejected even with a correct checksum.
  n=p.exportBackup(bytes,sizeof(bytes)); bytes[4]=6; bytes[5]=0;
  memset(bytes+8,0,4); hash=2166136261UL;
  for(size_t i=0;i<n;++i) hash=(hash^bytes[i])*16777619UL;
  memcpy(bytes+8,&hash,4);
  EXPECT_TRUE(!old.importBackup(bytes,n));
  Pet blocked=hatchedPet(252); blocked.energy=100;
  EXPECT_TRUE(blocked.startExpedition(15,1000,99,3,EXP_SITE_COAST,99));
  blocked.applyWalk(250,1100);
  blocked.itemCounts[blocked.expeditionRewardItem]=EXP_ITEM_MAX;
  EXPECT_EQ(blocked.claimExpedition(1900),EXP_ITEM_NONE);
  EXPECT_TRUE(blocked.expeditionWalkBonusEarned());
  blocked.itemCounts[blocked.expeditionRewardItem]--;
  EXPECT_TRUE(blocked.claimExpedition(1900)!=EXP_ITEM_NONE);
  EXPECT_EQ(blocked.claimExpedition(1900),EXP_ITEM_NONE);
}

static void testCookRecipes() {
  Pet pet;
  pet.begin();
  pet.chooseStarter(7);
  pet.eggTap(); pet.eggTap(); pet.eggTap();
  EXPECT_TRUE(!pet.cookRecipe(0));
  EXPECT_TRUE(!pet.cookRecipe(COOK_RECIPE_COUNT));
  for (uint8_t i = 0; i < INGREDIENT_COUNT; ++i) pet.ingredientCounts[i] = COOK_RECIPE_COUNT;
  pet.fullness = 10;
  const uint8_t expected[5] = {0, 4, 1, 3, 2};
  for (uint8_t recipe = 0; recipe < COOK_RECIPE_COUNT; ++recipe) {
    EXPECT_TRUE(pet.cookRecipe(recipe));
    EXPECT_EQ(pet.contestCondition[expected[recipe / COOK_RECIPES_PER_CATEGORY]],
              (recipe % COOK_RECIPES_PER_CATEGORY + 1) * 5);
    EXPECT_TRUE(pet.eating());
  }
  EXPECT_EQ(pet.berryConditionGains[0], 0);
  EXPECT_EQ(pet.ingredientCounts[milk], 0);
  EXPECT_TRUE(!pet.cookRecipe(0));
  pet.ingredientCounts[large_leek] = 7;
  pet.ingredientCounts[egg] = pet.ingredientCounts[apple] =
      pet.ingredientCounts[milk] = pet.ingredientCounts[cacao] = 1;
  pet.contestCondition[0] = 253;
  EXPECT_TRUE(pet.cookRecipe(0));
  EXPECT_EQ(pet.contestCondition[0], 255);
  EXPECT_EQ(pet.berryConditionGains[0], 0); // cooking ignores berry cap
  pet.begin();
  EXPECT_EQ(pet.contestCondition[0], 255);
  EXPECT_EQ(pet.ingredientCounts[milk], 0);
  EXPECT_EQ(pet.ingredientCounts[large_leek], 7);
}

static void testOwnedBerryFeeding() {
  Pet ten;
  ten.begin();
  ten.chooseStarter(7);
  ten.eggTap(); ten.eggTap(); ten.eggTap();
  ten.berryCounts[cheri] = 10;
  EXPECT_TRUE(ten.feedOwnedBerries(cheri, 10));
  EXPECT_EQ(ten.contestCondition[0], 5);
  EXPECT_EQ(ten.berryConditionGains[0], 5);
  EXPECT_TRUE(ten.berryFeedMaxedMask & 1u);
  EXPECT_EQ(ten.berryCounts[cheri], 0);

  Pet pet;
  pet.begin();
  pet.chooseStarter(7);
  pet.eggTap(); pet.eggTap(); pet.eggTap();
  pet.berryCounts[cheri] = 2;
  pet.berryCounts[oran] = 3;
  EXPECT_TRUE(!pet.feedOwnedBerries(cheri, 0));
  EXPECT_TRUE(!pet.feedOwnedBerries(cheri, 3));
  EXPECT_TRUE(!pet.feedOwnedBerries(BERRY_COUNT, 1));
  EXPECT_EQ(pet.berryCounts[cheri], 2);
  EXPECT_TRUE(pet.feedOwnedBerries(cheri, 2));
  EXPECT_EQ(pet.berryCounts[cheri], 0);
  EXPECT_EQ(pet.contestCondition[0], 2);
  EXPECT_TRUE(pet.feedOwnedBerries(oran, 3));
  EXPECT_EQ(pet.berryCounts[oran], 0);
  EXPECT_EQ(pet.contestCondition[0], 5); // mock random chooses first matching flavor
  EXPECT_EQ(pet.berryConditionGains[0], 5);
  EXPECT_TRUE(pet.berryFeedMaxedMask & 1u);
  for (int i = 1; i < 5; ++i) EXPECT_EQ(pet.contestCondition[i], 0);
  pet.berryCounts[cheri] = 10;
  EXPECT_TRUE(pet.feedOwnedBerries(cheri, 10));
  EXPECT_EQ(pet.berryCounts[cheri], 0);
  EXPECT_EQ(pet.contestCondition[0], 5); // still feeds, never exceeds five berry points
  EXPECT_TRUE(pet.berryFeedMaxedMask & 1u);
  EXPECT_TRUE(pet.eating()); // Home can use the existing PMD_EAT animation
  pet.contestCondition[0] = 255;
  pet.berryCounts[cheri] = 1;
  EXPECT_TRUE(pet.feedOwnedBerries(cheri, 1));
  EXPECT_EQ(pet.contestCondition[0], 255);
  pet.begin();
  EXPECT_EQ(pet.berryCounts[cheri], 0);
  EXPECT_EQ(pet.contestCondition[0], 255);
  EXPECT_EQ(pet.berryConditionGains[0], 5);
}

static void testContestConditionPreviewAndReset() {
  Pet newborn;
  newborn.begin();
  newborn.newEgg();
  newborn.chooseStarter(258);
  newborn.eggTap(); newborn.eggTap(); newborn.eggTap();
  for (uint8_t value : newborn.contestCondition) EXPECT_EQ(value, 0);
  newborn.begin();
  for (uint8_t value : newborn.contestCondition) EXPECT_EQ(value, 0);
  newborn.contestCondition[0] = 255;
  newborn.contestCondition[4] = 250;
  newborn.toggleLight(); // ordinary saves must persist 8-bit values
  newborn.begin();
  EXPECT_EQ(newborn.contestCondition[0], 255);
  EXPECT_EQ(newborn.contestCondition[4], 250);
  newborn.newEgg();
  for (uint8_t value : newborn.contestCondition) EXPECT_EQ(value, 0);
  for (uint8_t value : newborn.berryConditionGains) EXPECT_EQ(value, 0);
}

static void testDaycarePaymentAndCare() {
  const uint32_t atSeven = 19UL * 3600UL;
  const uint32_t atEight = 20UL * 3600UL;
  EXPECT_EQ(daycareClosingEpoch(atSeven), atEight);
  EXPECT_EQ(daycareClosingEpoch(atEight), 0UL);
  EXPECT_EQ(daycareClosingEpoch(0), 0UL);
  Pet pet;
  pet.begin();
  pet.chooseStarter(258);
  pet.eggTap(); pet.eggTap(); pet.eggTap();
  pet.fullness = 80; pet.energy = 80; pet.joy = 80; pet.hygiene = 80;
  pet.coins = 9;
  EXPECT_TRUE(!pet.startDaycare(atSeven));
  EXPECT_EQ(pet.coins, 9);
  pet.coins = 12;
  EXPECT_TRUE(!pet.startDaycare(atEight));
  EXPECT_TRUE(pet.startDaycare(atSeven));
  EXPECT_EQ(pet.coins, 2);
  EXPECT_EQ(pet.daycareEndEpoch, atEight);
  EXPECT_TRUE(!pet.startDaycare(atSeven + 60)); // cannot pay twice
  EXPECT_EQ(pet.coins, 2);
  // An entire live hour before closing leaves all four needs untouched.
  for (uint32_t minute = 1; minute < 30; ++minute) {
    pet.lastSeenEpoch = atSeven + minute * 60;
    pet.update(minute * PET_TICK_MS);
  }
  EXPECT_EQ(pet.fullness, 80); EXPECT_EQ(pet.energy, 80);
  EXPECT_EQ(pet.joy, 80); EXPECT_EQ(pet.hygiene, 80);
  // Simulate a reboot halfway through the booking; NVS keys survive begin().
  pet.begin();
  EXPECT_EQ(pet.coins, 2);
  EXPECT_EQ(pet.daycareEndEpoch, atEight);
  pet.syncClock(atSeven + 30 * 60);
  EXPECT_TRUE(pet.inDaycare(atSeven + 30 * 60));
  EXPECT_EQ(pet.fullness, 80); EXPECT_EQ(pet.hygiene, 80);
  pet.retrieveDaycare(atSeven + 30 * 60);
  EXPECT_TRUE(!pet.inDaycare(atSeven + 30 * 60));
  EXPECT_EQ(pet.coins, 2); // retrieval does not refund or re-charge
  for (uint32_t minute = 31; minute < 51; ++minute) {
    pet.lastSeenEpoch = atSeven + minute * 60;
    pet.update((minute - 30) * PET_TICK_MS);
  }
  EXPECT_TRUE(pet.fullness < 80 || pet.energy < 80 || pet.hygiene < 80 || pet.joy < 80);

  Pet overnight;
  overnight.begin();
  overnight.chooseStarter(258);
  overnight.eggTap(); overnight.eggTap(); overnight.eggTap();
  overnight.fullness = 80; overnight.energy = 80;
  overnight.joy = 80; overnight.hygiene = 80;
  overnight.coins = 10;
  overnight.setClock(atSeven);
  EXPECT_TRUE(overnight.startDaycare(atSeven));
  overnight.begin();
  overnight.syncClock(atEight + 30 * 60);
  EXPECT_TRUE(!overnight.inDaycare(atEight + 30 * 60));
  EXPECT_EQ(overnight.coins, 0);
  EXPECT_TRUE(overnight.fullness < 80 || overnight.energy < 80 ||
              overnight.joy < 80 || overnight.hygiene < 80);
}

static void testShopPurchaseAndBackup() {
  Pet pet;
  EXPECT_EQ(pet.coins, 0);
  EXPECT_TRUE(!pet.buyIngredient(apple, 1));
  EXPECT_TRUE(!pet.buyIngredient(INGREDIENT_COUNT, 1));
  EXPECT_TRUE(!pet.buyIngredient(apple, 0));
  EXPECT_TRUE(!pet.buyIngredient(apple, 100));
#ifdef TAMAPOKE_LOCAL_TEST
  pet.addTestCoins(3);
  EXPECT_EQ(pet.coins, 3);
  EXPECT_TRUE(pet.buyIngredient(apple, 2));
  EXPECT_EQ(pet.coins, 1);
  EXPECT_EQ(pet.ingredientCounts[apple], 2);
  EXPECT_TRUE(!pet.buyIngredient(cacao, 2));
  EXPECT_EQ(pet.coins, 1);
  EXPECT_EQ(pet.ingredientCounts[cacao], 0);
  EXPECT_TRUE(pet.buyIngredient(cacao, 1));
  EXPECT_EQ(pet.coins, 0);
  EXPECT_TRUE(!pet.buyIngredient(egg, 1));
  EXPECT_EQ(pet.ingredientCounts[egg], 0);
  pet.addTestCoins(9999);
  EXPECT_EQ(pet.coins, SHOP_MAX_COINS);
#endif
  pet.ingredientCounts[large_leek] = 6;
  pet.berryCounts[oran] = 4;
  uint8_t backup[Pet::BACKUP_MAX_BYTES] = {};
  size_t n = pet.exportBackup(backup, sizeof(backup));
  Pet restored;
  EXPECT_TRUE(restored.importBackup(backup, n));
  EXPECT_EQ(restored.berryCounts[oran], 4);
  EXPECT_EQ(restored.ingredientCounts[apple], pet.ingredientCounts[apple]);
  EXPECT_EQ(restored.coins, pet.coins);
  EXPECT_EQ(restored.ingredientCounts[cacao], pet.ingredientCounts[cacao]);
  EXPECT_EQ(restored.ingredientCounts[large_leek], 6);
  // Simulate a v3 backup: four counts, then coins (not a fifth ingredient).
  const size_t oldSize = n - sizeof(int16_t) - MOVE_SLOT_COUNT * sizeof(uint16_t) -
                         (INGREDIENT_COUNT - LEGACY_INGREDIENT_COUNT) * sizeof(uint16_t);
  std::vector<uint8_t> old(backup, backup + oldSize);
  memcpy(old.data() + oldSize - 2, backup + n - 2, 2);
  old[4] = 3; old[5] = 0; old[6] = oldSize & 255; old[7] = oldSize >> 8;
  memset(old.data() + 8, 0, 4);
  uint32_t checksum = 2166136261UL;
  for (uint8_t byte : old) checksum = (checksum ^ byte) * 16777619UL;
  memcpy(old.data() + 8, &checksum, 4);
  Pet migrated;
  EXPECT_TRUE(migrated.importBackup(old.data(), old.size()));
  EXPECT_EQ(migrated.coins, pet.coins);
  EXPECT_EQ(migrated.ingredientCounts[apple], pet.ingredientCounts[apple]);
  EXPECT_EQ(migrated.ingredientCounts[large_leek], 0);
#ifdef TAMAPOKE_LOCAL_TEST
  restored.addTestCoins(3);
  EXPECT_TRUE(restored.buyIngredient(large_leek, 2));
  EXPECT_EQ(restored.ingredientCounts[large_leek], 8);
  EXPECT_EQ(restored.coins, pet.coins + 1);
  restored.importBackup(backup, n);
#endif
  restored.ingredientCounts[apple] = 0;
  restored.coins = 0;
  restored.begin();
  EXPECT_EQ(restored.ingredientCounts[apple], pet.ingredientCounts[apple]);
  EXPECT_EQ(restored.ingredientCounts[large_leek], 6);
  EXPECT_EQ(restored.coins, pet.coins);
  EXPECT_TRUE(!restored.importBackup(backup, n - 1));
  pet.ingredientCounts[egg] = UINT16_MAX;
  EXPECT_TRUE(!pet.buyIngredient(egg, 1));

  // Starting a new pet clears its wallet without deleting shared inventory.
  restored.newEgg();
  EXPECT_EQ(restored.coins, 0);
  EXPECT_EQ(restored.ingredientCounts[apple], pet.ingredientCounts[apple]);
  restored.begin();
  EXPECT_EQ(restored.coins, 0);
  EXPECT_EQ(restored.ingredientCounts[apple], pet.ingredientCounts[apple]);
}

static void testKnownMovesPersistAndLegacyBackup() {
  Pet pet;
  pet.begin();
  pet.chooseStarter(258);
  pet.eggTap(); pet.eggTap(); pet.eggTap();
  uint16_t initial[MOVE_SLOT_COUNT] = {33, 45, 0, 0};
  EXPECT_TRUE(pet.setKnownMoves(initial));
  EXPECT_TRUE(!pet.replaceKnownMove(4, 98));
  EXPECT_TRUE(!pet.replaceKnownMove(0, 45));
  EXPECT_TRUE(!pet.replaceKnownMove(2, 45));
  EXPECT_TRUE(pet.replaceKnownMove(0, 98));
  EXPECT_TRUE(pet.replaceKnownMove(2, 99)); // empty slot can be equipped
  EXPECT_EQ(pet.knownMoves[0], 98);
  pet.begin();
  EXPECT_EQ(pet.knownMovesSpecies, 258);
  EXPECT_EQ(pet.knownMoves[0], 98);
  uint8_t bytes[Pet::BACKUP_MAX_BYTES] = {};
  size_t length = pet.exportBackup(bytes, sizeof(bytes));
  EXPECT_TRUE(length > 10);
  Pet restored;
  EXPECT_TRUE(restored.importBackup(bytes, length));
  EXPECT_EQ(restored.knownMovesSpecies, 258);
  EXPECT_EQ(restored.knownMoves[0], 98);
  restored.begin();
  EXPECT_EQ(restored.knownMoves[1], 45);
  // The exact v4 prefix is valid and must start without equipped moves.
  std::vector<uint8_t> v4(bytes, bytes + length - 10);
  v4[4] = 4; v4[5] = 0;
  v4[6] = v4.size() & 255; v4[7] = v4.size() >> 8;
  memset(v4.data() + 8, 0, 4);
  uint32_t hash = 2166136261UL;
  for (uint8_t byte : v4) hash = (hash ^ byte) * 16777619UL;
  memcpy(v4.data() + 8, &hash, 4);
  Pet old;
  EXPECT_TRUE(old.importBackup(v4.data(), v4.size()));
  EXPECT_EQ(old.speciesId, 258);
  EXPECT_EQ(old.knownMoves[0], 0);
  old.newEgg();
  old.begin();
  EXPECT_EQ(old.knownMovesSpecies, -1);
  EXPECT_EQ(old.knownMoves[0], 0);
}

static void testGatherBerryCountsAndLegacyRestore() {
  Pet pet;
  const uint8_t choices[3] = {oran, pecha, cheri};
  uint8_t slots[GATHER_REWARD_SLOTS] = {0, 0, 1, 255, 255, 255, 255, 255, 255};
  uint8_t rewards[GATHER_REWARD_SLOTS] = {};
  uint8_t earnedCount = gatherEarnedBerries(slots, choices, rewards);
  pet.addGatherBerries(rewards, earnedCount);
  EXPECT_EQ(pet.berryCounts[oran], 2);
  EXPECT_EQ(pet.berryCounts[pecha], 1);
  EXPECT_EQ(pet.berryCounts[cheri], 0);
  pet.berryCounts[oran] = UINT16_MAX;
  pet.addGatherBerries(rewards, earnedCount);
  EXPECT_EQ(pet.berryCounts[oran], UINT16_MAX);
  EXPECT_EQ(pet.berryCounts[pecha], 2);
  pet.addGatherBerries(nullptr, 1);
  EXPECT_EQ(pet.berryCounts[pecha], 2);
  uint8_t backup[Pet::BACKUP_MAX_BYTES] = {};
  size_t size = pet.exportBackup(backup, sizeof(backup));
  EXPECT_TRUE(size > 0);
  EXPECT_TRUE(pet.importBackup(backup, size));
  EXPECT_EQ(pet.berryCounts[oran], UINT16_MAX);
  EXPECT_EQ(pet.berryCounts[pecha], 2);
}

int main() {
  testCookRecipes();
  testOwnedBerryFeeding();
  testContestConditionPreviewAndReset();
  testDaycarePaymentAndCare();
  testShopPurchaseAndBackup();
  testKnownMovesPersistAndLegacyBackup();
  testGatherBerryCountsAndLegacyRestore();
  testExpeditionWalkingBonus();
  testEggHatchesChosenStarter();
  testBattleStatsUseBaseGenesLevelAndTraining();
  testEvolutionRequiresLevelAndHealthyStats();
  testEvolveOfferStaysWhenStatsDipAndReoffersAtCap();
  testGolbatShowsEvolveCtaWithoutBond();
  testCareMistakeDelaysEvolution();
  testTrainingRewardsClampAndAffectNeeds();
  testCatchRewardTrainsSpeedAndRecord();
  testGuessRecordsWithoutCatchingPokemon();
  testRpsJoyAndEnergyReward();
  testMemoRewardTrainsDefenseAndRecord();
  testCleanRewardImprovesHygieneAndRecord();
  testTypeRewardTrainsAttackAndRecord();
  testPetEventsRewardAndClamp();
  testPetEventsBlockedForEggAndCeremony();
  testPersonalityIsDerivedWithoutMutating();
  testDailyGoalsProgressAndReset();
  testDailyBattleGoalCompletesOnWinOnly();
  testCaughtDexIsSeparateFromRaisedDex();
  testCaughtPokemonAdvanceDailyCatchGoal();
  testDexRewardsApplyOnceAndCap();
  testCollectionRanksAndFrameSelection();
  testSpeciesChirpProfilesAreValidAndIndividual();
  testPetInteractionCooldownAndPersonalityBonus();
  testNewPetResetsInteractionAndDecisionDeferrals();
  testLevelCapsAtOneHundred();
  testCeremonyCompletesToNewEgg();
  testDeadlineHelpersHandleMillisRollover();
  testCatchChanceAndRolls();
  testRespectCatchIsLimitedAndHasNoCareReward();
  testCareBonusCapsStreakContribution();
  testFarewellAndRunawayReadiness();
  testBattleRewardsAndProgression();
  testExpeditionStartAndClaim();
  testHoennExpeditionSitesSealsAndMedal();
  testExpeditionRequirementsAndTrainingChances();
  testExpeditionItemsCapAndConsumeSafely();
  testExpeditionHudStates();
  testDayphaseHelpers();
  testNightHungerDropsSlowerWhenAwake();
  testOfflineNightHungerUsesHourOfEachMinute();
  testPoopChanceOnlyEveryThirtyMinutes();
  testAwakeBaselineDrainTimes();
  testNeedsBandBoundaries();
  testSlowerDrainDuringSleepAndOffline();
  testShakePlayHasCooldownAndDailyCap();
  testWalkGivesCappedJoyAndBond();
  testStepCounterRewardsAndDailyReset();
  testStepCounterWorksForEggAndShinyCatchRegistration();
  testMorningGreetingOncePerDay();
  testGen2EvolutionBranches();
  testGen2StarterFamiliesAndDexCompletion();
  testGen3DataAndEvolutionBranches();
  testThumbBlobValidation();
  testSaveBackupRoundTripAndValidation();

  if (failures) {
    std::cerr << failures << " Testfehler\n";
    return EXIT_FAILURE;
  }

  std::cout << "Alle pet.cpp-Tests bestanden\n";
  return EXIT_SUCCESS;
}
