#pragma once
// The end of the race as the frame handler 0x212748 ends a tick (docs/behaviour/race-flow.md 1, 3 and 5): the time limit running out, the time attack's second ending, and the leave
// (0x212C70) in the tick the mode machine reaches 6. `stepFinish` (lap_times_stage.h) is 0x2144C0, shared with the finish in 0x214D30. The pause menu's two ways out are the host's choices
// (race_pause_stage.h). Roles are assumed from the arithmetic.
#include <array>
#include <cstdint>

#include "core/race_mode.h"
#include "sim/car_record.h"
#include "sim/lap_times_stage.h"
#include "sim/pad_record.h"
#include "sim/race_end.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"
#include "sim/rules_view.h"

namespace kamata::sim {

// 0x20F538: the pad channels of both pads cleared: the strongest levels (+0x3A to +0x3F) and the channel's mode and counts (+0x4C to +0x63).
inline void clearPadChannel(Pad& pad) {
  pad.channelSmall = 0;
  pad.channelPeak = 0;
  pad.channelMode = 0;
  pad.channelFirstCount = 0;
  pad.channelSecondCount = 0;
  pad.channelThirdCount = 0;
}

// 0x20F7D8: a pad's output words cleared (the vibration stops).
inline void clearPadOutput(Pad& pad) {
  pad.outputKind = 0;
  pad.outputEnabled = 0;
  pad.outputStrength = 0;
}

// The time attack's second check (0x212748): the first player's lap is 0 and the two words of the car that 0x203A80 computes (`facingAlong`, `movingAlong`) agree and differ from the course's direction
// word. [assumed role: no recording ends a time attack]
inline bool raceModeTwoEnds(const Race& race, const Car& player) {
  return raceModeOf(race) == core::RaceMode::TimeAttack && player.lap == 0 && race.gameMode < kModeFinished &&
         static_cast<std::int32_t>(static_cast<std::int16_t>(player.movingAlong)) == static_cast<std::int32_t>(player.facingAlong) &&
         static_cast<std::int32_t>(static_cast<std::int16_t>(player.movingAlong)) != static_cast<std::int32_t>(race.reverse);
}

// The two checks that end a race the player did not finish, each ending it with `failed` and the time-up exit word (the result of a finish is `kExitFinished`, written by 0x214D30).
template <RulesCallees C>
void stepTimeUp(Race& race, C& callees) {
  const bool timeUp = race.timeLimit == 0 && race.gameMode < kModeFinished && race.modeSeen != kModeFinished;
  const auto ends = [&] {
    race.failed = 1;
    stepFinish(race, callees);
    callees.setExitCode(kExitTimeUp);
  };
  if (timeUp) ends();
  if (raceModeOf(race) == core::RaceMode::TimeAttack && race.playerCount > 0 && raceModeTwoEnds(race, callees.playerCar(0))) ends();
}

// 0x212C70, the part that is simulation state: the pads' channels and output words are cleared and the race is marked as left (`SimState::raceLeft`; the original hands the exit word to the
// flow's handler word, the flow layer's). The sound driver's resets and the draw lists' are not state of the race; the music's stop and the sound reset of an exit other than a finish are
// K4's, not reached by a recording (D1003).
inline void leaveRace(std::array<Pad, kPadCount>& pads, std::uint32_t& left) {
  for (Pad& pad : pads) clearPadChannel(pad);
  for (Pad& pad : pads) clearPadOutput(pad);
  left = 1;
}

}  // namespace kamata::sim
