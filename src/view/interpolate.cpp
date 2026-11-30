#include "view/interpolate.h"

#include <bit>
#include <cassert>
#include <cstddef>
#include <string>

#include "view/detail/quaternion.h"
#include "view/view_hash.h"

namespace kamata::view {

namespace {

float lerp(float a, float b, float t) { return a + (b - a) * t; }

core::Vec4 lerpPoint(const core::Vec4& a, const core::Vec4& b, float t) {
  return {lerp(a.x, b.x, t), lerp(a.y, b.y, t), lerp(a.z, b.z, t), b.w};
}

bool sameRotation(const core::Mat4& a, const core::Mat4& b) {
  for (int row = 0; row < 3; ++row) {
    if (std::bit_cast<std::uint32_t>(a.row[row].x) != std::bit_cast<std::uint32_t>(b.row[row].x) ||
        std::bit_cast<std::uint32_t>(a.row[row].y) != std::bit_cast<std::uint32_t>(b.row[row].y) ||
        std::bit_cast<std::uint32_t>(a.row[row].z) != std::bit_cast<std::uint32_t>(b.row[row].z)) {
      return false;
    }
  }
  return true;
}

// The pose between two: the rotation by quaternion, the translation row by a straight blend, the other lanes the current ones.
core::Mat4 blendPose(const core::Mat4& previous, const core::Mat4& current, float t) {
  core::Mat4 pose = current;
  if (!sameRotation(previous, current)) {
    setRotation(pose, blend(quaternionOfRotation(previous), quaternionOfRotation(current), t));
  }
  pose.row[3] = lerpPoint(previous.row[3], current.row[3], t);
  return pose;
}

CameraFacts blendCamera(const CameraFacts& previous, const CameraFacts& current, float t) {
  CameraFacts camera = current;
  camera.pose = blendPose(previous.pose, current.pose, t);
  camera.verticalFieldOfView = lerp(previous.verticalFieldOfView, current.verticalFieldOfView, t);
  camera.horizontalFieldOfView = lerp(previous.horizontalFieldOfView, current.horizontalFieldOfView, t);
  camera.nearDistance = lerp(previous.nearDistance, current.nearDistance, t);
  camera.farDistance = lerp(previous.farDistance, current.farDistance, t);
  return camera;
}

WheelFacts blendWheel(const WheelFacts& previous, const WheelFacts& current, float t) {
  WheelFacts wheel = current;
  wheel.anchor = lerpPoint(previous.anchor, current.anchor, t);
  wheel.yaw = lerp(previous.yaw, current.yaw, t);
  wheel.camber = lerp(previous.camber, current.camber, t);
  wheel.spin = current.spin - (1.0f - t) * current.spinStep;
  return wheel;
}

// The shadow's frame moves with the suspensions, as the wheels' anchors do: blended with them (a few degrees at most, so the angles blend as numbers). A frame on one side only is the newer tick's.
ShadowFacts blendShadow(const ShadowFacts& previous, const ShadowFacts& current, float t) {
  if (!previous.present || !current.present) return current;
  return {true, lerp(previous.roll, current.roll, t), lerp(previous.pitch, current.pitch, t), lerp(previous.drop, current.drop, t), lerp(previous.endDrop, current.endDrop, t)};
}

// The reflection facts and the table colours are the newer tick's (the offsets are integers that wrap and the angle would need the shortest way round: nothing of them is blended; the pose is, so the
// environment matrix the renderer makes from it stays smooth).
CarFacts blendCar(const CarFacts& previous, const CarFacts& current, float t) {
  CarFacts car = current;
  car.pose = blendPose(previous.pose, current.pose, t);
  for (std::size_t i = 0; i < car.wheels.size(); ++i) car.wheels[i] = blendWheel(previous.wheels[i], current.wheels[i], t);
  car.shadow = blendShadow(previous.shadow, current.shadow, t);
  return car;
}

// Present: a car some picture draws (the game's set, or one only the 4:3 window's sides hid: D77); the interpolation knows no picture, so the renderer's own test (`carDrawn`) chooses among them.
bool presentIn(const ViewFacts& facts, int index) { return index < facts.carCount && carMayBeDrawn(facts.cars[static_cast<std::size_t>(index)]); }

}  // namespace

bool sceneCut(const ViewFacts& previous, const ViewFacts& current) { return previous.sceneCut != current.sceneCut; }

bool cameraCut(const ViewFacts& previous, const ViewFacts& current) { return previous.camera.cut != current.camera.cut; }

const SceneryObjectFacts* sameSceneryObject(const SceneryFacts& previous, const SceneryObjectFacts& object) {
  for (std::size_t i = 0; i < previous.count; ++i) {
    const SceneryObjectFacts& candidate = previous.objects[i];
    if (candidate.slot == object.slot && candidate.generation == object.generation) return &candidate;
  }
  return nullptr;
}

bool carCut(const ViewFacts& previous, const ViewFacts& current, int index) {
  assert(index >= 0 && index < kMaxCars);
  if (presentIn(previous, index) != presentIn(current, index)) return true;
  return previous.cars[static_cast<std::size_t>(index)].cut != current.cars[static_cast<std::size_t>(index)].cut;
}

ViewFacts interpolate(const ViewFacts& previous, const ViewFacts& current, float alpha) {
  assert(alpha >= 0.0f && alpha <= 1.0f);
  assert(withinCapacity(previous) && withinCapacity(current));
  if (!(alpha > 0.0f)) return previous;   // written so that a NaN is not blended
  if (alpha >= 1.0f || sceneCut(previous, current)) return current;
  ViewFacts facts = current;
  if (!cameraCut(previous, current)) facts.camera = blendCamera(previous.camera, current.camera, alpha);
  for (int i = 0; i < current.carCount; ++i) {
    if (!carCut(previous, current, i)) {
      const std::size_t at = static_cast<std::size_t>(i);
      facts.cars[at] = blendCar(previous.cars[at], current.cars[at], alpha);
    }
  }
  for (std::size_t i = 0; i < current.scenery.count; ++i) {
    const SceneryObjectFacts* before = sameSceneryObject(previous.scenery, current.scenery.objects[i]);
    if (before == nullptr || before->partCount != current.scenery.objects[i].partCount) continue;
    for (std::size_t part = 0; part < current.scenery.objects[i].partCount; ++part) facts.scenery.objects[i].parts[part] = blendPose(before->parts[part], current.scenery.objects[i].parts[part], alpha);
  }
  // The night beacon turns three degrees a field about y: its bone's matrix is blended as a pose is (the angle's shorter way round, so the wrap at half a turn is no jump). Only when both ticks show it:
  // a beacon that came on or went off is the newer tick's (its matrix before it first turned is zero).
  if (previous.scenery.beacon.lit && current.scenery.beacon.lit) facts.scenery.beacon.world = blendPose(previous.scenery.beacon.world, current.scenery.beacon.world, alpha);
  return facts;
}

core::Status interpolate(const FrameFacts& previous, const FrameFacts& current, float alpha, FrameFacts& out) {
  assert(alpha >= 0.0f && alpha <= 1.0f);
  assert(&out != &previous && &out != &current);
  if (!withinCapacity(previous) || !withinCapacity(current)) return core::failed("interpolate: a frame's facts are over their capacity");
  if (!sameScene(previous) || !sameScene(current)) return core::failed(std::string("interpolate: the ") + (sameScene(previous) ? "current" : "previous") + " frame's views do not hold one scene");
  if (!(alpha > 0.0f)) {   // written so that a NaN is not blended
    out = previous;
    return core::done();
  }
  // A change in the number of views (the two-player race's second view comes on) is a cut of the whole frame: the views of the two ticks are not the same views.
  if (alpha >= 1.0f || previous.viewCount != current.viewCount) {
    out = current;
    return core::done();
  }
  out = current;
  for (int i = 0; i < current.viewCount; ++i) {
    const std::size_t at = static_cast<std::size_t>(i);
    out.views[at] = interpolate(previous.views[at], current.views[at], alpha);
  }
  return core::done();
}

}  // namespace kamata::view
