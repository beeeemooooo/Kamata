// The rear mirror's rule (src/sim/race_run.h `hasMirrorView`; parked behind the developer's --rear-mirror, off by default: docs/status/k8/rear-mirror.md): shown only with the option on, in a one-player race past the
// flyover, in the view from the car, never in a silent run (the demo, a replay). That the mirror's pass leaves the state alone is the const signatures of its camera and selection steps, and the replay hashes.
#include <cstdio>
#include <memory>

#include "check.h"
#include "core/race_mode.h"
#include "sim/race_run.h"
#include "sim/view_run.h"

int g_failures = 0;

namespace {

using namespace kamata;

void theMirrorShowsOnlyWhereTheGameShowsIt() {
  auto state = std::make_unique<sim::SimState>();
  state->race.raceMode = static_cast<std::int32_t>(core::RaceMode::GrandPrix);
  state->race.playerCount = 1;
  state->race.gameMode = 1;
  state->race.silence = 0;
  sim::ViewRun run;
  run.camera.mode = sim::kDriverCamera;
  CHECK(!sim::hasMirrorView(*state, run));   // off by default
  run.rearMirror = true;
  CHECK(sim::hasMirrorView(*state, run));
  run.camera.mode = sim::kChaseCamera;
  CHECK(!sim::hasMirrorView(*state, run));   // the chase camera has none
  run.camera.mode = sim::kDriverCamera;
  state->race.gameMode = 0;
  CHECK(!sim::hasMirrorView(*state, run));   // the flyover has none
  state->race.gameMode = 1;
  state->race.silence = 1;
  CHECK(!sim::hasMirrorView(*state, run));   // the demo and a replay have none
  state->race.silence = 0;
  state->race.raceMode = static_cast<std::int32_t>(core::RaceMode::TwoPlayers);
  state->race.playerCount = 2;
  CHECK(!sim::hasMirrorView(*state, run));   // the two-player race's second view is its own
}

void makeViewRunCarriesTheOption() {
  const sim::ViewData data{};
  CHECK(!sim::makeViewRun(data, {}).rearMirror && sim::makeViewRun(data, {.rearMirror = true}).rearMirror);
}

}  // namespace

int main() {
  theMirrorShowsOnlyWhereTheGameShowsIt();
  makeViewRunCarriesTheOption();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("mirror view: all checks passed\n");
  return 0;
}
