#pragma once
// 0x205E90 over the car record: the catch-up state of a computer-driven car against the leader, and the flag of its player (catch_up.h has the
// arithmetic). The fields it reads and writes are named in docs/behaviour/car-fields.tsv.
#include <cstdint>

#include "core/race_mode.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"
#include "sim/catch_up.h"
#include "sim/race_mode_rules.h"

namespace kamata::sim {

// The game's words: the race mode, the pointer to the leader's car (assumed from the arithmetic: the word is also the first of the players' cars; the
// stage only reads its score) and the lap threshold.
struct CatchUpGlobals {
  core::RaceMode raceMode;
  std::uint32_t leader;
  std::int32_t lapThreshold;
};

// `scoreAt(pointer)` is the score of the car a pointer names (asked only in the modes the state is kept in; the stage stores no score, so a leader that is
// the car itself reads what the copy holds: simstate 7.5) and `storePlayerFlag(player, flagged)` sets or clears the flag of the car's player in the table
// of the players' status, which nothing in the tree reads.
template <class ScoreAt, class StorePlayerFlag>
void stepCarCatchUp(Car& car, const CarBody& body, const CatchUpGlobals& globals, ScoreAt scoreAt, StorePlayerFlag storePlayerFlag) {
  CatchUpInputs in{};
  in.raceMode = globals.raceMode;
  in.mode = static_cast<CatchUpMode>(car.driverMode);
  if (catchUpRunsInRaceMode(in.raceMode)) {
    in.score = static_cast<std::int32_t>(car.trackKey);
    in.leaderScore = scoreAt(globals.leader);
    in.leadingLimit = body.catchUpLeadingLimit;
    in.aheadLimit = body.catchUpTrailingLimit;
    in.carClass = static_cast<std::int32_t>(body.carClass);
    in.lapThreshold = globals.lapThreshold;
    in.lap = static_cast<std::int32_t>(car.lap);
    in.place = static_cast<std::int32_t>(car.standing);
  }
  const CatchUpResult out = updateCatchUp(in);
  if (!out.applies) return;
  car.driverMode = static_cast<std::uint32_t>(out.mode);
  storePlayerFlag(body.player, out.flagged);
}

}  // namespace kamata::sim
