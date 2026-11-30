#pragma once
// Where the flyover's camera finds places on the course (docs/behaviour/intro-camera.md 3): a point given as a node number and a lateral offset (0x241EA8, the point kinds 3 and 4 of a
// keyframe), and the course node the camera stands at, searched outward from a hint (0x241A38). Pure functions of the course; the V0 against the generated code is tests/v4/intro_v0.cpp. The lane helpers
// they share with course_place.h are in course_lanes.h.
// Expressions keep the original's order, with the vector unit's operations as plain float, two roundings where it multiplies and adds.
#include <cstddef>
#include <cstdint>

#include "core/convert.h"
#include "core/math_library.h"
#include "core/vec4.h"
#include "sim/camera_constants.h"
#include "sim/course_data.h"
#include "sim/course_lanes.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// 0x241EA8: the point at node number `nodeKey` (a float: the whole part names the node, the fraction blends it with the next) and lateral offset `lateral` (negative to one side of the road,
// positive to the other, each side with its own scale). The node's own point plus the side's lane point scaled by the offset, for the node and the next, blended by the fraction. The w lane is 0.
inline core::Vec4 courseCameraPoint(const Course& course, const CameraConstants& constants, float nodeKey, float lateral) {
  const std::int32_t count = course.count();
  if (count <= 0) throw SimFault("flyover camera: a course with no nodes");
  const float floored = core::floorFloat(nodeKey);
  const float fraction = nodeKey - floored;
  std::int32_t current = core::truncateToInt32(floored) % count;
  if (current < 0) current += count;
  const std::int32_t next = (current + 1) % count;
  const bool negative = lateral < 0.0f;
  const float scale = negative ? -lateral * constants.laneScaleNegative : lateral * constants.laneScalePositive;
  const std::size_t side = negative ? kNegativeSide : kPositiveSide;
  const CourseNode& from = nodeOf(course, current);
  const CourseNode& to = nodeOf(course, next);
  const core::Vec4 start = core::add(scaledLane(from.lanePoints[side], scale), from.point);
  const core::Vec4 end = core::add(scaledLane(to.lanePoints[side], scale), to.point);
  return core::blend(end, start, fraction);
}

// 0x241A38: the node whose quad holds `position` (x and z, the eye in world units), searched from node `hint` outward (hint, hint + 1, hint - 1, hint + 2, ...), wrapping round the ring and giving
// up after `count` steps, when it gives the hint back. A node holds the position when the position, taken from each end of the node's span, lies on the two sides of its first and last lane
// points' lines.
inline std::int32_t courseCameraNode(const Course& course, const CameraConstants& constants, const core::Vec4& position, std::int32_t hint) {
  const std::int32_t count = course.count();
  if (count <= 0) throw SimFault("flyover camera: a course with no nodes");
  std::int32_t candidate = hint;
  for (std::int32_t step = 0;;) {
    const CourseNode& node = nodeOf(course, candidate);
    const CourseNode& after = nodeOf(course, (candidate + 1) % count);
    const core::Vec4 fromNode{position.x - node.point.x, 0.0f, position.z - node.point.z, 0.0f};
    const core::Vec4 fromAfter{position.x - after.point.x, 0.0f, position.z - after.point.z, 0.0f};
    const auto lane = [&](const CourseNode& n, std::size_t index) { return scaledLane(n.lanePoints[index], constants.nodeSearchScale); };
    const core::Vec4 nodeFirst = lane(node, kFirstLane), nodeLast = lane(node, kLastLane);
    const core::Vec4 afterFirst = lane(after, kFirstLane), afterLast = lane(after, kLastLane);
    const float crossAfter = crossY(core::subtract(afterFirst, fromAfter), core::subtract(afterLast, fromAfter));
    const float crossNode = crossY(core::subtract(nodeFirst, fromNode), core::subtract(nodeLast, fromNode));
    ++step;
    if (crossAfter <= 0.0f && crossNode >= 0.0f) return candidate;
    candidate = (step % 2 != 0) ? candidate + step : candidate - step;
    candidate = (count + candidate) % count;
    if (count < step) return hint;
  }
}

}  // namespace kamata::sim
