#pragma once
// 0x206898: plans a swerve for a car on the course: while it is not already swerving and all four wheels are on the ground, it picks
// a node ahead (the distance covered in three seconds of its speed along the course's node lengths), and a random amount and
// duration. The role is assumed from the arithmetic; the names say what each value does in it. A pure function of values; the
// course's nodes are lookups by node index (behind callables, which must be pure, and whose lengths must be positive: the walk
// along the course does not end otherwise, as in the original); where the values live is in src/sim/swerve_stage.h and
// docs/behaviour/fields-car.md.
#include <concepts>
#include <cstdint>

#include "core/angle.h"
#include "sim/course.h"
#include "sim/random.h"
#include "sim/wheel.h"

namespace kamata::sim {

struct SwerveState {
  bool active;             // a swerve is under way
  std::int32_t target;     // the node it aims at
  float elapsed;           // seconds into it
  float duration;
  float amount;            // the angle it covers
  std::uint32_t randomState;
};

struct SwerveInputs {
  float lookAhead;         // the car's data: the planning needs it above zero
  std::int32_t wheelsDown;
  float speed;
  std::int32_t node;       // the car's current node
  bool ascending;          // the car drives up the node numbers (the reverse word is nonzero)
  std::int32_t nodeCount;  // positive
  float amountScale;       // the game's constants for the random amount: fraction * scale - offset + 1
  float amountOffset;
  float fractionDivisor;
};

namespace swerve_detail {
constexpr float kSecondsAhead = 3.0f;
constexpr float kAmountShare = 0.5f;   // the amount is this share of the angle to the node ahead
constexpr float kBaseDuration = 3.0f;  // the duration is a fraction plus this, minus the trim
constexpr float kDurationTrim = 0.5f;
}  // namespace swerve_detail

// `nodeLength(i)` and `nodeAngle(i)` read the course's node i.
template <class NodeLength, class NodeAngle>
  requires std::regular_invocable<NodeLength, std::int32_t> && std::regular_invocable<NodeAngle, std::int32_t> &&
           std::convertible_to<std::invoke_result_t<NodeLength, std::int32_t>, float> &&
           std::convertible_to<std::invoke_result_t<NodeAngle, std::int32_t>, float>
SwerveState planSwerve(SwerveState s, const SwerveInputs& in, NodeLength nodeLength, NodeAngle nodeAngle) {
  using namespace swerve_detail;
  if (!(0.0f < in.lookAhead) || s.active || !allWheelsDown(in.wheelsDown)) return s;
  float remaining = in.speed * kSecondsAhead;
  std::int32_t node = in.node;
  while (0.0f < remaining) {
    const float length = nodeLength(node);
    node = ringOffset(node, 1, in.ascending, in.nodeCount);
    remaining = remaining - length;
  }
  s.target = node;
  s.amount = core::angleDifference(nodeAngle(node), nodeAngle(in.node)) * kAmountShare;
  const RandomFractionStep amountDraw = nextRandomFraction(s.randomState, in.fractionDivisor);
  s.amount = s.amount * ((amountDraw.fraction * in.amountScale - in.amountOffset) + 1.0f);
  const RandomFractionStep durationDraw = nextRandomFraction(amountDraw.state, in.fractionDivisor);
  s.randomState = durationDraw.state;
  s.active = true;
  s.elapsed = 0.0f;
  s.duration = (durationDraw.fraction + kBaseDuration) - kDurationTrim;
  return s;
}

}  // namespace kamata::sim
