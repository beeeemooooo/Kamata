#include "load/race_selection.h"

#include <string>

#include "assets/course_pack.h"
#include "core/race_mode.h"
#include "sim/race_mode_rules.h"

namespace kamata::load {

core::Status validateSelection(const RaceSelection& s) {
  if (s.group < 0 || s.group >= static_cast<std::int32_t>(assets::kCourseGroups)) return core::failed("the course group " + std::to_string(s.group) + " is not one of the disc's " + std::to_string(assets::kCourseGroups));
  if (s.mode == core::RaceMode::Duel && (s.classWord < 0 || s.classWord > sim::kBattleRoyalOpponent))
    return core::failed("the duel's opponent word " + std::to_string(s.classWord) + " is none of the five the duel screen writes, 0 to " + std::to_string(sim::kBattleRoyalOpponent) + " (0x27FEC8, docs/research/k6-modes.md 2)");
  if (s.playerCount < 0 || s.playerCount > static_cast<std::int32_t>(sim::kPlayerSpecCount)) return core::failed("a race of " + std::to_string(s.playerCount) + " players");
  if (s.computerCars < 0 || s.playerCount + s.computerCars > sim::kMaxRaceCars) {
    return core::failed("a race of " + std::to_string(s.playerCount) + " players and " + std::to_string(s.computerCars) + " computer cars does not fit the pool of " + std::to_string(sim::kMaxRaceCars));
  }
  if (s.carCount < 0 || s.carCount > s.playerCount + s.computerCars) {
    return core::failed("a race of " + std::to_string(s.carCount) + " cars, with " + std::to_string(s.playerCount) + " players and " + std::to_string(s.computerCars) + " computer cars");
  }
  if (s.menuClass < 0 || s.menuClass >= assets::kRankTableClasses || s.menuRound < 0 || s.menuRound >= assets::kRankTableRounds)
    return core::failed("the menu's class " + std::to_string(s.menuClass) + " and round " + std::to_string(s.menuRound) + " name no entry of the rank table (" + std::to_string(assets::kRankTableClasses) + " classes of " + std::to_string(assets::kRankTableRounds) + " rounds)");
  return core::done();
}

}  // namespace kamata::load
