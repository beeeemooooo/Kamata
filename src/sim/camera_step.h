#pragma once
// `sim::stepCamera`: the race camera's tick over the simulation's records (docs/behaviour/view.md 9; K3 plan 3.2). It reads the state the tick ended in and the
// pad's two buttons, writes only the camera's own state, and runs after `step` (or `stepRace`) and before the adapter takes the tick. Throws `SimFault` for what the
// camera does not take (camera_stage.h) and for a race whose first view has no car.
#include "sim/camera_constants.h"
#include "sim/camera_modes.h"
#include "sim/camera_stage.h"
#include "sim/camera_state.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// The words the camera stage reads, from the state (`Race::allCars[view]` is the car of the view) and the data (its footprint).
CameraInput cameraInputOf(const SimState& state, const SimData& data, const CameraPad& pad, std::int32_t view);

// The chase camera's ground, from the data: the course, the search's constants, the frame quad's scale and the arctangent table (`RaceCameraGround`). One place for the simulation and the lockstep.
RaceCameraGround raceCameraGroundOf(const SimData& data);

// `modes` is the view's chase filter and mode 2's height (race_camera_mode_state.h; `ViewRun::modes`, `ViewPass::modes`); `rule` is what a press of the view button does (the run's, `ViewRun::cycleCameraModes`). The two untraced
// words of the modes are zero (`RaceCameraUntracedWords`).
void stepCamera(CameraState& camera, const CameraConstants& constants, const SimState& state, const SimData& data, const CameraPad& pad, std::int32_t view, RaceCameraModeState& modes, ViewButtonRule rule);

// The one-player race's rear-mirror camera (`0x2123E8(1)`: `0x200518` with mode 3 over the first view's car; docs/status/k8/playtest-4-race.md 3b): `first`'s flags and planes, the mirror's focal and pose, no
// listener of its own. Writes only `mirror`.
void stepMirrorCamera(CameraState& mirror, const CameraState& first, const CameraConstants& constants, const SimState& state, const SimData& data);

// 0x2169E0's flag and node for player 0 at the end of a viewed tick: the node of the car `Race::allCars[0]` names (D446). Throws `SimFault` for a first view with no car, as `cameraInputOf` does.
// For view 1 (the two-player race) it is record 1 and the car `allCars[1]` (D446, K6 M2).
void storeListenerSpot(SimState& state, std::int32_t view = 0);

}  // namespace kamata::sim
