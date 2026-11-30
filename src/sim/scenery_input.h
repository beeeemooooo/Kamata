#pragma once
// The words the scenery step reads, from the state a tick ended in (docs/behaviour/scenery-objects.md 3.1). The original reads them from the fixed addresses of the first car of the pool (not the viewer's car) and of the
// hub; the pool is cleared on the field the flyover's counter (`0x1D691B0`, `IntroClock::counter`) is 1, which is the first tick of the flyover once the clock has stepped (the view driver steps the clock before the draw functions
// call `0x239740`, intro.md 1).
#include "sim/race.h"
#include "sim/race_flow_stage.h"
#include "sim/race_mode_rules.h"
#include "sim/scenery.h"
#include "sim/sim_state.h"

namespace kamata::sim {

inline SceneryInput sceneryInputOf(const SimState& state) {
  const Car& car = state.cars[0];
  SceneryInput in;
  in.node = static_cast<std::int32_t>(car.node);
  in.lap = static_cast<std::int32_t>(car.lap);
  in.lapThreshold = state.race.lapThreshold;
  in.raceMode = raceModeOf(state.race);
  in.courseSub = state.race.courseSub;
  in.reset = state.intro.counter == 1;
  in.paused = raceIsPaused(state.race);
  in.randomState = state.libraryRandom;
  return in;
}

}  // namespace kamata::sim
