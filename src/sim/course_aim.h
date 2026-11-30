#pragma once
// Functions that steer a driver along the course: 0x204728 (the angle from the car to a point ahead on the course: a point a fraction
// of the way from the node four ahead to the next, moved sideways by a width, seen from the car through its matrix), 0x211060 (the same
// at a node a given number of steps from the car's, the point's height the ground's: aimAtNode; both end in aimFromCar) and 0x207060
// (a tracked angle that follows the first angle, with the rates of its change, and the car's own angle rates). Ported from the
// instruction order; the roles are assumed. Pure functions of values; where the values live is in src/sim/aim_stage.h (the stages over
// the car record) and docs/behaviour/fields-car.md. `table` is the callable `float(std::int32_t)` that reads the game's arctangent table.
#include <array>
#include <cstdint>

#include "core/angle.h"
#include "core/atan_table.h"
#include "core/trig.h"
#include "core/vec4.h"
#include "sim/course.h"
#include "sim/lane.h"
#include "sim/wrap_bounds.h"

namespace kamata::sim {

// The two nodes the aim runs between: the car's node moved four along the course and the one after it (a ring of `count` nodes, as
// for ringOffset and nextNodeIndex, which trap on a count of zero).
inline constexpr std::int32_t kAimNodesAhead = 4;

struct AimNodes {
  std::int32_t from, to;
};

// `ahead` steps from the car's node (0x204728: four, 0x211060: its argument) and the node after.
inline AimNodes aimNodes(std::int32_t carNode, bool ascending, std::int32_t count, std::int32_t ahead = kAimNodesAhead) {
  const std::int32_t from = ringOffset(carNode, ahead, ascending, count);
  return {from, nextNodeIndex(from, count)};
}

struct LaneShift {
  std::int32_t x, y, z;  // the three halfwords of a node's lane record
};

// The stretch of the course between two nodes that a car is on, and how far along it the car is: what both aims read of the course.
struct CourseSpan {
  core::Vec4 fromPoint, toPoint;  // the table points of the two nodes
  float fromAngle, toAngle;       // their course angles
  float fraction;                 // how far from the first node to the second
};

// Where a car is and how it sees: what both aims read of the car.
struct CarView {
  core::Vec4 position;
  core::Mat4 matrix;
};

struct AimAheadInputs {
  bool laneMode;                      // the points are moved by the lane's shifts and the width is the lane's; otherwise the points stand
  CourseSpan span;
  CarView car;
  LaneShift fromShift, toShift;       // laneMode only
  float shiftScale;                   // laneMode only
  float side;                         // the car's sideways value of the mode; its sign picks the side
  NodeRoom lane;                      // laneMode only: the first node's lane record
  NodeRoom fromRoom, toRoom;          // not laneMode: the nodes' room
};

struct AimAhead {
  float angle;
};

inline constexpr float kRoomMargin = 2.0f;

inline core::Vec4 shiftedPoint(core::Vec4 point, const LaneShift& shift, float scale) {
  point.x = point.x + static_cast<float>(shift.x) * scale;
  point.y = point.y + static_cast<float>(shift.y) * scale;
  point.z = point.z + static_cast<float>(shift.z) * scale;
  return point;
}

// The end both aims share: the point moved sideways by `width` across the course angle (x loses the sine, z gains the cosine), its
// height taken by `heightOf` (the point's own for 0x204728, the ground's for 0x211060), seen from the car through its matrix.
template <class Table, class HeightOf>
AimAhead aimFromCar(const core::Vec4& point, float courseAngle, float width, const CarView& car, Table table, HeightOf heightOf) {
  AimAhead out{};
  core::Vec4 aim = point;
  aim.x = aim.x - core::gameSin(courseAngle) * width;
  aim.z = aim.z + core::gameCos(courseAngle) * width;
  aim.y = heightOf(aim);
  const core::Vec4 seen = core::transform(car.matrix, core::subtract(aim, car.position));
  out.angle = core::atan2FromTable(seen.z, seen.x, table);
  return out;
}

template <class Table>
AimAhead aimAhead(const AimAheadInputs& in, Table table) {
  core::Vec4 from = in.span.fromPoint, to = in.span.toPoint;
  float width;
  if (in.laneMode) {
    from = shiftedPoint(from, in.fromShift, in.shiftScale);
    to = shiftedPoint(to, in.toShift, in.shiftScale);
    width = (in.side < 0.0f ? in.lane.negative : in.lane.positive) - kRoomMargin;
    if (width < 0.0f) width = 0.0f;
    width = width * in.side;
  } else {
    const float a = in.side < 0.0f ? in.fromRoom.negative : in.fromRoom.positive;
    const float b = in.side < 0.0f ? in.toRoom.negative : in.toRoom.positive;
    width = (((b - a) * in.span.fraction + a) - kRoomMargin) * in.side;
  }
  const core::Vec4 point = interpolateCoursePoint(from, to, in.span.fraction);
  const float courseAngle = core::interpolateAngle(in.span.fromAngle, in.span.toAngle, in.span.fraction);
  return aimFromCar(point, courseAngle, width, in.car, table, [](const core::Vec4& aim) { return aim.y; });
}

struct NodeAimInputs {
  CourseSpan span;
  CarView car;
  float width;  // the car's sideways value
};

// 0x211060 after the node is chosen: the same aim at a point on the course, but the height of the point is the ground's. `groundAt` is
// the callable `float(core::Vec4)` that gives the height below the point (0x20ACE8, which the thunk calls through the registry); it is
// given the point with y zero. (Its w is zero where the original passes the stale w of the caller's stack: 0x20ABC0 sets the w it uses.)
template <class Table, class GroundAt>
AimAhead aimAtNode(const NodeAimInputs& in, Table table, GroundAt groundAt) {
  const core::Vec4 point = interpolateCoursePoint(in.span.fromPoint, in.span.toPoint, in.span.fraction);
  const float courseAngle = core::interpolateAngle(in.span.fromAngle, in.span.toAngle, in.span.fraction);
  return aimFromCar(point, courseAngle, in.width, in.car, table, [&groundAt](core::Vec4 aim) {
    aim.y = 0.0f;
    return groundAt(aim);
  });
}

struct FollowConstants {
  WrapBounds trackedWrap;
  float aheadOffset;
  WrapBounds aheadWrap;
  float rateDivisor;
  WrapBounds rateWrap;
  float slowDivisor;
};

struct FollowInputs {
  float aimed;                   // from aimAhead
  float tracked, slip;
  float turnLimitHigh, turnLimitLow;  // the wanted turn is kept between them
  float timeStep;
  float directionX, directionZ;
  std::int32_t wheelsDown;
  float carAngle;
  float rateSource;
  float target;
  FollowConstants constants;
};

struct FollowResult {
  float slip;
  float angleBack;               // minus the arctangent of the direction
  float tracked;
  float angleRate;
  float targetRate;
};

inline constexpr float kTurnGain = 30.0f;
inline constexpr std::int32_t kWheelsDownForTracking = 3;

template <class Table>
FollowResult followAim(const FollowInputs& in, Table table) {
  const FollowConstants& k = in.constants;
  FollowResult out{};
  float wanted = core::angleDifference(in.aimed, in.tracked);
  if (in.turnLimitHigh < wanted) wanted = in.turnLimitHigh;
  else if (wanted < in.turnLimitLow) wanted = in.turnLimitLow;
  const float change = core::angleDifference(wanted, in.slip);
  out.slip = in.slip + (change * kTurnGain) * in.timeStep;
  out.angleBack = -core::atan2FromTable(in.directionX, in.directionZ, table);
  const bool tracking = in.wheelsDown >= kWheelsDownForTracking;
  out.tracked = tracking ? wrapBy(in.tracked + out.slip, k.trackedWrap) : in.tracked;
  const float ahead = wrapBy(in.carAngle + k.aheadOffset, k.aheadWrap);
  const float rate = (core::angleDifference(out.tracked, ahead) * in.timeStep) / k.rateDivisor;
  out.angleRate = wrapBy(rate + (in.rateSource * in.timeStep) / k.rateDivisor, k.rateWrap);
  const float toTarget = core::angleDifference(out.tracked, in.target);
  out.targetRate = tracking ? (toTarget * in.timeStep) / k.slowDivisor : toTarget * in.timeStep;
  return out;
}

}  // namespace kamata::sim
