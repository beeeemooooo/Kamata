#pragma once
// The records of a run that follows the picture's side (K3 S4, docs/behaviour/draw-select.md 1): what the camera and the draw selection keep beside the state (`ViewRun`) and what
// they read beside the data (`ViewData`), as `DrawSelection` and `CameraState` are held beside `SimState` (K3 plan 3.2). `stepView` and `stepViewedRaceTick` (race_run.h) use them.
#include "sim/camera_constants.h"
#include "sim/camera_state.h"
#include "sim/car_draw_frame.h"
#include "sim/demo_camera_state.h"
#include "sim/demo_clock.h"
#include "sim/demo_path.h"
#include "sim/draw_data.h"
#include "sim/draw_select.h"
#include "sim/intro_fade.h"
#include "sim/intro_path.h"
#include "sim/light_trails.h"
#include "sim/race_camera_mode_state.h"
#include "sim/scenery.h"
#include "sim/scenery_data.h"
#include "sim/shot_shake.h"
#include "sim/spark_burst_log.h"
#include "sim/start_signal.h"

namespace kamata::sim {

struct ViewData {
  CameraConstants camera;   // `load::loadCameraConstants`
  DrawData draw;            // `load::loadDrawData`
  IntroPath intro;          // `load::loadIntroPath`: the shots of the race-start flyover (a state that has none is refused where the flyover is played)
  SceneryData scenery;      // `load::loadSceneryData`: the events and animations of the scenery objects (K3b W6; empty: none)
  DemoPath demo;            // `load::loadDemoPath`: sections 1 to 3 of the same file, the demo camera's shots by node range (demo-camera.md)
};

// One view's pass, the second view of the two-player race (K6 M2: `0x2123E8(1)`, `0x218968(3)`): its camera, its draw selection and its light trails' ring. The original has one camera block and one selection block, which the second view
// overwrites; Kamata keeps each view's own so that the picture can draw both (the facts of the first view are the ones the oracle's trace never holds).
struct ViewPass {
  CameraState camera;
  RaceCameraModeState modes;   // the camera's chase filter (mode 1) and height word (mode 2): `makeViewRun` seeds it
  DrawSelection selection;
  LightTrails trails;
};

// What the view side keeps from one tick to the next. A tick the view side did not run (`isViewed` false: a demo or a replay) leaves it as it was, so it is stale then, not current.
struct ViewRun {
  // The debug cycle of the camera button (OURS, not the game's; a per-race option set once by `makeViewRun`, never a per-tick input): a press of the view button steps the race camera through every ported mode instead of toggling
  // the view from the car and the chase camera. It is in no `SimState` member and in no replay file, but it is not free of the state hash: the camera mode it selects changes the cars' particle permission (`grantParticles`,
  // the game's own rule: the viewer is handed to the car pass in every mode but the view from the car), which the next update reads. A race recorded with it would not reproduce without it, so the host never records one.
  bool cycleCameraModes = false;
  // The extra chase camera (OURS, the player's setting `extra_chase_camera`; set once by `makeViewRun`, never a per-tick input): the view button goes from the view from the car to the chase camera, then to the chase camera
  // framed farther back (`RaceCameraModeState::extraChase`), then back (`ViewButtonRule::ExtraChaseCycle`). Not in `SimState`, but not free of the state hash either (the extra framing moves the eye, and the cars' cull and particle
  // permission follow the eye): a race played with it replays the same only with it, so the recording keeps it (the race start block's word 72, docs/formats/REPLAY.md 2.6). The debug cycle wins over it.
  bool extraChaseCycle = false;
  // The one-player race's rear mirror (ours to switch on: the game's option word 0x333B34 has no writer; the developer's --rear-mirror; PARKED, not for the launch: docs/status/k8/rear-mirror.md): a second, small view behind the car while the
  // view from the car is on (hasMirrorView), in second. PARKED (docs/status/k8/rear-mirror.md): its pass writes only its own camera and selection (no particle permission, no trails' bank 1), so the state is the same with it or without.
  bool rearMirror = false;
  CarDrawFrames carFrames;   // the draw frame of every car of the pool for the tick, made once at the tick's entry (`stepViewedRaceTick`, `stepDemoRaceTick`, right after the race step) before the cull and the trails read it; the view's adapter reads it too and refuses a frame it has shown (D81)
  CameraState camera;
  RaceCameraModeState modes;   // the first view's (`ViewPass::modes` is the second's)
  DrawSelection selection;
  StartSignal signal;   // the start signal's and the signs' state (the props' lit state; K3b W5)
  LightTrails trails;   // the cars' light-trail rings (docs/behaviour/render-trails.md; K3b B3d): their matrices and refresh flags; the levels they write are in the state
  SceneryPool scenery;  // the scenery objects (docs/behaviour/scenery-objects.md): stepped by `stepViewedRaceTick`, `stepReplayView` and `stepDemoRaceTick` after the tick, read by no stage and in no hash of the state; its positional sound writes `SimState::sound` and draws `SimState::libraryRandom` (`stepSceneryWithSound`, D2038)
  SparkBurstLog sparks; // the bursts of sparks alive (D452; docs/status/k3b-effects.md): stepped by `stepViewedRaceTick` from the tick's events, in no hash of the state
  ShakeState shake;   // the shake's smoothed pair, played by the flyover, the demo and the replay (gp - 0x6A44 and gp - 0x6A40, shot_shake.h); the flow carries it between races (`flow::ScreenContext::shake`); in no hash of the state (its draws are in `SimState::libraryRandom`)
  ViewPass second;    // view 1 of the two-player race (`hasSecondView`), or the rear mirror (`hasMirrorView`): stale otherwise and before the countdown
  // (More state of the demo's own would move into a record owned by the demo: `demo` and `clock` are the two it has so far.)
  DemoCameraState demo; // the demo camera's records (docs/behaviour/demo-camera.md 2): stepped by `stepDemoRaceTick` only
  DemoClock clock;      // the demo wrapper's clock (demo_clock.h), stepped by `stepDemoRaceTick` only
  // The fade the tick's handler drew over the picture (layer 0; the flyover's own path, `ViewFacts::screenFade`): the demo wrapper's (`stepDemoRaceTick`) or the replay handler's (`stepViewedRaceTick` on a
  // tick of the replay, and on the tick that starts it). None in a race.
  IntroFades handlerFade;
};

// The run of a race that starts: every record fresh, except the replay camera's free view 3 drift step, which holds the executable's word at load (`FreeViewTrackState::driftStep`), and the race camera's
// mode 2 height (`RaceCameraModeState::aboveHeight`: the same, 0x333B04 at load). Every place that begins or restarts a
// race makes its `ViewRun` with this (`host::RaceSession`).
struct ViewRunOptions {
  bool cycleCameraModes = false;   // `ViewRun::cycleCameraModes`: the host's debug option of the race, false for every race a replay file or the game's own rules run
  bool extraChaseCycle = false;    // `ViewRun::extraChaseCycle`: the player's extra chase camera, from the race's start (a replay file's says whether its race had it)
  bool rearMirror = false;         // `ViewRun::rearMirror`: the developer's --rear-mirror (parked)
};

inline ViewRun makeViewRun(const ViewData& view, const ViewRunOptions& options) {
  ViewRun run;
  run.cycleCameraModes = options.cycleCameraModes;
  run.extraChaseCycle = options.extraChaseCycle;
  run.rearMirror = options.rearMirror;
  run.demo.freeTrack.driftStep = view.camera.freeTrack.driftStepAtLoad;
  run.modes = makeRaceCameraModeState(view.camera.modes);
  run.second.modes = makeRaceCameraModeState(view.camera.modes);
  return run;
}

}  // namespace kamata::sim
