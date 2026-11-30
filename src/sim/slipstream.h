#pragma once
// 0x202708 (its first part): the pull a car gets from the cars near it and from the other player (assumed roles: slipstream, and a catch-up
// boost for the player who is behind). Each of the two cars the car has listed gives a term: how far away and how fast the other is, and
// how much the other's heading differs from the bearing to it; the largest term is the car's slipstream. A player behind the other (the
// nodes the two have reached say so, on the same lap) takes a boost from the distance instead. The roles are assumed. Pure functions of
// values; where the values live is in src/sim/forces_stage.h (the field map: tests/v1/thunks/car_map.h) and docs/behaviour/fields-car.md. `table` is the callable
// `float(std::int32_t)` that reads the game's arctangent table.
#include <algorithm>
#include <cstdint>
#include <optional>

#include "core/angle.h"
#include "core/atan_table.h"
#include "core/vec4.h"

namespace kamata::sim {

inline constexpr float kSlipstreamTopSpeed = 83.0f;  // an immediate of the instructions: the other car's speed counts up to this
inline constexpr std::int32_t kCatchUpFurthest = 3000;  // the gap between the players counts up to this

struct SlipstreamConstants {
  float turnOffset;  // added to the bearing before it is brought into range
  float turnFull;    // a full turn
  float lowEnd;      // the bearing is brought back above this
  float headingReach;  // the heading difference beyond which a car gives nothing
};

// The term one other car gives: the share of the distance, the weight of the heading and the scaled speed multiplied (the original also leaves the
// pieces in its work record, where nothing reads them: behaviour/scratch-census.md). `away` is this car's position less the other's. The bearing
// is the arctangent of its z over its x, moved by the offset and brought into range by one turn.
template <class Table>
float slipstreamTerm(const core::Vec4& away, float otherSpeed, float otherHeading, const SlipstreamConstants& k, float strength, Table table) {
  const float shifted = core::atan2FromTable(away.z, away.x, table) + k.turnOffset;
  float bearing = shifted;
  if (k.turnOffset < shifted) bearing = shifted - k.turnFull;
  else if (shifted < k.lowEnd) bearing = shifted + k.turnFull;
  const float distance = core::horizontalLength(away.x, away.z);
  const float nearest = otherSpeed < distance ? otherSpeed : distance;
  const float ratio = nearest / otherSpeed;
  const float distanceShare = 1.0f - ratio * ratio;
  const float difference = core::angleDifference(bearing, otherHeading);
  const float size = difference < 0.0f ? -difference : difference;
  float headingWeight = 0.0f;
  if (size < k.headingReach) {
    const float scaled = difference / k.headingReach;
    headingWeight = 1.0f - scaled * scaled;
  }
  const float capped = kSlipstreamTopSpeed < otherSpeed ? kSlipstreamTopSpeed : otherSpeed;
  const float scaledSpeed = (capped / kSlipstreamTopSpeed) * strength;
  return (scaledSpeed * distanceShare) * headingWeight;
}

// The gap in the players' track keys (the first player's less the second's; the original's word is the keys' difference) as a distance behind: player 0 is behind when the gap is negative,
// player 1 when it is positive; nobody else.
inline std::optional<std::int32_t> playerGapBehind(std::int32_t player, std::int32_t keyGap) {
  if (player == 0 && keyGap < 0) return static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(keyGap));
  if (player == 1 && keyGap > 0) return keyGap;
  return std::nullopt;
}

struct CatchUpConstants {
  float scale, divisor;
};

// The boost for a player behind: the gap (kept to a furthest) times a scale over a divisor, when the car's lap words agree with each other
// and with the course's direction word (hub +0x10: 0 forwards, 1 reverse; the game's own comparison).
inline std::optional<float> catchUpBoost(std::int32_t gap, std::int16_t lapHalfword, std::int32_t lapWord, std::int32_t reverseWord, const CatchUpConstants& k) {
  if (lapHalfword != lapWord || lapHalfword != reverseWord) return std::nullopt;
  const std::int32_t kept = std::min(gap, kCatchUpFurthest);
  return (static_cast<float>(kept) * k.scale) / k.divisor;
}

}  // namespace kamata::sim
