#pragma once
// The race's end as the host acts on it (docs/behaviour/race-flow.md 5): running until the leave (0x212C70) has run, then what the exit word says. The leave is `SimState::raceLeft`, ours:
// the original's is the flow's handler word (0x334E04), which is the flow layer's, not the simulation's.
#include <cstdint>

#include "sim/race_end.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// `Retired` is the pause menu's retire (the game restarts the race through its set-up: the host builds a fresh state from the load), `Quit` its way out to the menus.
enum class RaceOutcome : std::uint8_t { Running, Finished, TimeUp, Retired, Quit };

inline RaceOutcome outcomeOfExit(std::int32_t exitCode) {
  switch (exitCode) {
    case kExitFinished: return RaceOutcome::Finished;
    case kExitTimeUp: return RaceOutcome::TimeUp;
    case kExitRetire: return RaceOutcome::Retired;
    case kExitQuit: return RaceOutcome::Quit;
    default: return RaceOutcome::Running;
  }
}

inline bool raceHasLeft(const SimState& state) { return state.raceLeft != 0; }
inline RaceOutcome raceOutcome(const SimState& state) { return raceHasLeft(state) ? outcomeOfExit(state.end.exitCode) : RaceOutcome::Running; }

}  // namespace kamata::sim
