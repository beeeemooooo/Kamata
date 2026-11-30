#pragma once
// 0x205798: the room a computer-driven car has across the track once the cars beside it are taken into account: the bounds start
// at the room the course node gives on each side and are narrowed by the cars close enough on the two lists of neighbours (a car
// on the left narrows the lower bound, a car on the right the upper one); and whether the lane centre or the car itself is outside
// them, which decides whether the car re-aims. Ported from the instruction order. The roles are assumed from the arithmetic; the
// names say what each value does in it. A pure function of values; where the values live is in
// avoid_stage.h and docs/behaviour/fields-car.md.
#include <cstdint>
#include <span>

#include "sim/lane.h"

namespace kamata::sim {

struct Neighbour {
  float trackGap;          // the gap to it along the track (extentGap)
  std::int32_t listedGap;  // the gap the car's list holds for it: it narrows the bounds when listedGap * scale is below the track gap
  float lateral;
};

struct AvoidInputs {
  float nodeLeft;          // the room on each side at the car's course node
  float nodeRight;
  float lateral;           // the car's own
  float laneCenter;
  float firstScale;        // for the first list of neighbours
  float secondScale;       // for the second
};

// The roles are assumed: HoldPosition aims the pulse at the car's own lateral position (the lane centre is outside the bounds), ReturnToCentre
// sets the pulse up toward the lane centre (the car is outside the bounds).
enum class AvoidAction { None, HoldPosition, ReturnToCentre };

struct AvoidResult {
  float lowerBound;
  float upperBound;
  AvoidAction action;
  float holdTarget;        // HoldPosition: the pulse's second target
};

namespace avoid_detail {
constexpr float kClearance = 3.0f;  // a neighbour's lateral position, plus or minus this, is the new bound

inline void narrow(float& lower, float& upper, const Neighbour& n, float scale, float lateral) {
  if (!(static_cast<float>(n.listedGap) * scale < n.trackGap)) return;
  const float apart = n.lateral - lateral;
  if (apart < 0.0f) {
    const float bound = n.lateral + kClearance;
    if (lower < bound) lower = bound;
  } else {
    const float bound = n.lateral - kClearance;
    if (bound < upper) upper = bound;
  }
}
}  // namespace avoid_detail

inline AvoidResult avoid(const AvoidInputs& in, std::span<const Neighbour> first, std::span<const Neighbour> second) {
  using namespace avoid_detail;
  AvoidResult out{};
  out.lowerBound = -(in.nodeLeft - kEdgeMargin);
  out.upperBound = in.nodeRight - kEdgeMargin;
  for (const Neighbour& n : first) narrow(out.lowerBound, out.upperBound, n, in.firstScale, in.lateral);
  for (const Neighbour& n : second) narrow(out.lowerBound, out.upperBound, n, in.secondScale, in.lateral);
  const bool centerOutside = in.laneCenter < out.lowerBound || out.upperBound < in.laneCenter;
  const bool carOutside = in.lateral < out.lowerBound || out.upperBound < in.lateral;
  if (!centerOutside && !carOutside) {
    out.action = AvoidAction::None;
  } else if (centerOutside) {
    out.action = AvoidAction::HoldPosition;
    out.holdTarget = nodeFraction(in.lateral, in.nodeLeft, in.nodeRight);
  } else {
    out.action = AvoidAction::ReturnToCentre;
  }
  return out;
}

}  // namespace kamata::sim
