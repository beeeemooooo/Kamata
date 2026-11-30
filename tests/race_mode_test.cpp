// The race mode as one value (core/race_mode.h, sim/race_mode_rules.h, K6 M1) and the one designed flush (sim/steering.h, D144), with no disc: the decoder over every word that matters, the rules
// by mode, the flush over both signs of a denormal, and the selection's duel range.
#include <climits>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/float_bits.h"
#include "core/race_mode.h"
#include "load/race_selection.h"
#include "sim/race_mode_rules.h"
#include "sim/steering.h"

int g_failures = 0;

using namespace kamata;
using core::RaceMode;

static void theDecoderNamesTheEightModesAndNothingElse() {
  const std::int32_t named[] = {0, 1, 2, 3, 4, 5, 6, 8};
  const RaceMode modes[] = {RaceMode::GrandPrix, RaceMode::Duel, RaceMode::TimeAttack, RaceMode::FreeRun, RaceMode::NinetyNineTrial, RaceMode::PacMan, RaceMode::TwoPlayers, RaceMode::Demo};
  for (std::size_t i = 0; i < 8; ++i) {
    const auto mode = core::raceModeOfWord(named[i]);
    CHECK(mode.has_value() && *mode == modes[i] && core::word(*mode) == named[i]);
  }
  // 7 and 9 are branches of the game's loader that no writer reaches; the rest is outside the menu's words.
  for (const std::int32_t word : {-1, 7, 9, 10, 100, INT_MAX, INT_MIN}) CHECK(!core::raceModeOfWord(word).has_value());
  CHECK(sim::checkedRaceMode(5) == RaceMode::PacMan);
  bool threw = false;
  try {
    (void)sim::checkedRaceMode(7);
  } catch (const sim::SimFault&) {
    threw = true;
  }
  CHECK(threw);
}

static void theRulesByMode() {
  CHECK(sim::playersOf(RaceMode::TwoPlayers) == 2 && sim::playersOf(RaceMode::Demo) == 0);
  for (const RaceMode mode : {RaceMode::GrandPrix, RaceMode::Duel, RaceMode::TimeAttack, RaceMode::FreeRun, RaceMode::NinetyNineTrial, RaceMode::PacMan}) CHECK(sim::playersOf(mode) == 1);
  CHECK(sim::isBattleRoyal(RaceMode::Duel, 4) && !sim::isBattleRoyal(RaceMode::Duel, 3) && !sim::isBattleRoyal(RaceMode::Duel, 0));
  CHECK(!sim::isBattleRoyal(RaceMode::GrandPrix, 4) && !sim::isBattleRoyal(RaceMode::PacMan, 4));
  CHECK(sim::racesNamedOpponents(RaceMode::Duel) && sim::racesNamedOpponents(RaceMode::PacMan) && !sim::racesNamedOpponents(RaceMode::GrandPrix));
  CHECK(sim::chaseRunsInRaceMode(RaceMode::GrandPrix) && !sim::chaseRunsInRaceMode(RaceMode::PacMan));
}

static void theFlushKeepsTheSignAndOnlyTouchesDenormals() {
  const float tiny = core::bitsToFloat(0x00000001u);          // the smallest denormal
  const float largestDenormal = core::bitsToFloat(0x007FFFFFu);
  const float smallestNormal = core::bitsToFloat(0x00800000u);
  CHECK(core::floatToBits(sim::steering_detail::flushedIfDenormal(tiny)) == 0x00000000u);
  CHECK(core::floatToBits(sim::steering_detail::flushedIfDenormal(-tiny)) == 0x80000000u);
  CHECK(core::floatToBits(sim::steering_detail::flushedIfDenormal(largestDenormal)) == 0x00000000u);
  CHECK(core::floatToBits(sim::steering_detail::flushedIfDenormal(-largestDenormal)) == 0x80000000u);
  CHECK(core::floatToBits(sim::steering_detail::flushedIfDenormal(smallestNormal)) == 0x00800000u);
  CHECK(core::floatToBits(sim::steering_detail::flushedIfDenormal(-smallestNormal)) == 0x80800000u);
  CHECK(core::floatToBits(sim::steering_detail::flushedIfDenormal(0.0f)) == 0x00000000u && core::floatToBits(sim::steering_detail::flushedIfDenormal(-0.0f)) == 0x80000000u);
  CHECK(sim::steering_detail::flushedIfDenormal(1.5f) == 1.5f);
}

static void theDuelsOpponentWordIsRangeChecked() {
  load::RaceSelection selection;
  selection.mode = RaceMode::Duel;
  for (std::int32_t word = 0; word <= 4; ++word) {
    selection.classWord = word;
    CHECK(load::validateSelection(selection).ok());
  }
  for (const std::int32_t word : {-1, 5, 100}) {
    selection.classWord = word;
    CHECK(!load::validateSelection(selection).ok());
  }
  selection.mode = RaceMode::GrandPrix;   // the class word of another mode is not the duel's
  selection.classWord = 5;
  CHECK(load::validateSelection(selection).ok());
}

int main() {
  theDecoderNamesTheEightModesAndNothingElse();
  theRulesByMode();
  theFlushKeepsTheSignAndOnlyTouchesDenormals();
  theDuelsOpponentWordIsRangeChecked();
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
