#pragma once
// The start signal and the roadside signs' state, held BESIDE `SimState` (docs/behaviour/course-draw-passes.md 9.2; K3b W5, plan U8b, D52): the words `0x334AB0` to `0x334AD0` that the original's presentation routine
// `0x2210C8` keeps from one tick to the next (the red, green and yellow lamps' fades, which ramp over ticks, the message the gantry's board shows, the roadside sign, the yellow's blink) and the picture's props read.
// It reads the race and the player's car and writes only itself: the simulation never reads it, and the state hash does not see it. `stepStartSignal` runs once a tick: in the race after the tick
// (`stepView`), in the replay in `stepReplayView` with the words the handler read where the game calls it (`ReplayRun::signalInput`).
#include <cstdint>

#include "core/race_mode.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

struct StartSignal {
  std::int32_t light = 0;         // 0x334AB0: 0 red, 1 green, 2 yellow
  std::int32_t lastSign = 0;      // 0x334AB4: the roadside sign chosen last (the next choice differs from it)
  std::int32_t message = -1;      // 0x334AB8: the part the gantry's board shows (7, 8, 9 the start's 3, 2 and GO; 10 and 11 the lap's; -1 none)
  std::int32_t sign = -1;         // 0x334ABC: the roadside sign's part (0xC to 0x13; -1 none)
  std::int32_t redFade = 0;       // 0x334AC4: 0 to 0x80
  std::int32_t greenFade = 0;     // 0x334AC8
  std::int32_t yellowFade = 0;    // 0x334ACC
  std::int32_t blink = 0;         // 0x334AD0: the yellow's counter
  std::int32_t counter = 0;       // 0x334AC0: the ticks `0x221528` has run since the course's load (zero there, `0x220FA0`; one added after each call): the frame the animated props' small picture is at (animated_props.h)

  bool operator==(const StartSignal&) const = default;
};

// What the state reads: the race's words (the hub's mode and direction and start node and laps, the game's state word and frame counter, the course's node count) and the first car's lap, laps finished, node and rank.
struct StartSignalInput {
  core::RaceMode raceMode = core::RaceMode::GrandPrix;  // 0x1DBFCE0
  std::int32_t gameMode = 0;        // 0x1DC0140
  std::int32_t clock = 0;           // 0x1DC0138: the game's frame counter
  bool reverse = false;             // 0x1DBFCF0 is not zero: the course runs in reverse
  std::int32_t startNode = 0;       // 0x1DBFD00
  std::int32_t lapThreshold = 0;    // 0x1DBFD0C
  std::int32_t nodeCount = 0;       // 0x334D44
  std::int32_t lap = 0;             // car 0's +0x204
  std::int32_t finishedLaps = 0;    // +0x218
  std::int32_t node = 0;            // +0x1BC
  std::int32_t rank = 0;            // +0xC64
};

// The words the state reads, from the race, the first view's car and the course. Throws `SimFault` for a race whose first view follows no car of the pool.
StartSignalInput startSignalInputOf(const SimState& state, const SimData& data);

// `0x2210C8` (`0x221528` calls it, then adds one to the counter 0x334AC0, `StartSignal::counter`, which `animated_props.h` reads). The two-player race's input reads both players' cars (`startSignalInputOf`).
// The race steps it after the tick (`stepView`); the replay with the words its handler read where the game calls it (`ReplayRun::signalInput`, replay_step.h).
void stepStartSignal(StartSignal& signal, const StartSignalInput& in);

}  // namespace kamata::sim
