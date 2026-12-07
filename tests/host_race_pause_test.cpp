// The pause and the end of a race as the host steps them (src/host/tick_step.h; docs/behaviour/race-flow-host.md 1 and 4): a Start press pauses the designed default race, the paused ticks keep the
// scene still and the controller quiet, the menu's Resume runs the race again, its Quit leaves it, and a race that has left answers `TickKind::Ended` and is not stepped again. Needs the user's disc
// (skipped, never passed, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER: exit code 77). No window, no device.
#include <cstdint>
#include <cstdio>
#include <optional>

#include "check.h"
#include "core/vec4.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"
#include "host/tick_step.h"
#include "sim/race_flow_stage.h"
#include "view/view_hash.h"

int g_failures = 0;

using namespace kamata;

namespace {

// The facts of a tick without what still moves in a paused one: the HUD's timers, the race clock and the particles and sparks. The scenery objects do not move (the keyframe step is stopped by the pause word, scenery-objects.md 3.3).
std::uint64_t sceneHash(view::ViewFacts facts) {   // of one view
  facts.hud = {};
  facts.raceTicks = 0;
  facts.particles = {};
  facts.sparks = {};
  return view::hashViewFacts(facts);
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  if (host::discPath(options).empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const core::CounterClock clock;
  auto prepared = host::prepareRace(options, host::discPath(options), clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return 1;
  host::PreparedRace& race = prepared.value;
  host::RaceSession& session = *race.session;
  host::HashChain chain;
  const auto step = [&](std::uint64_t tick, bool start, std::optional<sim::PauseChoice> choice, std::uint8_t throttle = 0) {
    host::ControlState controls;
    controls.start = start;
    controls.throttle = throttle;
    return host::stepTick(session, race.source, tick, chain, controls, race.sound.get(), choice);
  };

  // The flyover ends at tick 720 and the countdown starts; a press well after it pauses at the end of its tick.
  // The animated props' counter (0x334AC0, D65) counts one a tick from the first tick, through the flyover and the countdown (the oracle's r4 trace: 1 at the first update-tree tick and one more every tick after it).
  std::uint64_t tick = 0;
  for (; tick < 900; ++tick) {
    const host::TickResult stepped = step(tick, false, std::nullopt);
    CHECK(stepped.kind == host::TickKind::Stepped && !stepped.paused);
    CHECK(session.startSignal().counter == static_cast<std::int32_t>(tick) + 1);
  }
  const host::TickResult pressing = step(tick++, true, std::nullopt);
  CHECK(pressing.kind == host::TickKind::Stepped && pressing.paused && pressing.pause.choice() == sim::PauseChoice::None);
  const std::int32_t counterAtPause = session.startSignal().counter;   // the tick that paused was an ordinary one: 0x221528 ran in it, and runs in no paused tick (the oracle's `k5-pause-a`: 1089 from the pause's first tick to its last)
  CHECK(counterAtPause == 901);

  // Paused ticks are ordinary calls: the scene does not move (the cars, the camera, the draw selection and the trails of the facts are the same), the controller is quiet, and the menu has not chosen.
  const std::uint64_t first = sceneHash(session.current().views[0]);
  for (int i = 0; i < 40; ++i) {
    const host::TickResult stepped = step(tick++, false, sim::PauseChoice::None);
    CHECK(stepped.kind == host::TickKind::Stepped && stepped.paused && stepped.rumble == host::RumbleLevels{});
    CHECK(sceneHash(session.current().views[0]) == first && sceneHash(session.previous().views[0]) == first);
    CHECK(session.startSignal().counter == counterAtPause);   // frozen while paused
  }

  // The menu's Resume: the race runs again from the next tick (the original's: the pause word is 0 after the resume tick) and the scene moves.
  const host::TickResult resuming = step(tick++, false, sim::PauseChoice::Resume);
  CHECK(resuming.kind == host::TickKind::Stepped && !resuming.paused && resuming.pause.choice() == sim::PauseChoice::Resume);
  for (int i = 0; i < 5; ++i) CHECK(!step(tick++, false, std::nullopt).paused);
  CHECK(sceneHash(session.current().views[0]) != first);
  CHECK(session.startSignal().counter == counterAtPause + 5);   // counting again, one a tick, from the first ordinary tick after the resume tick

  // A second press, after the 30 ticks the resume asks for, pauses again; the menu's Quit leaves the race in its own tick, and a race that has left is not stepped again.
  // The car is driven to speed first: the tick that begins the pause runs the views (the original's handler begins the pause in its unpaused branch and still runs 0x2123E8, race-flow.md 1), so the camera
  // follows the car's last step into the paused picture (2026-12-07: it did not, and the paused chase camera hung a step behind the car).
  for (int i = 0; i < 200; ++i) step(tick++, false, std::nullopt, 255);
  const core::Vec4 eyeBefore = session.viewRun().camera.eye;
  CHECK(step(tick++, true, std::nullopt, 255).paused);
  const core::Vec4 eyePaused = session.viewRun().camera.eye;
  CHECK(eyePaused.x != eyeBefore.x || eyePaused.y != eyeBefore.y || eyePaused.z != eyeBefore.z);
  CHECK(session.outcome() == sim::RaceOutcome::Running);
  const host::TickResult leaving = step(tick++, false, sim::PauseChoice::Quit);
  CHECK(leaving.kind == host::TickKind::Stepped && session.outcome() == sim::RaceOutcome::Quit);
  const host::TickResult ended = step(tick++, false, std::nullopt);
  CHECK(ended.kind == host::TickKind::Ended && ended.outcome == sim::RaceOutcome::Quit);
  CHECK(step(tick++, false, std::nullopt).kind == host::TickKind::Ended);   // and again: the end is not a refusal and nothing moves
  return g_failures == 0 ? 0 : 1;
}
