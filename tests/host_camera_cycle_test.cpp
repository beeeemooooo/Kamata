// The debug cycle of the camera button (`RaceOptions::debugCameraCycle`, KAMATA_DEBUG_CAMERA_CYCLE; `sim::ViewRun::cycleCameraModes`): over the designed default race, four presses of the view button, one tick each
// after the countdown, take the race camera through modes 1, 2, 3 and back to 0 with no refusal; the option travels from `RaceOptions` through the source and the session to the camera (nothing else sets the rule). Without the
// option the same presses are the game's toggle (0x200E28; the button was held back before, D1049, playtest-2.md 3): modes 1, 0, 1, 0. The camera is the view's side, with the one word the draw writes into the state,
// the cars' particle permission (`Car::particlesAllowed`, the game's own rule: the viewer is handed to the car pass in every mode but the view from the car): the first tick whose permission words differ from the race with no
// presses is the first press' tick. A race that runs from a replay file takes no cycle (the same hashes with the option on and off, the live pads' view button the same), and `--record` with the option is refused. Needs the
// user's disc (skipped, exit code 77, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER) and, for the replay file, KAMATA_R4_REPLAY. No window, no device.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr std::uint64_t kFirstPress = 900;   // well after the flyover (720 ticks) and into the race
constexpr std::uint64_t kPressEvery = 10;
constexpr int kPresses = 4;
constexpr std::uint64_t kReplayTicks = 800;   // past the flyover: the camera of the race runs

struct Run {
  bool ok = false;
  std::uint64_t chain = 0;
  std::array<std::int32_t, kPresses> modes{};   // the camera's mode after each press' tick
  std::vector<std::uint64_t> states, events;    // every tick's hashes
  std::vector<std::uint32_t> permissions;       // every tick's particle permissions, a bit a car
};

// One tick's hashes and permissions into `out`.
bool record(host::PreparedRace& race, const sim::TickInput& input, host::HashChain& chain, Run& out) {
  const auto hashes = race.session->step(input);
  CHECK(hashes.ok());
  if (!hashes.ok()) return false;
  chain.add(hashes.value.state);
  chain.add(hashes.value.events);
  out.states.push_back(hashes.value.state);
  out.events.push_back(hashes.value.events);
  std::uint32_t permissions = 0;
  for (std::size_t car = 0; car < sim::kMaxRaceCars; ++car)
    if (race.session->state().cars[car].particlesAllowed != 0) permissions |= 1u << car;
  out.permissions.push_back(permissions);
  return true;
}

// One run of the designed race from its start over the live controls: the presses when `press`. The rule of the view button is the race's, from the options it was prepared with.
Run run(host::PreparedRace& race, bool press) {
  Run out;
  if (!race.session->restart().ok()) return out;
  host::HashChain chain;
  const std::uint64_t last = kFirstPress + kPressEvery * (kPresses - 1);
  for (std::uint64_t tick = 0; tick <= last + 2; ++tick) {
    const bool pressing = press && tick >= kFirstPress && (tick - kFirstPress) % kPressEvery == 0 && tick <= last;
    host::ControlState controls;
    controls.triangle = pressing;
    if (!record(race, race.source.liveInput(tick, controls), chain, out)) return out;
    if (pressing) out.modes[static_cast<std::size_t>((tick - kFirstPress) / kPressEvery)] = race.session->viewRun().camera.mode;
  }
  out.ok = true;
  out.chain = chain.value();
  return out;
}

// The race of a replay file, `kReplayTicks` ticks of its own inputs; `buttons` is the first player's button word the live controls with the view button pressed give.
struct ReplayRunResult {
  bool ok = false;
  std::uint64_t chain = 0;
  bool sessionCycles = false;
  bool sourceCycles = false;
  std::uint16_t liveButtons = 0;
};

ReplayRunResult runReplayFile(const host::RaceOptions& options, const core::Clock& clock) {
  ReplayRunResult out;
  auto prepared = host::prepareRace(options, host::discPath(options), clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return out;
  host::PreparedRace& race = prepared.value;
  out.sessionCycles = race.session->viewRun().cycleCameraModes;
  out.sourceCycles = race.source.cameraCycle();
  host::ControlState pressed;
  pressed.triangle = true;
  out.liveButtons = race.source.liveInput(0, pressed).pads[0].buttons;
  host::HashChain chain;
  Run unused;
  for (std::uint64_t tick = 0; tick < kReplayTicks; ++tick) {
    const auto input = race.source.input(tick, std::nullopt);
    CHECK(input.ok());
    if (!input.ok() || !record(race, input.value, chain, unused)) return out;
  }
  out.ok = true;
  out.chain = chain.value();
  return out;
}

}  // namespace

int main() {
  host::RaceOptions off;
  off.threads = 8;
  if (host::discPath(off).empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const core::CounterClock clock;
  host::RaceOptions on = off;
  on.debugCameraCycle = true;

  // The options are all that tells the race: the cycle is on from `on` (the live race), off from `off`.
  auto offRace = host::prepareRace(off, host::discPath(off), clock);
  auto onRace = host::prepareRace(on, host::discPath(on), clock);
  CHECK(offRace.ok() && onRace.ok());
  if (!(offRace.ok() && onRace.ok())) return 1;
  CHECK(!offRace.value.session->viewRun().cycleCameraModes && !offRace.value.source.cameraCycle());
  CHECK(onRace.value.session->viewRun().cycleCameraModes && onRace.value.source.cameraCycle());

  const Run none = run(offRace.value, false);   // no presses
  const Run held = run(offRace.value, true);    // the presses without the option: the game's toggle
  const Run cycled = run(onRace.value, true);   // the option: the cycle
  CHECK(none.ok && held.ok && cycled.ok);
  if (!(none.ok && held.ok && cycled.ok)) return 1;
  CHECK(onRace.value.session->viewRun().cycleCameraModes);   // (a restart keeps the race's rule)

  CHECK(cycled.modes == (std::array<std::int32_t, kPresses>{1, 2, 3, 0}));   // modes 1, 2, 3 and back, each press one step, none refused
  // Without the option the button is the game's (docs/status/k8/playtest-2.md 3; it was held back before, D1049, and the camera could not be changed): each press toggles the view from the car and the
  // chase camera (0x200E28: the mode word ^= 1), so the four presses give 1, 0, 1 and 0.
  CHECK(held.modes == (std::array<std::int32_t, kPresses>{1, 0, 1, 0}));
  CHECK(held.chain != none.chain && cycled.chain != none.chain && held.chain != cycled.chain);   // (the pad record holds the press; the two rules leave different cameras, so different particle permissions)

  // The camera does not move the simulation but through the particle permission: it differs from the race with no presses from the first press' tick on, the camera being out of mode 0 then.
  std::size_t first = cycled.permissions.size();
  for (std::size_t t = 0; t < cycled.permissions.size() && first == cycled.permissions.size(); ++t)
    if (cycled.permissions[t] != none.permissions[t]) first = t;
  CHECK(first == kFirstPress);
  std::size_t firstHeld = held.permissions.size();   // the same for the game's toggle
  for (std::size_t t = 0; t < held.permissions.size() && firstHeld == held.permissions.size(); ++t)
    if (held.permissions[t] != none.permissions[t]) firstHeld = t;
  CHECK(firstHeld == kFirstPress);

  // The look-back button (pads.md 4.6: the gamepad's look back, the pad's L2, the setup's inputs 7 and 8) held from a tick of the race poses the camera behind the car (0x200338) while it is held, and
  // releasing it gives the view from the car back.
  {
    host::PreparedRace& race = offRace.value;
    CHECK(race.session->restart().ok());
    host::HashChain chain;
    Run unused;
    bool lookedBack = false, released = false;
    sim::CameraState ahead{};
    for (std::uint64_t tick = 0; tick <= kFirstPress + 12; ++tick) {
      host::ControlState controls;
      controls.gamepad = true;
      controls.stickX = controls.stickY = 0x80;
      controls.lookBack = tick >= kFirstPress && tick < kFirstPress + 10;
      if (!record(race, race.source.liveInput(tick, controls), chain, unused)) break;
      const sim::CameraState& camera = race.session->viewRun().camera;
      if (tick == kFirstPress - 1) ahead = camera;
      if (tick == kFirstPress + 5) lookedBack = camera.lookingBack && camera.lookBackPose && camera.angles.y != ahead.angles.y;
      if (tick == kFirstPress + 12) released = !camera.lookingBack && !camera.lookBackPose;
    }
    CHECK(lookedBack);
    CHECK(released);
  }

  // A race that runs from a replay file takes no cycle: with the option on it is the race it is without (the same chain), the view button of its live pads (the game's own Replay, whose view button it is) is the same pad bit either way, and the option
  // reaches neither the source nor the session.
  const char* r4 = std::getenv("KAMATA_R4_REPLAY");
  if (r4 == nullptr || *r4 == 0) {
    std::printf("no KAMATA_R4_REPLAY: the replay-file part is skipped\n");
    return 77;
  }
  host::RaceOptions replayOff = off;
  replayOff.replay = r4;
  host::RaceOptions replayOn = replayOff;
  replayOn.debugCameraCycle = true;
  const ReplayRunResult fileOff = runReplayFile(replayOff, clock);
  const ReplayRunResult fileOn = runReplayFile(replayOn, clock);
  CHECK(fileOff.ok && fileOn.ok);
  if (!(fileOff.ok && fileOn.ok)) return 1;
  CHECK(fileOn.chain == fileOff.chain);
  CHECK(!fileOn.sessionCycles && !fileOn.sourceCycles && !fileOff.sessionCycles);
  CHECK(fileOn.liveButtons == fileOff.liveButtons);

  // The recording and the cycle do not meet: a race recorded with it would not reproduce without it.
  host::RaceOptions recorded = on;
  recorded.record = "race.krpl";
  CHECK(!host::checkDebugOptions(recorded).ok());
  CHECK(host::checkDebugOptions(on).ok());
  host::RaceOptions recordedOff = off;
  recordedOff.record = "race.krpl";
  CHECK(host::checkDebugOptions(recordedOff).ok());
  return g_failures == 0 ? 0 : 1;
}
