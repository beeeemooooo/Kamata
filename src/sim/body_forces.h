#pragma once
// 0x202708 (its first and middle parts): the acceleration of a car's body is gathered from the pull the car has, the four wheels' kept
// forces over its mass, a direction vector and a side force, and the velocity is carried across the car's frames (and turned by a steer angle).
// Then the drag and the rolling resistance (car_resistance.h) join it, and the velocity advances by it over the time step. The roles are
// assumed. Pure functions of values; where the values live is in src/sim/forces_stage.h (the field map: tests/v1/thunks/car_map.h) and docs/behaviour/fields-car.md.
#include <array>
#include <cstdint>
#include <optional>

#include "core/rotation.h"
#include "core/vec4.h"

namespace kamata::sim {

// The four frames of the car that the velocity goes through: into the car's own, across (twice), and back out with the position.
struct AcrossFrames {
  core::Mat4 rotation, acrossFirst, acrossSecond, positioned;
};


struct VelocityAcross {
  core::Vec4 local;   // the velocity in the car's frame
  core::Vec4 across;  // and through the first frame across
  // With a steer angle that is not zero the velocity is turned about y by minus it (a matrix the original also leaves in its work record, where nothing
  // reads it) between the two frames across, and replaces the car's.
  std::optional<core::Vec4> turned;
};

inline VelocityAcross velocityAcross(const core::Vec4& velocity, float steerAngle, const AcrossFrames& frames) {
  VelocityAcross out{};
  out.local = core::transform(frames.rotation, velocity);
  out.across = core::transform(frames.acrossFirst, out.local);
  if (steerAngle == 0.0f) return out;
  out.turned = core::transform(frames.positioned, core::transform(frames.acrossSecond, core::transform(core::turnedAboutY(-steerAngle), out.across)));
  return out;
}

struct GatherInputs {
  core::Vec4 pull;                               // scaled by 0.25 over the mass and by the number of wheels down
  float mass;
  std::int32_t wheelsDown;                       // the car's count of wheels down (the word at +0xC44, the second of its two counts)
  bool withoutPull;
  std::array<core::Vec4, 4> wheelForces;         // each wheel's kept force
  core::Vec4 direction, sideForce;               // the direction vector (its x is left out when a wheel is down) and the side force
  core::Mat4 acrossSecond;                       // the side force goes through it
};

inline constexpr float kPullShare = 0.25f;

inline core::Vec4 gatheredAcceleration(const GatherInputs& in) {
  core::Vec4 gathered{0.0f, 0.0f, 0.0f, 1.0f};
  if (!in.withoutPull) gathered = core::scale(core::scale(in.pull, kPullShare / in.mass), static_cast<float>(in.wheelsDown));
  core::Vec4 sum{};
  for (const core::Vec4& force : in.wheelForces) sum = core::add(sum, force);
  gathered = core::add(gathered, core::scale(sum, 1.0f / in.mass));
  core::Vec4 direction = in.direction;
  if (in.wheelsDown != 0) direction.x = 0.0f;
  gathered = core::add(gathered, direction);
  if (in.wheelsDown != 0) gathered = core::add(gathered, core::scale(core::transform(in.acrossSecond, in.sideForce), 1.0f / in.mass));
  return gathered;
}

// The velocity after the acceleration over the time step, and in the car's frame.
struct Integrated {
  core::Vec4 velocity, local;
};

inline Integrated integratedVelocity(const core::Vec4& velocity, const core::Vec4& acceleration, float timeStep, const core::Mat4& rotation) {
  Integrated out{core::add(velocity, core::scale(acceleration, timeStep)), {}};
  out.local = core::transform(rotation, out.velocity);
  return out;
}

}  // namespace kamata::sim
