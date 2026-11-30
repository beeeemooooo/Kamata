#include "sim/silent_listener.h"

#include <cstddef>

#include "core/vec4.h"
#include "sim/camera_stage.h"
#include "sim/cars_by_ref.h"
#include "sim/demo_camera_step.h"
#include "sim/intro_camera.h"

namespace kamata::sim {

namespace {

const Car& firstPlaceCar(const SimState& state) {
  return state.cars[poolIndexChecked(state.race.allCars[0], "silent listener: the race's first place names no car of the pool")];
}

}  // namespace

void storeSilentListenerSpot(SimState& state, const DemoCameraState& demo) {
  const std::uint16_t node = demoShotShows(demo) ? static_cast<std::uint16_t>(demo.node) : static_cast<std::uint16_t>(firstPlaceCar(state).node);
  storeListenerWords(state.playerSeconds[0], node);
}

ListenerPose shotListenerPose(const CameraState& camera) {
  ListenerPose listener;
  listener.position = core::scale(camera.eye, kEyeToCourseUnits);   // the eye times 1/16 (the literal 0x3D800000: not the flyover's position scale)
  listener.velocity = {0.0f, 0.0f, 0.0f, 0.0f};                     // all four lanes zero (the flyover's has 1 in w)
  listener.direction = core::scale(camera.angles, -1.0f);
  return listener;
}

ListenerPose carListenerPose(const CameraState& camera, const core::Vec4& carPosition, const core::Vec4& carVelocity) {
  ListenerPose listener;
  listener.position = carPosition;
  listener.velocity = carVelocity;
  listener.direction = core::scale(camera.angles, -1.0f);
  return listener;
}

void storeSilentListenerPose(ListenerPose& listener, const SimState& state, const CameraState& camera, const DemoCameraState& demo) {
  if (demoShotShows(demo)) {
    listener = shotListenerPose(camera);
    return;
  }
  const Car& car = firstPlaceCar(state);
  listener = carListenerPose(camera, car.carPosition, car.velocity);   // +0x10, +0xD0
}

void lendNotices(SimState& state, const DemoCameraState& demo) {
  SoundListener& heard = state.sound.listeners[0];
  heard.flag = demo.cutNotice;
  heard.jingle = demo.shotNotice;
}

void takeNoticesBack(DemoCameraState& demo, const SimState& state) {
  const SoundListener& heard = state.sound.listeners[0];
  demo.cutNotice = heard.flag;
  demo.shotNotice = heard.jingle;
}

}  // namespace kamata::sim
