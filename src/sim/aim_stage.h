#pragma once
// The aim of a computer-driven car along the course over the car record (course_aim.h has the arithmetic): 0x204728 (the angle to a point four nodes
// ahead), 0x211060 (the angle to a point a given number of nodes ahead, its height the ground's), 0x207060 (the tracked angle that follows the first
// angle). The autopilot (0x211388), which aims through nodeAimInputs, is autopilot_stage.h. The fields they read and write are named in docs/behaviour/car-fields.tsv.
//
// The course is a read-only view the stage asks for what it needs, by node (simstate 7.3.2 b): `point(node)` the node's table point, `segment(node)`
// its record (the angle and the room on each side), and, for the lane mode, `laneShift(node)` the three halfwords of its lane record and `laneRoom(node)`
// the lane's widths. A view is pure and gives the same answer for the same node during a tick (no stage here stores anything it reads).
#include <concepts>
#include <cstdint>
#include <optional>

#include "sim/car_record.h"
#include "sim/constants/driver.h"
#include "sim/course_aim.h"
#include "sim/lane.h"
#include "sim/segment.h"
#include "sim/world.h"

namespace kamata::sim {

// What an aim asks of the course (the read-only view of the header comment).
template <class C>
concept AimCourse = requires(const C& course, std::int32_t node) {
  { course.point(node) } -> std::convertible_to<core::Vec4>;
  { course.segment(node) } -> std::convertible_to<SegmentRecord>;
  { course.laneShift(node) } -> std::convertible_to<LaneShift>;
  { course.laneRoom(node) } -> std::convertible_to<NodeRoom>;
};

// What both aims read of the car (course_aim.h): its position and the matrix it sees the course through.
inline CarView carViewOf(const Car& car) { return {car.carPosition, car.toSlope}; }

// 0x204728: the angle from the car to the point between the node four ahead and the next, moved sideways by the car's `pulseValue` (a lane's records are
// used while the pulse mode `pulseMode` is zero) or `pulseSecondValue`. Empty on a course of no nodes (the original takes break 7 and stores nothing;
// this stage stores nothing at all).
template <AimCourse Course, class Table>
std::optional<float> aimAheadAngle(const Car& car, const AimConstants& constants, const World& world, Course&& course, Table table) {
  if (world.nodeCount == 0) return std::nullopt;
  const AimNodes nodes = aimNodes(static_cast<std::int32_t>(car.node), world.isReverse(), world.nodeCount);
  AimAheadInputs in{};
  in.laneMode = car.pulseMode == 0;
  const core::Vec4 fromPoint = course.point(nodes.from), toPoint = course.point(nodes.to);
  const SegmentRecord fromRecord = course.segment(nodes.from);
  const SegmentRecord toRecord = course.segment(nodes.to);
  in.span = {fromPoint, toPoint, fromRecord.angle, toRecord.angle, car.carFraction};
  if (in.laneMode) {
    in.fromShift = course.laneShift(nodes.from);
    in.toShift = course.laneShift(nodes.to);
    in.shiftScale = constants.shiftScale;
    in.side = car.pulseValue;
    in.lane = course.laneRoom(nodes.from);
  } else {
    in.side = car.pulseSecondValue;
    in.fromRoom = {fromRecord.leftRoom, fromRecord.rightRoom};
    in.toRoom = {toRecord.leftRoom, toRecord.rightRoom};
  }
  in.car = carViewOf(car);
  return aimAhead(in, table).angle;
}

// The inputs of the aim at the node `offset` steps from the car's (the direction is the car's own `movingAlong`) with the car's sideways value as the
// width: the two nodes' points and angles from the course. `nodeCount` must be positive.
template <AimCourse Course>
NodeAimInputs nodeAimInputs(const Car& car, std::int32_t offset, std::int32_t nodeCount, Course&& course) {
  const AimNodes nodes = aimNodes(static_cast<std::int32_t>(car.node), car.movingAlong != 0, nodeCount, offset);
  NodeAimInputs in{};
  const core::Vec4 fromPoint = course.point(nodes.from), toPoint = course.point(nodes.to);
  const float fromAngle = course.segment(nodes.from).angle, toAngle = course.segment(nodes.to).angle;
  in.span = {fromPoint, toPoint, fromAngle, toAngle, car.carFraction};
  in.width = car.lateral;
  in.car = carViewOf(car);
  return in;
}

// 0x211060: the angle from the car to the point `offset` nodes ahead, its height the ground's (`groundAt(point)`, 0x20ACE8). Empty on a course of no
// nodes (the original takes break 7). The car is read before `groundAt` is called and not after: a V1 adapter that reloads the car in flight around the
// call (aim_course.h) changes the object behind the reference, which nothing here reads again.
template <AimCourse Course, class Table, class GroundAt>
std::optional<float> aimAtCarNode(const Car& car, std::int32_t offset, std::int32_t nodeCount, Course&& course, Table table, GroundAt groundAt) {
  if (nodeCount == 0) return std::nullopt;
  return aimAtNode(nodeAimInputs(car, offset, nodeCount, course), table, groundAt).angle;
}

// 0x207060: the aim (0x204728, called directly: it reads the car and the course and stores nothing) and the car's tracked angle following it. The car
// stores the aim in `targetAngle`, the slip in `slip`, the tracked angle in `excursionTotal` (it keeps its value with fewer than three wheels down), minus the
// arctangent of its local velocity in `steeringValue` and the two rates in `rateBias` and `steerAngle`. Returns false on a course of no nodes (nothing is
// stored, as in the original, where the aim traps first).
template <AimCourse Course, class Table>
bool stepCarFollowAim(Car& car, const FollowAimConstants& constants, const World& world, Course&& course, Table table) {
  const std::optional<float> aimed = aimAheadAngle(car, constants.aim, world, course, table);
  if (!aimed) return false;
  FollowInputs in{};
  in.aimed = *aimed;
  in.tracked = car.excursionTotal;
  in.slip = car.slip;
  in.turnLimitHigh = car.negativeScale;
  in.turnLimitLow = car.positiveScale;
  in.timeStep = world.timeStep;
  in.directionX = car.localVelocity.x;
  in.directionZ = car.localVelocity.z;
  in.wheelsDown = static_cast<std::int32_t>(car.wheelCounts.wheelsDown);
  in.carAngle = car.angles.y;
  in.rateSource = car.excursionValue;
  in.target = car.travelAngle;
  in.constants = constants.follow;
  const FollowResult out = followAim(in, table);
  car.targetAngle = *aimed;
  car.slip = out.slip;
  car.steeringValue = out.angleBack;
  car.excursionTotal = out.tracked;
  car.rateBias = out.angleRate;
  car.steerAngle = out.targetRate;
  return true;
}

}  // namespace kamata::sim
