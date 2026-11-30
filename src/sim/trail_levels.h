#pragma once
// The pure arithmetic of the trail bank's draw `0x229290` (docs/behaviour/render-trails.md 1.3 and 1.4): the three lamp levels of an entry and the pull of the depth bias. Every operation is in the
// original's order, plain float.
#include <array>
#include <cstdint>

#include "sim/player_status_record.h"
#include "sim/view_projection.h"

namespace kamata::sim {

inline constexpr std::uint8_t kTrailLevelMax = 127;

// A level as the original stores it: below zero is 0, above 127 is 127, otherwise cut towards zero (`0x2D2C40`). Not a number gives 127 (the original's comparison order; the conversion of one is unverified).
inline std::uint8_t trailLevelByte(float value) {
  if (value < 0.0f) return 0;
  if (!(value <= 127.0f)) return kTrailLevelMax;
  return static_cast<std::uint8_t>(static_cast<std::int32_t>(value));
}

// The levels (front lamps, tail lamps, centre lamp) for a car at the view depth `depth` (over the focal length, below 1) with the status record's levels. `facing` is the z of (0, 0, -1, 1) through the car's
// draw matrix times the camera's with its translation row zeroed: positive when the car's front is turned to the camera.
inline std::array<std::uint8_t, 3> trailLevelsOf(const PlayerStatus& status, float facing, float depth) {
  const float first = static_cast<float>(status.slotFirst);
  const float rest = 1.0f - depth;
  const float front = ((first * 0.5f) * facing) * rest;
  const float k = (((-facing) * rest) * first) / 255.0f;
  const float tail = static_cast<float>(static_cast<std::int32_t>(static_cast<std::uint32_t>(status.slotThird) << 1)) * k;
  const float centre = static_cast<float>(status.slotFourth / 2) * k;
  return {trailLevelByte(front), trailLevelByte(tail), trailLevelByte(centre)};
}

// The factor that puts a ring matrix's point where the original's +12000 on the matrix's depth translation does: the depth the projection (`viewToScreen`) gives a point is `lower / span + U / z`, `U` the
// matrix's `upper / span`, and 12000 on the translation adds `12000 focal / z` to it, which is the depth of the point at `z U / (U + 12000 focal)` on the same eye ray.
inline float trailPull(const Projection& projection, float depthBias) {
  const float upper = (projection.farDistance * projection.nearDistance) * (-projection.depthMin + projection.depthMax);
  const float span = -projection.nearDistance + projection.farDistance;
  const float u = upper / span;
  return u / (u + depthBias * projection.focal);
}

}  // namespace kamata::sim
