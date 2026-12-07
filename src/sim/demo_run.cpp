#include "sim/demo_run.h"
#include "core/race_mode.h"

#include "core/library_random.h"
#include "sim/car_draw_frames.h"
#include "sim/car_sound_step.h"
#include "sim/cars_by_ref.h"
#include "sim/demo_camera_step.h"
#include "sim/demo_sound_stage.h"
#include "sim/draw_select_step.h"
#include "sim/light_trails_step.h"
#include "sim/race_mode_rules.h"
#include "sim/scenery_input.h"
#include "sim/scenery_sound_stage.h"
#include "sim/silent_listener.h"
#include "sim/sim_fault.h"
#include "sim/spark_burst_log.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim {

namespace {

// 0x219070's calls on the sound (demo_sound_stage.h): the fade out's ramps, the end of the sound, from the clock before and after its step. The stop-all's flush reads the tick's report and the flush's pan table,
// as the replay's handler passes them.
void stepDemoSound(SimState& state, const SimData& data, const DemoClock& before, const DemoClock& after, const SoundReport& report, Events& events) {
  if (!data.sound.hasTable()) return;
  StateSoundTables tables(state.sound, data.sound);
  applyDemoSound(tables, {state.sound.course, state.sound.engineVoices, state.sound.carEffects}, demoSoundCalls(before, after), report, [&data](std::uint32_t i) { return data.sound.pan[i]; },
                 [&events](const SoundEvent& event) { events.sound.push_back(event); });
}

}  // namespace

bool stepDemoRaceTick(SimState& state, const SimData& data, const ViewData& view, ViewRun& run, const PadSetups& setups, const TickInput& input, Events& events, bool start, DemoClockMode clockMode) {
  if (raceModeOf(state.race) != core::RaceMode::Demo) throw SimFault("demo run: the race is not the demo (mode 8)");
  // The cars' sound hears the listener the tick before stored (0x2169E0's silent branch, below). The demo camera's two notice bytes are the listener record's own (0x1E373B9 and 0x1E373BA: `SoundListener::flag` and
  // `jingle`): the camera sets them, the sound reads and clears them, so they go into the record for the sound and come back to the camera after it. The sound draws from the library's generator, which the demo's camera
  // shares, as the game's does (car-sound.md 4.5 (3)).
  stepSilentRaceTick(state, data, setups, input, run, events);
  run.carFrames = carDrawFrames(state, data, run.carFrames.serial);   // the tick's draw frames, made once for the cull, the trails and the picture (D81)
  const DemoClock clockBefore = run.clock;
  const DemoClockStep clock = stepDemoClock(run.clock, start, clockMode);
  run.handlerFade.layers[0] = clock.fade;
  stepDemoSound(state, data, clockBefore, run.clock, input.soundReport, events);
  const std::uint32_t lampRefreshBefore = run.camera.lampRefresh;
  core::LibraryRandomStream random{state.libraryRandom};
  stepDemoCamera(run.demo, run.camera, view.demo, view.camera, state, data, DemoPad{}, random, run.shake);
  state.libraryRandom = random.state;
  storeSilentListenerSpot(state, run.demo);                                  // 0x2169E0(0, 0), after the camera
  storeSilentListenerPose(run.camera.listener, state, run.camera, run.demo);
  const std::size_t followed = poolIndexChecked(state.race.allCars[static_cast<std::size_t>(run.demo.car)], "demo run: the followed car is not a car of the pool");
  stepDemoDrawSelection(run.selection, state, data, run.carFrames, view.draw, run.camera, DemoDraw{followed, demoShotShows(run.demo)});
  applyTint(state, run.selection);
  grantParticles(state, run.selection);
  stepLightTrails(run.trails, state, data, run.carFrames, view.draw, run.selection, run.camera, run.camera.lampRefresh != lampRefreshBefore);
  stepSparkLog(run.sparks, events);
  SceneryInput scenery = sceneryInputOf(state);
  scenery.node = run.demo.node;   // in mode 8 the node is the demo camera's word (0x1D691BC), the lap code the lap modulo 4
  stepSceneryWithSound(run.scenery, view.scenery, scenery, state, data, run.camera.listener);   // 0x239740 is called by the wrapper too (scenery-objects.md), with the silent table of events that the loader read for mode 8
  lightScenery(run.scenery, view.draw.light);
  return clock.over;
}

}  // namespace kamata::sim
