#pragma once
// One tick of the race-start flyover's camera (docs/behaviour/intro-camera.md; 0x241158's camera half, run in the view driver 0x2123E8's slot while the game's mode is 0): the shot the clock's counter
// is in, its pose, the projection words, the node the camera stands at, and the cut and the refresh of the light trails a shot's first tick makes. A pure stage over what it reads (`IntroCameraInput`),
// as `stepCameraStage` is, so the lockstep can feed it from the original's memory. The shot's effects record sets the focal length when it asks to and leaves the depth of field's record in the camera (`CameraState::depthOfField`, intro_effects.h). Throws `SimFault`, leaving the camera
// as it was, for a path with no shots and a course with no nodes. A shot with the shake (shot_shake.h) draws two values from the C library's stream, `random`, and moves the smoothed pair `shake`: both are the
// caller's, advanced only by a tick that completes.
#include <cstdint>

#include "core/library_random.h"
#include "sim/camera_constants.h"
#include "sim/camera_state.h"
#include "sim/course_data.h"
#include "sim/intro_camera.h"
#include "sim/intro_path.h"
#include "sim/shot_shake.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

struct IntroCameraInput {
  std::int32_t poseCounter = 0;   // the counter the clock stepped this tick with (`IntroTick::poseCounter`)
  IntroCar car;                   // the car view 0 follows
};

void stepIntroCameraStage(CameraState& camera, const IntroPath& path, const Course& course, const CameraConstants& constants, const IntroCameraInput& in, core::LibraryRandomStream& random,
                          ShakeState& shake);

// The stage over the simulation's records, posed from `poseCounter` (`IntroTick::poseCounter`): the car is `Race::allCars[0]`. Throws `SimFault` for a first view with no car, as `stepCamera` does.
void stepIntroCamera(CameraState& camera, const IntroPath& path, const CameraConstants& constants, const SimState& state, const SimData& data, std::int32_t poseCounter, core::LibraryRandomStream& random,
                     ShakeState& shake);

}  // namespace kamata::sim
