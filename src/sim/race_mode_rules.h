#pragma once
// What the game does differently by race mode, in one place (docs/research/k6-modes.md 2, K6 M1). The enum and the decoder of the hub's word are `core::RaceMode` and `core::raceModeOfWord`
// (core/race_mode.h). The word is decoded where it enters: `host::ReadWords` (the start block's decoder, `host/race_start.cpp`) for a replay's start, `checkedRaceMode` here for the
// V1 readers of the oracle's images and the loader's callers, and `raceModeOf` for the generated record, which keeps the game's word (`Race::raceMode`). A word no writer produces
// (7, 9, a negative word, one above 9) is a fault, not a mode. The loader (`src/load`) may include this header: the layer table lets it include `sim`.
#include <cstdint>
#include <optional>
#include <string>

#include "core/race_mode.h"
#include "sim/race_record.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The mode a hub word names; a word no writer produces is a fault.
inline core::RaceMode checkedRaceMode(std::int32_t word) {
  const std::optional<core::RaceMode> mode = core::raceModeOfWord(word);
  if (!mode) throw SimFault("the race's mode word is " + std::to_string(word) + ", which no writer of the hub's first word produces (docs/research/k6-modes.md 2)");
  return *mode;
}

// The race's mode: the record keeps the hub's word as the game holds it.
inline core::RaceMode raceModeOf(const Race& race) { return checkedRaceMode(race.raceMode); }

// The class word (hub +0xC) from which the duel is Battle Royal. The word is the opponent chosen on the duel screen (0x27FEC8: 0 to 3 the four named opponents, 4 Battle Royal); the line-up
// (0x21A3A8) takes one opponent below it and four from it, the computer plan (0x213D58) and the grid read it. (The sound loader tests hub +8 for 4, the difficulty word, which the game's
// writers keep at or below 2: that branch is its own and is not this rule.)
inline constexpr std::int32_t kBattleRoyalOpponent = 4;
constexpr bool isBattleRoyal(core::RaceMode mode, std::int32_t classWord) { return mode == core::RaceMode::Duel && classWord == kBattleRoyalOpponent; }

// The modes that race against opponents the game's line-up table names (a duel, Battle Royal, Pac-Man): their computer cars take the table's classes, and the catch-up logic runs for them.
constexpr bool racesNamedOpponents(core::RaceMode mode) { return mode == core::RaceMode::Duel || mode == core::RaceMode::PacMan; }

// How many cars the players drive (hub +0xAC): none in the demo, two in the two-player race, one otherwise.
constexpr std::int32_t playersOf(core::RaceMode mode) {
  switch (mode) {
    case core::RaceMode::TwoPlayers: return 2;
    case core::RaceMode::Demo: return 0;
    case core::RaceMode::GrandPrix:
    case core::RaceMode::Duel:
    case core::RaceMode::TimeAttack:
    case core::RaceMode::FreeRun:
    case core::RaceMode::NinetyNineTrial:
    case core::RaceMode::PacMan: return 1;
  }
  return 1;
}

// The duel, Battle Royal and Pac-Man run the catch-up logic.
constexpr bool catchUpRunsInRaceMode(core::RaceMode mode) { return racesNamedOpponents(mode); }
// The chase logic runs in the Grand Prix, the duel and the 99 Trial.
constexpr bool chaseRunsInRaceMode(core::RaceMode mode) {
  return mode == core::RaceMode::GrandPrix || mode == core::RaceMode::Duel || mode == core::RaceMode::NinetyNineTrial;
}

}  // namespace kamata::sim
