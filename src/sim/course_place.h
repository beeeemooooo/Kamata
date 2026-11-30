#pragma once
// Where a point stands on the course and what stands at a place on it (docs/behaviour/demo-camera.md 6a; the replay's free view 3, free_view_track.h): the fraction and the lateral offset of a position
// within the quad of a course node (0x242038, with its cross product 0x242008), and the point at a node's fraction and lateral offset on the edge lane points (0x21ED90). A new header beside
// course_camera_point.h (which has the other place function, 0x241EA8; the lane helpers both use are in course_lanes.h) so that neither gets crowded. Pure functions of the course; the V0 against the generated code is
// tests/v4/camera_v0.cpp. Expressions keep the original's order, with the vector unit's operations as plain float, two roundings where it multiplies and adds.
#include <cstddef>
#include <cstdint>

#include "core/vec4.h"
#include "sim/course_data.h"
#include "sim/course_lanes.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// What 0x242038 writes: the position's fraction along the node's span (its out[0]) and its lateral offset across the road (out[2], about -1 at the negative side and 1 at the positive one).
struct CoursePlace {
  float fraction = 0.0f;
  float lateral = 0.0f;
};

namespace course_place_detail {

// 0x2CA480 scales the node points by this before 0x242038 reads them (the position it is given is scaled by the caller).
inline constexpr float kQuadPointScale = 16.0f;

// 0x242008: the y lane of the cross product of (b - a) and (c - a), added to the zero the vector unit's `vaddy.x` takes it from (so a negative zero becomes a zero).
inline float crossYFrom(const core::Vec4& a, const core::Vec4& b, const core::Vec4& c) {
  return 0.0f + crossY(core::subtract(b, a), core::subtract(c, a));
}

// The sum 0x242038 makes of two cross products: the size of the first (taken by the comparison, `sizeByNegation`) plus the second, or less it when it is below zero.
inline float sizePlusSigned(float first, float second) {
  const float size = core::sizeByNegation(first);
  return second < 0.0f ? size - second : size + second;
}

// numerator / denominator as 0x242038 divides: a denominator that is zero is not divided by, and is the answer.
inline float dividedUnlessZero(float numerator, float denominator) { return denominator == 0.0f ? denominator : numerator / denominator; }

}  // namespace course_place_detail

// 0x242038: the place of `position` (x and z; the caller has scaled it by 16 as the node points are here) in the quad of course node `node` (taken modulo the course's node count). The quad has the node's point
// and the next node's point at its ends and, at each end, the lane point of the third or fourth lane (by the side of the first cross product `side`: the position's side of the line from the node's point to the next one)
// scaled by `quadLaneScale`, as 0x243008 does, and added to the end's point. The lateral offset is the position's share between the two lines across the quad's ends and the fraction its share between the two
// side lines, each as a ratio of cross products, as the original has it. A course with no nodes throws (the original takes a count of 0 as 1 and reads record 0, a record that is not there).
inline CoursePlace coursePlaceOf(const Course& course, float quadLaneScale, const core::Vec4& position, std::int32_t node) {
  using namespace course_place_detail;
  const std::int32_t count = course.count();
  if (count <= 0) throw SimFault("course place 0x242038: a course with no nodes");
  std::int32_t current = node % count;
  if (current < 0) current += count;
  const CourseNode& from = nodeOf(course, current);
  const CourseNode& to = nodeOf(course, (current + 1) % count);
  const core::Vec4 a = core::scale(from.point, kQuadPointScale);   // the y lanes are zeroed in the original: nothing here reads them
  const core::Vec4 b = core::scale(to.point, kQuadPointScale);
  const core::Vec4& p = position;
  const float side = crossYFrom(a, b, p);
  const std::size_t lane = side < 0.0f ? kPositiveSide : kNegativeSide;
  const core::Vec4 c = core::add(scaledLane(from.lanePoints[lane], quadLaneScale), a);
  const core::Vec4 d = core::add(scaledLane(to.lanePoints[lane], quadLaneScale), b);
  // The lateral offset: the position across the lines through the quad's two ends (a-b is the node line, c-d the edge line).
  const float edgeFirst = crossYFrom(a, b, c), edgeSecond = crossYFrom(a, b, d);
  const float widthSum = sizePlusSigned(edgeFirst, edgeSecond);
  const float acrossP = crossYFrom(c, d, p), acrossA = crossYFrom(c, d, a), acrossB = crossYFrom(c, d, b);
  const float acrossSum = sizePlusSigned(acrossA, acrossB);
  const float lateralNumerator = acrossSum * -side;
  float lateral = dividedUnlessZero(lateralNumerator, widthSum * acrossP + lateralNumerator);
  if (0.0f <= side) lateral = -lateral;
  // The fraction: the position along the lines through the quad's two sides (a-c is the first side, b-d the second).
  const float sideP = crossYFrom(a, c, p), sideB = crossYFrom(a, c, b), sideD = crossYFrom(a, c, d);
  const float sideSum = sizePlusSigned(sideB, sideD);
  const float farP = crossYFrom(b, d, p), farA = crossYFrom(b, d, a), farC = crossYFrom(b, d, c);
  const float farSum = sizePlusSigned(farA, farC);
  const float fractionNumerator = farSum * sideP;
  const float fraction = dividedUnlessZero(fractionNumerator, sideSum * -farP + fractionNumerator);
  return {fraction, lateral};
}

// 0x21ED90: the point at `fraction` along node `node`'s span and `lateral` across it: the span's centre (the node's point and the next node's, blended by the fraction) and its edge (the same blend of the two
// nodes' points moved by the edge lane point, the third lane's on the negative side and the fourth's on the positive, each scaled by the side's own constant and not by the offset, unlike 0x241EA8),
// blended by the size of the offset. Only the y lane (and z) is the game's: the original adds the x lane of the lane point to a stack word that nothing writes, and the w lane is no one's, so the caller
// reads y (the camera takes the eye's height from it) and the V0 compares y and z. The node is taken as given (the original does not wrap it).
inline core::Vec4 courseEdgePoint(const Course& course, float scaleNegative, float scalePositive, float fraction, float lateral, std::int32_t node) {
  const std::int32_t count = course.count();
  if (count <= 0) throw SimFault("course edge 0x21ED90: a course with no nodes");
  const CourseNode& from = nodeOf(course, node);
  const CourseNode& to = nodeOf(course, (node + 1) % count);
  const bool negative = lateral < 0.0f;
  const float size = negative ? -lateral : lateral;
  const float scale = negative ? scaleNegative : scalePositive;
  const std::size_t side = negative ? kNegativeSide : kPositiveSide;
  const core::Vec4 centre = core::blend(to.point, from.point, fraction);
  const core::Vec4 edgeFrom = core::add(from.point, scaledLane(from.lanePoints[side], scale));
  const core::Vec4 edgeTo = core::add(to.point, scaledLane(to.lanePoints[side], scale));
  const core::Vec4 edge = core::blend(edgeTo, edgeFrom, fraction);
  return core::blend(edge, centre, size);
}

}  // namespace kamata::sim
