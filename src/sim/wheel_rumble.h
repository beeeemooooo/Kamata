#pragma once
// 0x204018 (its first entry): a car in a race rumbles the player's pad when its wheels are working hard (assumed: the wheel values read are
// the rate of change of each wheel's travel). The front pair's mean and the rear pair's mean are compared and the smaller one, when it is
// under a limit, gives a strength: the mean plus an offset, negated, kept at a cap, times 200 over the cap, cut to a byte. The decisions
// and the strength are here; the pad request is applyPadChannel (pad_vibration_stage.h, 0x20F4C8). The roles are assumed. Pure functions of values; the stage that fills it
// from the car and the pad is stepCarRumble (rumble_stage.h).
#include <cstdint>
#include <optional>

#include "core/convert.h"

namespace kamata::sim {

inline constexpr float kRumbleScale = 200.0f;
inline constexpr std::uint32_t kRumbleByte = 0xFF;

// The rumble is looked at in the two racing modes (the game's mode word is 2 or 3) and while the word the original compares with 5 is under it.
inline bool rumbleActive(std::int32_t mode, std::int32_t gate) { return static_cast<std::uint32_t>(mode - 2) < 2u && gate < 5; }

// The mean of two wheels' values, summed from zero in this order.
inline float pairMean(float first, float second) { return ((0.0f + first) + second) * 0.5f; }

// The smaller of the two means (the rear one when they are equal).
inline float smallerMean(float front, float rear) { return front < rear ? front : rear; }

struct RumbleLimits {
  float engage;  // the smaller mean must be under this
  float offset;
  float cap;
};

// The strength, when the smaller mean is under the engage limit.
inline std::optional<std::uint32_t> rumbleStrength(float smaller, const RumbleLimits& limits) {
  if (!(smaller < limits.engage)) return std::nullopt;
  float lowered = -(smaller + limits.offset);
  if (limits.cap < lowered) lowered = limits.cap;
  return core::truncateToUint32((lowered * kRumbleScale) / limits.cap) & kRumbleByte;
}

// The pad request is made when the strength is over the byte the player's record holds.
inline bool rumbleRaises(std::uint32_t recordByte, std::uint32_t strength) { return recordByte < strength; }

}  // namespace kamata::sim
