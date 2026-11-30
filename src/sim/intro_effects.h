#pragma once
// The effects record of a flyover shot (docs/behaviour/depth-of-field.md; the game's 0x2429D0, called by 0x242BA0 for the shots of kind 2 and 3 after the keyframes are blended): the focal length
// the shot may set from the distance between the eye and the target (`introFocalLength`), and the depth of field's rectangle, shaped by the shot's switches and the camera's distance (`introDepthOfField`). Pure functions with the
// original's order of operations (plain float: the rules of docs/behaviour/arithmetic.md). The shake (the record's third switch) is shot_shake.h's, applied after these.
#include "core/vec4.h"
#include "sim/camera_constants.h"
#include "sim/camera_state.h"
#include "sim/intro_camera.h"
#include "sim/intro_path.h"

namespace kamata::sim {

// 0x242E00: the distance between two points, the sum of the squares of the x, y and z differences taken in that order, one square root.
inline float introDistance(const core::Vec4& a, const core::Vec4& b) {
  const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
  return core::squareRootInstruction((dx * dx + dy * dy) + dz * dz);
}

// 0x240F30: a length of the rectangle scaled for the focal length and for how far out it starts: `length * s * s`, with `s` the distance over the focal length, each by its constant of the data section.
inline float introDepthScale(float length, float focal, float distance, const CameraConstants& constants) {
  const float ratio = (distance * constants.dofDistanceScale) / (focal * constants.dofFocalScale);
  return (length * ratio) * ratio;
}

// 0x2429D0, the focal length's half: the focal length the record sets from the distance (`distance * k`, held to the minimum first and to the maximum after), or `focal` unchanged when the record does not.
inline float introFocalLength(const ShotEffects& effects, float focal, float distance) {
  if (!effects.autoFocal) return focal;
  float set = distance * effects.focalPerDistance;
  if (set < effects.focalMin) set = effects.focalMin;
  if (effects.focalMax < set) set = effects.focalMax;
  return set;
}

// 0x2429D0, the depth of field's half: the record the shot asks for, with `focal` the focal length after `introFocalLength` and `distance` between the eye and the target: no round trips unless the record's
// switch is on. The rectangle: with the scaled switch the four numbers are scaled by the distance (the lengths by the distance out to their band's start) and the starts moved out by the distance; with the
// add switch alone the starts are moved out by it; with neither the rectangle is as the file has it.
inline DepthOfFieldRecord introDepthOfField(const ShotEffects& effects, float focal, float distance, const CameraConstants& constants) {
  DepthOfFieldRecord out;
  if (!effects.depthOfField) return out;
  float r0 = effects.rect[0], r1 = effects.rect[1], r2 = effects.rect[2], r3 = effects.rect[3];
  if (effects.scaled) {
    r0 = introDepthScale(r0, focal, distance, constants);
    r1 = introDepthScale(r1, focal, distance, constants);
    r2 = introDepthScale(r2, focal, distance + r0, constants);
    r3 = introDepthScale(r3, focal, distance + r1, constants);
    r0 = r0 + distance;
    r1 = r1 + distance;
  } else if (effects.addDistance) {
    r1 = r1 + distance;
    r0 = r0 + distance;
  }
  out.roundTrips = effects.roundTrips;
  out.projectionNear = focal * constants.dofNearRatio;
  out.projectionFar = constants.dofFar;
  out.rect = {r0, r1, r2, r3};
  return out;
}

}  // namespace kamata::sim
