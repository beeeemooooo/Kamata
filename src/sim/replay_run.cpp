#include "sim/replay_run.h"

#include <cstddef>

#include "core/library_random.h"
#include "core/race_mode.h"
#include "sim/camera_step.h"
#include "sim/cars_by_ref.h"
#include "sim/demo_camera_step.h"
#include "sim/draw_select_step.h"
#include "sim/lap_times_stage.h"
#include "sim/light_trails_step.h"
#include "sim/pad_input.h"
#include "sim/pad_input_stage.h"
#include "sim/race_mode_rules.h"
#include "sim/scenery_input.h"
#include "sim/scenery_sound_stage.h"
#include "sim/silent_listener.h"
#include "sim/sim_fault.h"
#include "sim/spark_burst_log.h"

namespace kamata::sim {

namespace {

// The game's pad word bits the replay's camera reads (0x3683A0, player 0's pressed buttons: the same bits `padInput` names 11, 7 and 8).
constexpr std::uint16_t kViewButton = 0x10, kPreviousCarButton = 0x1, kNextCarButton = 0x2;

DemoPad replayPadOf(const SimState& state, const PadSetup& setup) {
  const Pad& pad = state.pads[0];
  const std::uint16_t pressed = pad.pressedButtons;
  DemoPad out{(pressed & kViewButton) != 0, (pressed & kPreviousCarButton) != 0, (pressed & kNextCarButton) != 0, {}};
  out.free.scheme = pad.scheme;
  out.free.reading = padReadingOf(pad, false);   // the held buttons (0x36839C), the analog bytes and the wheel
  out.free.centre = setup.centre;                // 0x1DBFB38 bytes 0, 2 and 5: the steering stick's rest position, dead zone and full scale
  out.free.lower = setup.steerLower;
  out.free.upper = setup.steerUpper;
  out.free.unmodelledAxis = pad.scheme == 4;     // 0x3683FE is not a member of `Pad`
  return out;
}

// The list place of the car the per-car loop of 0x216620 hands to the car pass: the word `winnerFlag` (0x1DC0B6C), which is 0 outside the two-player race.
std::size_t shownPlace(const SimState& state) {
  const std::int32_t place = raceModeOf(state.race) == core::RaceMode::TwoPlayers ? twoPlayerWinner(state.race) : 0;
  return static_cast<std::size_t>(place);
}

}  // namespace

void startReplayView(ViewRun& run) {
  const FreeViewCarState freeCar = run.demo.freeCar;   // 0x1DBFCA0 ..: outside the words 0x240F68 clears, so the Replay's start keeps them
  const FreeViewTrackState freeTrack = run.demo.freeTrack;   // 0x334A94 .. 0x334AA0 and 0x333B60: outside them as well
  run.demo = DemoCameraState{};
  run.demo.freeCar = freeCar;
  run.demo.freeTrack = freeTrack;
  run.trails = LightTrails{};
}

void stepReplayView(SimState& state, const SimData& data, const ViewData& view, ViewRun& run, const PadSetups& setups, const StartSignalInput& signal, Events& events) {
  stepStartSignal(run.signal, signal);   // 0x221528 (called before the camera in 0x216620)
  const std::uint32_t lampRefreshBefore = run.camera.lampRefresh;
  core::LibraryRandomStream random{state.libraryRandom};
  stepDemoCamera(run.demo, run.camera, view.demo, view.camera, state, data, replayPadOf(state, setups[0]), random, run.shake);   // 0x2413D8 (its car switch draws in a demo only; a shot with the shake draws two a tick in a replay too, D1132)
  state.libraryRandom = random.state;
  storeSilentListenerSpot(state, run.demo);   // 0x2169E0(0, 0), after the camera: the flag and node,
  storeSilentListenerPose(run.camera.listener, state, run.camera, run.demo);   // and the pose the cars' sound hears in the next tick (the replay camera's eye during a shot, else the first place's car: D1955 (e))
  const std::size_t shown = poolIndexChecked(state.race.allCars[shownPlace(state)], "replay: the shown car is not a car of the pool");
  stepDemoDrawSelection(run.selection, state, data, run.carFrames, view.draw, run.camera, DemoDraw{shown, demoShotShows(run.demo)});   // the per-car loop of 0x216620 (the demo's: profile 4 and 5)
  applyTint(state, run.selection);
  grantParticles(state, run.selection);
  stepLightTrails(run.trails, state, data, run.carFrames, view.draw, run.selection, run.camera, run.camera.lampRefresh != lampRefreshBefore);
  stepSparkLog(run.sparks, events);
  stepSceneryWithSound(run.scenery, view.scenery, sceneryInputOf(state), state, data, run.camera.listener);   // 0x239740 (and 0x23A290's sound)
  lightScenery(run.scenery, view.draw.light);
}

}  // namespace kamata::sim
