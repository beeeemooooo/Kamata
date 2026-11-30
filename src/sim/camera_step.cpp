#include "sim/camera_step.h"

#include <cstddef>

#include "sim/cars_by_ref.h"
#include "sim/race.h"
#include "sim/sim_fault.h"
#include "sim/race_mode_rules.h"

namespace kamata::sim {

namespace {

// The pool index of the car view 0 follows.
std::size_t followedCar(const Race& race, std::int32_t view) {
  if (view < 0 || view > 1) throw SimFault("camera: a view other than 0 and 1");
  return poolIndexChecked(race.allCars[static_cast<std::size_t>(view)], view == 0 ? "camera: the race's first view follows no car of the pool" : "camera: the race's second view follows no car of the pool");
}

}  // namespace

RaceCameraGround raceCameraGroundOf(const SimData& data) {
  return {.course = &data.course, .search = data.constants.search, .quadScale = data.constants.frameQuadScale, .atanTable = &data.atanTable};
}

CameraInput cameraInputOf(const SimState& state, const SimData& data, const CameraPad& pad, std::int32_t view) {
  const Race& race = state.race;
  const std::size_t index = followedCar(race, view);
  const Car& car = state.cars[index];
  const CarBody& body = data.carBodies[index];
  CameraInput in;
  in.view = view;
  in.gameMode = race.gameMode;
  in.raceMode = raceModeOf(race);
  in.playerCount = race.playerCount;
  in.silent = race.silence != 0;
  in.positionScale = data.constants.positionScale;
  in.car = {.bodyPosition = car.bodyPosition, .carPosition = car.carPosition, .angles = car.angles, .velocity = car.velocity, .footprintFront = body.footprint[0].z, .footprintRear = body.footprint[2].z, .node = car.node, .lateral = car.lateral};
  in.pad = pad;
  in.padsHeld = race.padsHeld;
  in.pausedTicks = race.pausedTicks;
  return in;
}

void stepCamera(CameraState& camera, const CameraConstants& constants, const SimState& state, const SimData& data, const CameraPad& pad, std::int32_t view, RaceCameraModeState& modes, ViewButtonRule rule) {
  // The chase camera's ground test is over the course; the frame record's old words are the ones a cleared work record has (`RaceCameraUntracedWords`, zero).
  const RaceCameraModeContext context{.state = modes, .ground = raceCameraGroundOf(data), .untraced = {}};
  stepCameraStage(camera, cameraInputOf(state, data, pad, view), constants, context, rule);
}

void stepMirrorCamera(CameraState& mirror, const CameraState& first, const CameraConstants& constants, const SimState& state, const SimData& data) {
  const CameraInput in = cameraInputOf(state, data, CameraPad{}, 0);
  mirror = first;   // the first view's flags and planes; the look back is not read
  beginCameraView(mirror, constants);
  mirror.mode = kMirrorCamera;
  mirror.hasOwnNode = false;
  mirror.focal = constants.modes.mirrorFocal;
  endCameraView(mirror, mirrorPose(in.car.bodyPosition, in.car.angles, in.positionScale, constants.modes));
  mirror.worldToView = worldToView(mirror.angles, mirror.eye);
}

void storeListenerSpot(SimState& state, std::int32_t view) {
  const std::size_t car = followedCar(state.race, view);   // (checks the view before it indexes the second records)
  storeListenerWords(state.playerSeconds[static_cast<std::size_t>(view)], static_cast<std::uint16_t>(state.cars[car].node));
}

}  // namespace kamata::sim
