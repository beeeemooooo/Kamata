#pragma once
// `kamata --race`: the composition of a race from the user's disc (K3 plan 3.9): the loader's data, the simulation, the view adapter and the frontend, run over a replay's inputs
// with no oracle file read. This is the headless command: the whole race with no window or device (the windowed run is `live/live_run.h`).
#include <cstdint>
#include <string>

#include "host/options.h"
#include "sim/race_outcome.h"

namespace kamata::host {

// The exit codes: the run was as asked (and its hash equal when one was expected); the hash differs or the simulation refused a tick; an error (usage, no disc, no replay, a load
// that failed).
inline constexpr int kRaceExitSame = 0, kRaceExitDifferent = 1, kRaceExitError = 2;

// Runs the race `options` describe with no window and no device, and prints what it did. Returns one of the exit codes above.
int runHeadlessRace(const RaceOptions& options);

// How a run ended, for the exit code of both runs: why it stopped early if the simulation refused a tick, whether the user ended it (the window closed), how many ticks ran and the
// replay hash they made.
struct RaceVerdict {
  std::string refusal;
  bool stoppedByUser = false;
  std::uint64_t ticks = 0;
  std::uint64_t replayHash = 0;
  sim::RaceOutcome outcome = sim::RaceOutcome::Running;   // how the race ended when it did (a finish, the time limit): the run stops there and it is not a refusal
};

// The exit code of a finished run, saying on stderr what is not as asked: a refused tick or a hash that is not the expected one (`expect`, 16 hex digits, empty: none asked) is
// `kRaceExitDifferent`; a run the user ended with a hash expected cannot be compared and is too; a run the user ended with none asked is as asked.
int raceExitCode(const RaceVerdict& verdict, const std::string& expect);

}  // namespace kamata::host
