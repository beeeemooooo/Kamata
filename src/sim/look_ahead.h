#pragma once
// 0x206388: how much the course turns in the stretch ahead of a computer-driven car: the angle between the car's heading and the
// course is summed (as signed turns to the left and to the right, as a total and as the largest single turn) along the nodes ahead,
// as far as the distance the car covers in a short time, taking the nodes from one of two tables by the car's mode. Ported from the
// instruction order; the game's fourteen angle constants are pi, 2 pi and -pi (checked in the snapshot), so the wraps are
// core::wrapOnce. The roles are assumed from the arithmetic; the names say what each value does in it. A pure function of values;
// the tables are lookups by index behind callables, which must be pure. Preconditions, as in the original: `nodeCount` is positive
// and larger than the look-ahead reaches back (41 nodes), and every step covers some distance (otherwise the walk does not end).
// Where the values live is in look_ahead_stage.h and docs/behaviour/fields-car.md.
#include <concepts>
#include <cstdint>
#include <type_traits>

#include "core/angle.h"
#include "core/convert.h"
#include "sim/course.h"
#include "sim/lane.h"
#include "sim/segment.h"

namespace kamata::sim {

// One step of the first table (the lanes).
struct LaneStep {
  float angle;
  float base;      // the distance the step covers...
  float factor;    // ...plus this times the spread
  float left;      // the room on each side
  float right;
};

struct LookAheadInputs {
  float speed;
  float targetAngle;       // the angle the first turn is measured to
  float carAngle;
  bool ascending;          // the car drives up the node numbers (the reverse word is nonzero)
  std::int32_t node;       // the car's place in the course
  std::int32_t nodeCount;
  std::int32_t mode;       // 0: the first table, others: the second
  float spread;            // mode 0: the car's pulse value that widens each step
  float lateral;           // other modes: the car's lateral position
  float dt;
};

struct LookAheadResult {
  float distance;   // how far ahead it looked
  float leftTurn;   // the sum of the negative turns
  float rightTurn;  // the sum of the positive turns
  float total;      // the sum of their sizes
  float largest;    // the largest turn (a negative one is kept as it is when its size is the largest: as in the original)
  float scaled;     // total * dt
};

// The fewest nodes a course may have for the look-ahead. It looks back up to kMaxDistance / kNodeSpacing = 40 nodes and indexes below its table for a course shorter than that (D26);
// the loader asks for one node more than that: a margin of ours, no course of the disc has fewer than 1,371.
inline constexpr std::int32_t kLookAheadMinNodes = 41;

namespace look_ahead_detail {
constexpr float kMaxDistance = 100.0f;
constexpr float kMinDistance = 10.0f;
constexpr float kNodeSpacing = 2.5f;     // assumed: the distance per node; the first node looked at is distance / this away

struct Sum {
  float left = 0.0f, right = 0.0f, total = 0.0f, largest = 0.0f;
  void addSigned(float turn) {
    if (turn < 0.0f) {
      left = left + turn;
      total = total - turn;
    } else {
      right = right + turn;
      total = total + turn;
    }
  }
  void add(float turn) {
    addSigned(turn);
    if (turn < 0.0f ? largest < -turn : largest < turn) largest = turn;
  }
};

// The walk along the course: `stepAt(index, heading)` gives the step's angle, the turn from the heading to it and the distance it covers.
struct WalkStep {
  float angle;
  float turn;
  float covered;
};

template <class StepAt>
void walk(Sum& sum, float remaining, float heading, std::int32_t index, const LookAheadInputs& in, StepAt stepAt) {
  while (0.0f < remaining) {
    const WalkStep step = stepAt(index, heading);
    sum.add(step.turn);
    heading = step.angle;
    index = ringOffset(index, 1, in.ascending, in.nodeCount);
    remaining = remaining - step.covered;
  }
}
}  // namespace look_ahead_detail

template <class Lane, class Node>
  requires std::regular_invocable<Lane, std::int32_t> && std::regular_invocable<Node, std::int32_t> &&
           std::convertible_to<std::invoke_result_t<Lane, std::int32_t>, LaneStep> &&
           std::convertible_to<std::invoke_result_t<Node, std::int32_t>, SegmentRecord>
LookAheadResult lookAhead(const LookAheadInputs& in, Lane lane, Node node) {
  using namespace look_ahead_detail;
  LookAheadResult out{};
  out.distance = in.speed;
  if (kMaxDistance < out.distance) out.distance = kMaxDistance;
  if (out.distance < kMinDistance) out.distance = kMinDistance;
  const float firstTurn = core::angleDifference(in.targetAngle, in.carAngle);
  float heading = core::wrapOnce(firstTurn + in.carAngle);
  if (!in.ascending) heading = core::wrapOnce(heading + core::kPi);
  const float ahead = out.distance / kNodeSpacing;
  std::int32_t index = core::softFloatToInt32(in.ascending ? static_cast<float>(in.node) + ahead : static_cast<float>(in.node) - ahead);
  index = (index + in.nodeCount) % in.nodeCount;
  Sum sum;
  sum.addSigned(firstTurn);
  if (in.mode == 0) {
    walk(sum, out.distance, heading, index, in, [&](std::int32_t at, float from) {
      const LaneStep here = lane(at);
      float room = (in.spread < 0.0f ? here.left : here.right) - kEdgeMargin;
      if (room < 0.0f) room = 0.0f;
      return WalkStep{here.angle, core::wrapOnce(core::angleDifference(from, here.angle)),
                      here.base + here.factor * (room * in.spread)};
    });
  } else {
    walk(sum, out.distance, heading, index, in, [&](std::int32_t at, float from) {
      const SegmentRecord here = node(at);  // a step of the second table covers the segment's length plus its taper times the car's lateral position
      return WalkStep{here.angle, core::wrapOnce(from - here.angle), here.length + here.taper * in.lateral};
    });
  }
  out.leftTurn = sum.left;
  out.rightTurn = sum.right;
  out.total = sum.total;
  out.largest = sum.largest;
  out.scaled = sum.total * in.dt;
  return out;
}

}  // namespace kamata::sim
