#pragma once
// The rules of the two handlers that are not the race's: the demo's (0x2191F8) and the replay's (0x216620). Both call 0x215668 where the race calls 0x215578: no flow, no recording mode, no times,
// the lap and section of every car by the checkpoint step (0x214788), and for the human players 0x215378 on top of it. In the original the two functions share their head, the two-player race's leader.
#include <cstdint>

#include "core/race_mode.h"
#include "sim/bound_support.h"
#include "sim/checkpoint_stage.h"
#include "sim/race_mode_rules.h"
#include "sim/rules_view.h"
#include "sim/sim_fault.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// The head of 0x215578 and 0x215668 alike: in the two-player race the leader of the last tick's places is written before the players (a tie is the second player's).
inline void stepLeaderPlayer(SimState& state) {
  Race& race = state.race;
  if (raceModeOf(race) != core::RaceMode::TwoPlayers) return;
  if (race.playerCount != 2) throw SimFault("rules: the two-player race has two players");
  race.leaderPlayer = static_cast<std::int32_t>(bound::poolCar(state, race.playerList[0]).rank) < static_cast<std::int32_t>(bound::poolCar(state, race.playerList[1]).rank) ? 0 : 1;
}

// 0x215668. A human player's car goes through 0x215378: the checkpoint step, then, when the lap changed, the byte 0x1E36811 that makes every car sound its marks from then on, and, when the car's lap
// is beyond the race's laps (`Race::lapThreshold`, hub +0x2C) while the game's mode is below 4, the end is asked of the mode machine (`modeSeen` 4, 0x213C08). The computer-driven cars take the
// checkpoint step alone. A demo has no player, so for it the first part never runs.
inline void stepDemoRules(SimState& state, const RulesView& view) {
  Race& race = state.race;
  if (race.playerCount < 0 || race.playerCount > static_cast<std::int32_t>(std::size(race.playerList))) throw SimFault("rules: the count of players is beyond the hub's list");
  if (race.computerCount < 0 || race.computerCount > static_cast<std::int32_t>(std::size(race.computerList))) throw SimFault("rules: the count of computer-driven cars is beyond the hub's list");
  stepLeaderPlayer(state);
  for (std::int32_t i = 0; i < race.playerCount; ++i) {
    Car& car = bound::poolCar(state, race.playerList[static_cast<std::size_t>(i)]);
    const std::uint32_t before = stepCheckpoint(car, view.checkpoint);
    if (before != car.lap) state.sound.carSound.marksEverywhere = 1;
    if (race.lapThreshold < static_cast<std::int32_t>(car.lap) && race.gameMode < kModeFinished) race.modeSeen = kModeFinished;
  }
  for (std::int32_t i = 0; i < race.computerCount; ++i) stepCheckpoint(bound::poolCar(state, static_cast<std::uint32_t>(race.computerList[static_cast<std::size_t>(i)])), view.checkpoint);
}

}  // namespace kamata::sim
