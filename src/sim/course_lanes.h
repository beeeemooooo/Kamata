#pragma once
// The course's lane points as the camera's place functions read them (course_camera_point.h: the flyover's points and node search, 0x241EA8 and 0x241A38; course_place.h: the replay's free view 3, 0x242038 and
// 0x21ED90): which lanes of a node are the road's two sides, a node taken from the course with its index checked, a lane point scaled as the vector unit's 0x243008 does, and the y lane of a cross product.
// Pure functions of the course.
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/vec4.h"
#include "sim/course_data.h"
#include "sim/road_lane.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The side lane points of a node the camera reads: the third and fourth (record + 0x20 and + 0x28, the negative and the positive side of the road), and the first and last of the six for the node search.
inline constexpr std::size_t kNegativeSide = 2, kPositiveSide = 3, kFirstLane = 0, kLastLane = 5;

// The node `index` of the course. An index outside the course throws `SimFault` (the original reads whatever follows the table).
inline const CourseNode& nodeOf(const Course& course, std::int32_t index) {
  if (index < 0 || static_cast<std::size_t>(index) >= course.nodes.size())
    throw SimFault("course lanes: node " + std::to_string(index) + " outside the course of " + std::to_string(course.nodes.size()) + " nodes");
  return course.nodes[static_cast<std::size_t>(index)];
}

// A lane point's halfwords as floats, x, y and z scaled and the fourth lane zero (0x243008: `vitof0`, `vmulx.xyz`, `vsub.w`).
inline core::Vec4 scaledLane(const LanePointData& lane, float scale) {
  return {static_cast<float>(lane.offset[0]) * scale, static_cast<float>(lane.offset[1]) * scale, static_cast<float>(lane.offset[2]) * scale, 0.0f};
}

// The y lane of the cross product of two vectors in the x-z plane as the vector unit's opmula and opmsub make it: `a.z * b.x - b.z * a.x`.
inline float crossY(const core::Vec4& a, const core::Vec4& b) { return a.z * b.x - b.z * a.x; }

}  // namespace kamata::sim
