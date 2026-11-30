#pragma once
// 0x2086A0: a car's four wheels meet the ground, once a tick, after the wheels have been placed on the course (0x208308 for each). On a
// rough surface a wheel that touches the ground loses a random part of its height (draws of the game's random fraction); each wheel gets a
// push from the car's numbers and the wheel's own (one value, and the same scaled by the time step, for the spring code, 0x2084D0); the
// points of the four wheels, with the heights turned over, give the ground's normal (the cross product of the two diagonals, normalised),
// which the car's frame turns and normalises again, and the slope of that. Ported from the instruction order; the roles are assumed.
// Where the values live is in tests/v1/thunks/thunk_2086a0.cpp and docs/behaviour/fields-car.md. `table` is the callable
// `float(std::int32_t)` that reads the game's arctangent table.
#include <array>
#include <cstdint>

#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/car_frame.h"
#include "sim/random.h"
#include "sim/wheel.h"

namespace kamata::sim {

// Wheels roughen only when the car is at least this fast (the float at gp - 0x7B90 in the original).
inline bool wheelsRoughen(float speed, float minimumSpeed) { return minimumSpeed <= speed; }

// The kinds (the wheel record's word) that roughen a wheel, and the surface word at which the third kind is left alone (assumed roles; debt
// register).
inline constexpr std::int32_t kRoughOnce = 1, kRoughTwice = 2, kRoughOnly = 3;
inline constexpr std::int32_t kSmoothSurface = 6;

struct WheelRoughness {
  float chance;      // the first draw must be under this (kinds 1 and 2)
  float lossScale;   // the second draw times this is lost (kinds 1 and 2); for the kind 3 the first draw must be under it
  float lossRare;    // the second draw times this is lost (kind 3)
};

struct WheelRoughnessInputs {
  bool touching;
  std::int32_t kind;
  std::int32_t surface;
  float height;
  RandomStream random;
  WheelRoughness roughness;
};

struct RoughWheel {
  RandomStream random;
  float height;
  bool lowered;               // the height is the new one
};

inline RoughWheel roughenWheel(const WheelRoughnessInputs& in) {
  RoughWheel out{in.random, in.height, false};
  if (!in.touching) return out;
  RandomStream& random = out.random;
  if (in.kind == kRoughOnce || in.kind == kRoughTwice) {
    if (!(random.fraction() < in.roughness.chance)) return out;
    float lost = random.fraction() * in.roughness.lossScale;
    if (in.kind == kRoughTwice) lost = lost + lost;
    out.height = in.height - lost;
    out.lowered = true;
  } else if (in.kind == kRoughOnly && in.surface != kSmoothSurface) {
    if (!(random.fraction() < in.roughness.lossScale)) return out;
    out.height = in.height - random.fraction() * in.roughness.lossRare;
    out.lowered = true;
  }
  return out;
}

struct WheelPush {
  float push;
  float scaled;   // times the time step
};

// The push on a wheel: the car's base number, plus a gain times the wheel's first number, plus another gain times minus its second.
inline WheelPush wheelPush(float base, float gainFirst, float mountZ, float gainSecond, float mountX, float timeStep) {
  const float push = (base + gainFirst * mountZ) + gainSecond * -mountX;
  return {push, push * timeStep};
}

// What the wheel keeps after the spring code has run: two of the wheel's numbers and one of the car's added, times another of the car's.
inline float wheelRideValue(float wheelFirst, float wheelSecond, float carBias, float carScale) { return ((wheelFirst + wheelSecond) + carBias) * carScale; }

struct GroundFrame {
  core::Vec4 normal;       // the cross product of the diagonals, normalised
  core::Vec4 carNormal;    // the normal through the frame, normalised
  Slope slope;             // of the car's normal: its height is the first number, then the two horizontal ones
};

// `mounts` and `heights` are the car's for the four wheels; the mount's y is replaced by minus the height.
template <class Table>
GroundFrame groundFrame(const std::array<core::Vec4, kWheelCount>& mounts, const std::array<float, kWheelCount>& heights, float angleAboutZ,
                        float angleAboutX, Table table) {
  GroundFrame out{};
  std::array<core::Vec4, kWheelCount> points{};  // the wheels' mounts with the heights turned over
  for (std::size_t wheel = 0; wheel < points.size(); ++wheel) {
    points[wheel] = mounts[wheel];
    points[wheel].y = -heights[wheel];
  }
  const core::Vec4 along = core::subtract(points[3], points[0]);   // the two diagonals
  const core::Vec4 across = core::subtract(points[2], points[1]);
  out.normal = core::normalize(core::crossProduct(across, along));
  const core::Mat4 frame = core::xzFrames(angleAboutX, angleAboutZ).from;  // about z by the car's first angle and then about x by its second
  out.carNormal = core::normalize(core::transform(frame, out.normal));
  out.slope = slopeOf(out.carNormal.x, out.carNormal.y, out.carNormal.z, table);
  return out;
}

}  // namespace kamata::sim
