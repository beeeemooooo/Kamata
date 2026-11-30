#pragma once
// The line-up of a race and the roles of its cars (docs/behaviour/setup-and-seed.md 5.3 and 5.4, batch S4): 0x21A3A8 chooses, by the game's mode, how many
// cars race and which of the pool's cars are the players' and which the computer's (the hub's lists and counts). (0x21A7F0, which gives each car its place in
// its list, whether it is a computer driver's and its number, is `assignRoles` of car_body.h: those words are the car's body.) A car of the
// pool is the ref `poolCarRef(index)` (cars_by_ref.h). The roles of the words are assumed (setup-and-seed.md 11.3). The grid order the loader makes before these
// (0x21AAB8, 0x21A958, 0x21ACE0) is not ported yet: its result, the players' entries, is configuration the caller gives.
#include <cstddef>
#include <cstdint>
#include <iterator>

#include "core/race_mode.h"
#include "sim/cars_by_ref.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"

namespace kamata::sim {

// The words of the hub that 0x21A3A8 reads and that no other function of the line-up sets: the mode (hub +0), the class word (hub +0xC: the duel's opponent, the
// two-player race's choice) and the first word of the class table of specifications (its number of classes; `SimData`).
struct LineUpInput {
  core::RaceMode mode;
  std::int32_t classWord;
  std::int32_t classCount;
};

namespace line_up_detail {

// The cars of the race are the pool's first `count`, in pool order.
inline bool fillAllCars(Race& race, std::int32_t count) {
  if (count < 0 || count > static_cast<std::int32_t>(std::size(race.allCars))) return false;
  for (std::int32_t i = 0; i < count; ++i) race.allCars[static_cast<std::size_t>(i)] = poolCarRef(static_cast<std::size_t>(i));
  return true;
}

// The pool's cars from `first` for `count` cars go into the computer's list.
inline bool fillComputers(Race& race, std::int32_t first, std::int32_t count) {
  if (count < 0 || count > static_cast<std::int32_t>(std::size(race.computerList))) return false;
  for (std::int32_t i = 0; i < count; ++i) race.computerList[static_cast<std::size_t>(i)] = poolCarRef(static_cast<std::size_t>(first + i));
  return true;
}

inline void setCounts(Race& race, std::int32_t players, std::int32_t computers) {
  race.playerCount = players;
  race.computerCount = computers;
}

// One player against the opponents the line-up makes: `opponents` computer cars after the player.
inline bool againstOpponents(Race& race, std::int32_t opponents) {
  race.carCount = 1 + opponents;
  if (!fillAllCars(race, race.carCount)) return false;
  race.playerList[0] = poolCarRef(0);
  if (!fillComputers(race, 1, opponents)) return false;
  setCounts(race, 1, opponents);
  return true;
}

inline bool lineUpInto(Race& race, const LineUpInput& in) {
  switch (in.mode) {
    // 0x21A3A8 takes one opponent when the class word is below 4 and four otherwise (k6-modes.md 2: `+0xC` >= 4 is Battle Royal), whatever the word above 4 is; the duel screen writes 0 to 4.
    case core::RaceMode::Duel: return againstOpponents(race, in.classWord < kBattleRoyalOpponent ? 1 : 4);
    case core::RaceMode::PacMan: return againstOpponents(race, 4);
    case core::RaceMode::TimeAttack:
    case core::RaceMode::FreeRun:  // the count stays as it is
      if (!fillAllCars(race, race.carCount)) return false;
      race.playerList[0] = poolCarRef(0);
      setCounts(race, 1, 0);
      return true;
    case core::RaceMode::TwoPlayers: {  // two players, against no other car, or four
      race.carCount = in.classWord == 0 ? 2 : 6;
      if (!fillAllCars(race, race.carCount)) return false;
      race.playerList[0] = poolCarRef(0);
      race.playerList[1] = poolCarRef(1);
      if (!fillComputers(race, 2, race.carCount - 2)) return false;
      setCounts(race, 2, race.carCount - 2);
      return true;
    }
    case core::RaceMode::Demo:  // no player: every car is the computer's
      race.carCount = in.classCount;
      if (!fillAllCars(race, race.carCount) || !fillComputers(race, 0, race.carCount)) return false;
      setCounts(race, 0, race.carCount);
      return true;
    case core::RaceMode::GrandPrix:
    case core::RaceMode::NinetyNineTrial:  // one player and the rest of the field (14, or the count less 100)
      return againstOpponents(race, (race.carCount < 100 ? 14 : race.carCount - 100) - 1);
  }
  return false;
}

}  // namespace line_up_detail

// 0x21A3A8, for the modes a writer produces (the original's table has ten entries, 7 and 9 among them: core/race_mode.h). Returns false, with the
// race as it was, when a count does not fit the lists the hub has room for (ours: the original writes past them).
[[nodiscard]] inline bool lineUp(Race& race, const LineUpInput& in) {
  Race next = race;
  if (!line_up_detail::lineUpInto(next, in)) return false;
  race = next;
  return true;
}

}  // namespace kamata::sim
