#include "sim/intro_camera_step.h"

#include <cstddef>

#include "sim/camera_stage.h"
#include "sim/shot_pose.h"
#include "sim/cars_by_ref.h"

namespace kamata::sim {

void stepIntroCameraStage(CameraState& camera, const IntroPath& path, const Course& course, const CameraConstants& constants, const IntroCameraInput& in, core::LibraryRandomStream& random,
                          ShakeState& shake) {
  if (course.count() <= 0) throw SimFault("flyover camera: a course with no nodes");
  const std::size_t index = introShotAt(path, in.poseCounter);
  const IntroEntry& entry = path.shots[index];
  const PathShot& shot = entry.shot;
  const float t = introShotParameter(entry, in.poseCounter);
  // The shake works on copies of the stream and the pair, committed with the camera below: the stage leaves everything as it was when it throws.
  core::LibraryRandomStream drawn = random;
  ShakeState smoothed = shake;
  const ShotShake shaking{drawn, smoothed, camera.worldToView};   // (the matrix of the tick before: this tick's pose is made after the shake)
  const ShotPose posed = poseOfShot(shot, t, in.car, course, constants, &shaking);
  const IntroPose& pose = posed.pose;
  // The node the camera stands at: searched from the shot's hint, held to the course, from the eye in world units (0x241158 after the pose).
  const std::int32_t node = courseCameraNode(course, constants, core::scale(pose.eye, kEyeToCourseUnits), introNodeHint(shot, course.count()));

  CameraState next = camera;
  const bool first = !next.posed;
  if (first || t <= 0.0f) ++next.cut;   // a shot's first tick, and the flyover's first pose, are jumps of the picture
  if (t <= 0.0f) ++next.lampRefresh;    // and the light trails' rings are refreshed at a shot's first tick (0x229020, as at a cut of the race camera)
  storeShotPose(next, pose);
  storeFlyoverListener(next.listener, next);
  next.farDistance = constants.farDistance;   // assumed: the original does not write it here; its value in the flyover (65,535) is the race camera's constant (observed, fs-race-stock)
  next.posed = true;
  next.hasOwnNode = true;
  next.ownNode = node;
  next.depthOfField = posed.depthOfField;
  camera = next;
  random = drawn;
  shake = smoothed;
}

void stepIntroCamera(CameraState& camera, const IntroPath& path, const CameraConstants& constants, const SimState& state, const SimData& data, std::int32_t poseCounter, core::LibraryRandomStream& random,
                     ShakeState& shake) {
  const Car& car = state.cars[poolIndexChecked(state.race.allCars[0], "flyover camera: the race's first view follows no car of the pool")];
  IntroCameraInput in;
  in.poseCounter = poseCounter;
  in.car = {car.bodyPosition, car.carMatrix, static_cast<std::int32_t>(car.node), car.carFraction};
  stepIntroCameraStage(camera, path, data.course, constants, in, random, shake);
}

}  // namespace kamata::sim
