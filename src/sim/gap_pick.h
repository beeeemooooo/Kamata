#pragma once
// 0x205348 (its first function; the rest of the generated function, from 0x205520, has no caller and is not ported): where a
// computer-driven car should aim across the track when it must pass cars: the largest gap between the bounds and the lateral
// positions of the cars in the way, aimed at its middle, if that is far enough from the lane centre. The roles are assumed from the
// arithmetic; the names say what each value does in it. A pure function of values; where the values live is in
// tests/v1/thunks/thunk_205348.cpp and docs/behaviour/fields-car.md.
#include <array>
#include <cstddef>
#include <span>

#include "sim/lane.h"

namespace kamata::sim {

struct GapPick {
  bool found;
  float aim;  // as a fraction of the room on its side of the node (lane.h nodeFraction)
};

// The car keeps two lateral positions of the cars in the way (offsets in fields-car.md), and the arrays here are sized for them;
// more is outside the precondition and gives no aim.
inline constexpr std::size_t kMaxCarsInWay = 2;

namespace gap_pick_detail {
constexpr float kSingleCarReach = 2.5f;  // with one car in the way: it must be this close to the lane centre to matter
constexpr float kMinimumShift = 2.0f;    // the aim must be at least this far from the lane centre
}  // namespace gap_pick_detail

// `cars` are the lateral positions of the cars in the way (one to kMaxCarsInWay), `lower` and `upper` the bounds.
inline GapPick pickGap(std::span<const float> cars, float lower, float upper, float laneCenter, float nodeLeft, float nodeRight) {
  using namespace gap_pick_detail;
  if (cars.empty() || cars.size() > kMaxCarsInWay) return {false, 0.0f};
  if (cars.size() == 1) {
    float apart = cars[0] - laneCenter;
    if (apart < 0.0f) apart = -apart;
    if (kSingleCarReach < apart) return {false, 0.0f};
  }
  std::array<float, kMaxCarsInWay + 2> edges{};
  edges[0] = lower;
  for (std::size_t i = 0; i < cars.size(); ++i) edges[i + 1] = cars[i];
  edges[cars.size() + 1] = upper;
  float widest = 0.0f;
  std::size_t widestAt = 0;
  for (std::size_t k = 0; k < cars.size() + 1; ++k) {
    float gap = edges[k] - edges[k + 1];
    if (gap < 0.0f) gap = -gap;
    if (widest < gap) {
      widest = gap;
      widestAt = k;
    }
  }
  const float aim = widest * 0.5f + edges[widestAt];
  const float shift = aim - laneCenter;
  if (shift < kMinimumShift && -kMinimumShift < shift) return {false, 0.0f};
  return {true, nodeFraction(aim, nodeLeft, nodeRight)};
}

}  // namespace kamata::sim
