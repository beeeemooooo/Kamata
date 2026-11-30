#pragma once
// 0x202708 (its middle part): what slows a car (assumed roles). The drag is a constant less the slipstream, times a second constant, the
// speed twice and a third constant; it acts against the direction the car was last going (its local velocity, normalised). In a mode with
// the ground in play (a wheel is down) the rolling resistance follows: a base times the speed (up to one), a term for each
// wheel on a surface of a kind (above ten in speed), one more in the later game modes, and the whole scaled by a number that depends on the
// forward speed (the z of the car's local velocity: assumed). Pure functions of values; where the values live is in
// src/sim/forces_stage.h (the field map: tests/v1/thunks/car_map.h) and docs/behaviour/fields-car.md.
#include <array>
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

struct DragConstants {
  float whole, scale, perSpeed;  // (whole - slipstream) times scale, times the speed twice, times perSpeed
};

inline float dragForce(float slipstream, float speed, const DragConstants& k) { return ((((k.whole - slipstream) * k.scale) * speed) * speed) * k.perSpeed; }

// The deceleration of the drag along the (unit) direction: minus the force over the mass.
inline core::Vec4 dragDeceleration(const core::Vec4& direction, float force, float mass) { return core::scale(direction, -(force / mass)); }

inline constexpr float kRollingFastSpeed = 10.0f;      // the wheels' terms count above this speed
inline constexpr std::int32_t kLaterModes = 5;         // from this game mode on the world's count adds one more term
inline constexpr float kCountPerUnit = 120.0f;
inline constexpr float kPastReverse = -5.0f, kReverseScale = 50.0f;  // a forward speed below this scales the force by 50
inline constexpr float kNearOffset = 2.0f, kNearScale = 10.0f;       // and between it and zero by (its minus plus 2) times 10

struct RollingConstants {
  float base, perKind, perCount;
};

// The rolling resistance force. `kinds` are the surface kinds of the four wheels that are in contact (zero for one that is not); `kindTable(kind - 1)` the
// per-kind number. The speed kept to one, which the original also leaves in its work record, is a local (behaviour/scratch-census.md).
template <class KindTable>
float rollingResistance(float speed, const std::array<std::int32_t, 4>& kinds, KindTable kindTable, std::int32_t gameMode, std::int32_t count,
                        float forwardSpeed, const RollingConstants& k) {
  const float size = speed < 0.0f ? -speed : speed;
  const float speedShare = 1.0f < size ? 1.0f : size;
  float force = speedShare * k.base;
  if (kRollingFastSpeed < speed) {
    for (const std::int32_t kind : kinds)
      if (0 < kind) force = force + (kindTable(kind - 1) * k.perKind) * speedShare;
  }
  if (!(gameMode < kLaterModes)) force = force + (static_cast<float>(count) / kCountPerUnit) * k.perCount;
  if (0.0f < forwardSpeed) force = -force;
  else if (forwardSpeed < kPastReverse) force = force * kReverseScale;
  else force = force * (((-forwardSpeed) + kNearOffset) * kNearScale);
  return force;
}

}  // namespace kamata::sim
