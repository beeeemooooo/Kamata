#pragma once
// 0x202708 (its last part): the turning of a car's body (assumed roles). The torque is the sum over the four wheels of the cross product of
// the wheel's force with its point (the x and z lanes only), plus a steering term from the force the car's change of velocity needs (limited
// to the car's two limits, and the lever arm of the first wheel); it is rounded to thousandths (car_motion.h) and carried to an angular
// acceleration by the car's inverse inertia, which adds to the angular rate times the time step. The rate is held at zero while a halfword
// says so and damped in the first modes. Pure functions of values; where the values live is in src/sim/forces_stage.h (the field map: tests/v1/thunks/car_map.h) and
// docs/behaviour/fields-car.md.
#include <array>
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

struct WheelLever {
  core::Vec4 point, force;
};

// The sum over the wheels of (force x point) in x and z, accumulated wheel by wheel in the original's order; the y and w lanes are zero.
inline core::Vec4 wheelTorque(const std::array<WheelLever, 4>& wheels) {
  core::Vec4 torque{};
  for (const WheelLever& wheel : wheels) {
    torque.x = torque.x + wheel.force.y * wheel.point.z;
    torque.x = torque.x - wheel.force.z * wheel.point.y;
    torque.z = torque.z - wheel.force.y * wheel.point.x;
    torque.z = torque.z + wheel.force.x * wheel.point.y;
  }
  return torque;
}

// The force the car's change of velocity asks for: the position's move over the time step, less the velocity it had, in the car's frame,
// times the mass over the time step; its x is kept only with all four wheels down and is zero otherwise.
inline constexpr std::int32_t kKeepsSideDemandWheels = 4;

struct SteeringDemand {
  core::Vec4 moved;        // the velocity the position moved at
  core::Vec4 localChange;  // the change of velocity (less the velocity before), in the car's frame
  core::Vec4 force;
};

inline SteeringDemand steeringDemand(const core::Vec4& position, const core::Vec4& previousPosition, const core::Vec4& previousVelocity,
                                     const core::Mat4& rotation, float mass, float timeStep, std::int32_t wheelsDown) {
  SteeringDemand out{};
  out.moved = core::scale(core::subtract(position, previousPosition), 1.0f / timeStep);
  out.localChange = core::transform(rotation, core::subtract(out.moved, previousVelocity));  // the change of velocity, in the car's frame
  out.force = core::scale(out.localChange, mass / timeStep);
  if (wheelsDown != kKeepsSideDemandWheels) out.force.x = 0.0f;
  return out;
}

struct SteeringLimits {
  float side, along;  // the car's two limits
};

inline constexpr float kSideLimitFactor = 4.0f, kAlongFactor = 4.0f, kSideShare = 0.25f;
inline constexpr std::int32_t kMirroredKind = 0x11;  // the value of the car's kind word that turns the side force round

struct SteeringForce {
  float side, along;
};

// The steering force from the demand's x and z: the side part (mirrored for one kind, limited to four times the side limit, a quarter of it
// kept) and the part along (four times, limited to the along limit).
inline SteeringForce steeringForce(float forceX, float forceZ, std::int32_t kind, const SteeringLimits& limits) {
  float side = kind == kMirroredKind ? -forceX : forceX;
  float along = forceZ * kAlongFactor;
  if (0.0f <= side) {
    if (limits.side * kSideLimitFactor < side) side = limits.side * kSideLimitFactor;
  } else if (side < (-limits.side) * kSideLimitFactor) {
    side = (-limits.side) * kSideLimitFactor;
  }
  side = side * kSideShare;
  if (limits.along < along) along = limits.along;
  else if (along < -limits.along) along = -limits.along;
  return {side, along};
}

// The steering force's torque about the first wheel's lever arm (its point's y): x loses along times it, z gains side times it.
inline core::Vec4 withSteering(core::Vec4 torque, const SteeringForce& force, float lever) {
  torque.x = torque.x - force.along * lever;
  torque.z = torque.z + force.side * lever;
  return torque;
}

// The angular rate after a step: held at zero (times 0.0, so a negative lane gives -0.0) or damped in x and z with fewer than three wheels down, then advanced by
// the angular acceleration (the torque times the inverse inertia, lane by lane) over the time step.
inline constexpr std::int32_t kDampedBelowWheels = 3;

struct AngularDamping {
  float x, z;
};

struct AngularStep {
  core::Vec4 rate;          // the new rate
  core::Vec4 acceleration;  // the torque times the inverse inertia
};

inline AngularStep angularStep(core::Vec4 rate, const core::Vec4& torque, const core::Vec4& inertia, bool hold, std::int32_t wheelsDown, const AngularDamping& damping,
                               float timeStep) {
  AngularStep out{};
  if (hold) rate = core::scale(rate, 0.0f);
  if (wheelsDown < kDampedBelowWheels) {
    rate.x = rate.x * damping.x;
    rate.z = rate.z * damping.z;
  }
  out.acceleration = core::multiply(torque, inertia);
  out.rate = core::add(rate, core::scale(out.acceleration, timeStep));  // the acceleration times the time step is the step the rate takes
  return out;
}

}  // namespace kamata::sim
