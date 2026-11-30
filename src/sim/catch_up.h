#pragma once
// 0x205E90: the state of a computer-driven car relative to the leader, in the duel, Battle Royal and Pac-Man (assumed: a catch-up and slow-down
// state: 1 when its score is far enough above the leader's, 2 for a class of car when it is close, 0 otherwise), and whether the
// car's status entry is flagged. Ported from the instruction order. The roles are assumed from the arithmetic; the names say what
// each value does in it. A pure function of values; where the values live is in catch_up_stage.h and
// docs/behaviour/fields-car.md.
#include <cstdint>

#include "core/race_mode.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"

namespace kamata::sim {

// Leading: the car's score is well above the leader's (the score is taken to grow with progress: assumed).
enum class CatchUpMode : std::int32_t { None = 0, Leading = 1, Close = 2 };

struct CatchUpInputs {
  core::RaceMode raceMode;       // the logic is for the duel, Battle Royal and Pac-Man
  std::int32_t score;            // the car's own, and the leader's
  std::int32_t leaderScore;
  CatchUpMode mode;
  std::int32_t leadingLimit;     // the car's data: the lead above which the mode is Leading
  std::int32_t aheadLimit;       // the car's data: the deficit below which the mode is reset
  std::int32_t carClass;
  std::int32_t lapThreshold;     // the game's value; in the duel a car below it keeps its mode
  std::int32_t lap;              // the car's own
  std::int32_t place;            // the car's own
};

struct CatchUpResult {
  bool applies;       // false: the game mode is not 1 or 5 and nothing changes
  CatchUpMode mode;
  bool flagged;       // the car's entry in the status table is set
};

namespace catch_up_detail {
constexpr std::int32_t kScoreUnit = 100;
}  // namespace catch_up_detail

inline CatchUpResult updateCatchUp(const CatchUpInputs& in) {
  using namespace catch_up_detail;
  if (!catchUpRunsInRaceMode(in.raceMode)) return {false, in.mode, false};
  CatchUpMode mode = in.mode;
  const std::int32_t delta = (in.score - in.leaderScore) / kScoreUnit;
  if (delta < 0) {
    if (mode == CatchUpMode::Close) mode = CatchUpMode::None;
    if (delta < -in.aheadLimit) mode = CatchUpMode::None;
  } else if (in.leadingLimit < delta) {
    mode = CatchUpMode::Leading;
  } else if (in.carClass == kFollowingClass && mode != CatchUpMode::Leading) {
    mode = CatchUpMode::Close;
  }
  if (in.raceMode != core::RaceMode::PacMan && !(in.lap < in.lapThreshold)) {
    if (mode == CatchUpMode::Leading) mode = CatchUpMode::None;
    if (mode == CatchUpMode::Close && !(in.place < kLeadingPlaces)) mode = CatchUpMode::None;
  }
  const bool flaggedClass = static_cast<std::uint32_t>(in.carClass) - static_cast<std::uint32_t>(kFirstFlaggedClass) < static_cast<std::uint32_t>(kFlaggedClassCount);
  return {true, mode, flaggedClass && mode == CatchUpMode::Leading};
}

}  // namespace kamata::sim
