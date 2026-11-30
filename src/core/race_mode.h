#pragma once
// The game's race modes: the values of the hub's first word (0x1DBFCE0), named once for every layer (docs/research/k6-modes.md 1 and 2, K6 M1). The word is decoded once, where it enters
// (`raceModeOfWord`: the start block's decoder, the loader's validation, the readers of the oracle's images), and every layer above carries the enum. The records that mirror the game's
// memory keep the raw word (the generated `sim::Race`); `sim::raceModeOf` (sim/race_mode_rules.h, with what the game does differently by mode) is the one place that turns it back. The names are the menu's items, not what an older document called a mode.
//
// Only the values a writer produces are modes. The game's loader and line-up also branch on 7 and 9 and on anything above, but the hub's mode word is written in twelve places and none stores
// those (k6-modes.md 2): a word that is not one of the eight is refused, not given a name.
#include <cstdint>
#include <optional>

namespace kamata::core {

enum class RaceMode : std::int32_t {
  GrandPrix = 0,         // the menu's Grand Prix; with the class word 2 the oval (the checkpoint race), 3 the reverse course
  Duel = 1,              // one computer car; the class word 4 is Battle Royal: four computer cars
  TimeAttack = 2,        // one car, no opponent
  FreeRun = 3,           // one car, no opponent, no time limit, no end by laps
  NinetyNineTrial = 4,   // 99 laps, the checkpoint race, a time limit
  PacMan = 5,            // four computer cars on a shuffled grid
  TwoPlayers = 6,        // 1P vs 2P
  Demo = 8,              // the attract loop's demo (the class word 0) and the course preview (1)
};

constexpr std::int32_t word(RaceMode mode) { return static_cast<std::int32_t>(mode); }

// The mode a hub word names, or nothing for a word no writer produces (7, 9, a negative word, one above 9).
constexpr std::optional<RaceMode> raceModeOfWord(std::int32_t modeWord) {
  switch (modeWord) {
    case 0: return RaceMode::GrandPrix;
    case 1: return RaceMode::Duel;
    case 2: return RaceMode::TimeAttack;
    case 3: return RaceMode::FreeRun;
    case 4: return RaceMode::NinetyNineTrial;
    case 5: return RaceMode::PacMan;
    case 6: return RaceMode::TwoPlayers;
    case 8: return RaceMode::Demo;
    default: return std::nullopt;
  }
}

}  // namespace kamata::core
