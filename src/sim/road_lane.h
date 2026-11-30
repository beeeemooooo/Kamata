#pragma once
// 0x20E300: which lane of a course segment a car is in, and the road under it (assumed from the arithmetic). A segment runs from a node
// to the next; each node holds six points across the road (the lane points: three halfword offsets from the node's point, times a
// scale, and a fourth halfword of flags: the top bit marks an edge of the road, the low four bits a kind of surface), which make five
// lanes, each between two neighbouring points of a node and the same two of the next node. The lane points go through the car's view
// matrix (the car is at its origin); the car is in lane j when it is on the inner side of the lane's two side lines (a cross product in
// z at least the threshold for each). The search also ends at a lane the car is outside of when the lane's point carries the edge
// flag (at either node), so that a car off the road gets the lane of the edge. The normal of the lane's quad, the height of its plane
// under the car, the surface kind and the quad in the world follow, and for the third lane the quad's normal is blended with the normal
// of a triangle at one of the lane's near corners, by how far across the road the car is (the segment coordinates give that). The roles
// are assumed. Pure functions of values; where the values live is in src/sim/road_record.h and tests/v1/thunks/road_map.h and docs/behaviour/fields-car.md.
// `Room` is the callable `float()` that makes the segment coordinates and gives how far across the lane's road the car is (asked only for
// the third lane).
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/vec4.h"
#include "sim/quad_frame.h"
#include "sim/segment_search.h"

namespace kamata::sim {

inline constexpr std::size_t kLanePoints = 6;
inline constexpr std::size_t kFirstLanePoint = 0, kLastLanePoint = kLanePoints - 1;  // the two that are the node's outer corners
inline constexpr std::int32_t kLanes = 5;
inline constexpr float kNoHeight = 100.0f;  // an immediate of the instructions: the height when the plane is edge on
inline constexpr std::int32_t kBlendedLane = 2;
inline constexpr std::int32_t kRoadEdgeMark = 0x8000;
inline constexpr std::int32_t kSurfaceKindMask = 0xF;

struct LanePointData {
  std::array<std::int32_t, 3> offset;  // the halfwords, signed
  std::int32_t flags;                  // the fourth halfword, signed
};

// A course node as the lane search reads it: its point and its six lane points.
struct RoadNode {
  core::Vec4 point;
  std::array<LanePointData, kLanePoints> lanePoints;
};

// The game's values the road lookup reads: the scale of the lane points' offsets and the threshold. The number of segments (positive, the original traps on
// zero) is the course's.
struct RoadConstants {
  float scale, threshold;
};

struct LaneSearch {
  std::int32_t lane;
  core::Vec4 start, end, farStart, farEnd;                  // the lane's points at the near node and at the far node, w one
  core::Vec4 seenStart, seenEnd, seenFarStart, seenFarEnd;  // through the view matrix
  core::Vec4 startSide, endSide;                            // the cross products of the car with the lane's two side lines (the last lane tried)
};

// The point `k` across a node: the node's point moved by the halfword offsets times the scale (w one).
inline core::Vec4 lanePoint(const RoadNode& node, std::size_t k, float scale) {
  return core::offsetPoint(node.point, edgeOffset(node.lanePoints[k].offset, scale));
}

// The cross product of the line from `b` to `a` with the vector from `a` to the origin: its z says which side of the line the origin is on.
inline core::Vec4 sideCross(const core::Vec4& a, const core::Vec4& b) { return core::crossProduct(core::subtract(a, b), core::scale(a, -1.0f)); }

namespace road_lane_detail {

inline bool marked(const RoadNode& node, std::size_t k) { return (node.lanePoints[k].flags & kRoadEdgeMark) != 0; }

}  // namespace road_lane_detail

// The first lane the car is in, trying the lanes in order. A lane ends the search without the car being inside when the car is outside
// its start side line (cross product under zero), the lane is one of the first three and the lane's start point has the edge flag at
// either node; or when it is outside its end side line, the lane is the third or later and the lane's end point has the flag. If no
// lane ends it, the last lane does (and the lane points are then the copies the original makes of the next lane's before it looks).
inline LaneSearch findLane(const core::Mat4& view, const RoadNode& nearNode, const RoadNode& farNode, float scale, float threshold) {
  using namespace road_lane_detail;
  LaneSearch out{};
  core::Vec4 start = lanePoint(nearNode, 0, scale);
  core::Vec4 farStart = lanePoint(farNode, 0, scale);
  for (std::int32_t lane = 0; lane < kLanes; ++lane) {
    const std::size_t k = static_cast<std::size_t>(lane);
    const core::Vec4 end = lanePoint(nearNode, k + 1, scale);
    const core::Vec4 farEnd = lanePoint(farNode, k + 1, scale);
    out = {lane, start, end, farStart, farEnd};
    out.seenFarStart = core::transform(view, farStart);
    out.seenStart = core::transform(view, start);
    out.startSide = sideCross(out.seenStart, out.seenFarStart);
    out.seenEnd = core::transform(view, end);
    out.seenFarEnd = core::transform(view, farEnd);
    out.endSide = sideCross(out.seenFarEnd, out.seenEnd);
    if (threshold <= out.startSide.z && threshold <= out.endSide.z) return out;
    if (lane < 3 && out.startSide.z < 0.0f && (marked(nearNode, k) || marked(farNode, k))) return out;
    if (lane >= 2 && out.endSide.z < 0.0f && (marked(nearNode, k + 1) || marked(farNode, k + 1))) return out;
    start = end;
    farStart = farEnd;
    out.start = out.end;
    out.farStart = out.farEnd;
  }
  return out;
}

// The normal of the lane's quad in view space: the cross product of its diagonals, from the lane's start to its far end and from its end
// to its far start (not normalised).
inline core::Vec4 laneQuadNormal(const LaneSearch& s) {
  return core::crossProduct(core::subtract(s.seenFarEnd, s.seenStart), core::subtract(s.seenFarStart, s.seenEnd));
}

struct RoadUnder {
  LaneSearch lane;
  core::Vec4 laneNormal;                     // the quad's normal (not normalised), or the blended unit normal for the third lane
  std::optional<core::Vec4> cornerNormal;    // the third lane's weighted corner normal
  std::uint32_t surface;                     // the kind of surface of the lane's start point at the near node
  float height;                              // of the plane of the normal under the car
  QuadEdges world;                           // the lane's quad before the view matrix: the edges and the unit normal
};

// The height of the plane through the lane's start with the normal `normal` at the view's origin: the dot product of the normal and the
// point over the normal's z, or `kNoHeight` when the plane is edge on.
inline float planeHeight(const core::Vec4& normal, const core::Vec4& seenStart) {
  if (normal.z == 0.0f) return kNoHeight;
  return (((normal.x * seenStart.x) + (normal.y * seenStart.y)) + (normal.z * seenStart.z)) / normal.z;
}

// The normal of the third lane: the quad's own (the cross product of its two diagonals in view space) blended with the normal of a
// triangle at the lane's start point (three points: the far start, the start and the end) when the car is nearer the lane's start side
// (`acrossRoom` under zero, weight its size) and with the one at the lane's end point (start, end, far end) otherwise (weight `acrossRoom`),
// the quad's normal weighted by what is left; then normalised.
struct BlendedNormal {
  core::Vec4 corner;  // the triangle's normal times its weight
  core::Vec4 normal;
};

inline BlendedNormal blendLaneNormal(const LaneSearch& s, const core::Vec4& quadNormal, float acrossRoom) {
  core::Vec4 firstEdge, secondEdge;
  float cornerWeight, quadWeight;
  if (acrossRoom < 0.0f) {
    firstEdge = core::subtract(s.seenStart, s.seenFarStart);
    secondEdge = core::subtract(s.seenEnd, s.seenStart);
    cornerWeight = -acrossRoom;
    quadWeight = acrossRoom + 1.0f;
  } else {
    firstEdge = core::subtract(s.seenEnd, s.seenStart);
    secondEdge = core::subtract(s.seenFarEnd, s.seenEnd);
    cornerWeight = acrossRoom;
    quadWeight = 1.0f - acrossRoom;
  }
  BlendedNormal out{};
  out.corner = core::scale(core::crossProduct(firstEdge, secondEdge), cornerWeight);
  out.normal = core::normalize(core::add(core::scale(quadNormal, quadWeight), out.corner));
  return out;
}

// 0x20E300 whole: the lane, its quad's normal (the cross product of the view-space diagonals, from the lane's start to its far end and
// from its end to its far start), the surface kind, the blend for the third lane (asking `room` first) and the height and the world quad.
template <class Room>
RoadUnder roadUnder(const core::Mat4& view, const RoadNode& nearNode, const RoadNode& farNode, float scale, float threshold, Room room) {
  RoadUnder out{};
  out.lane = findLane(view, nearNode, farNode, scale, threshold);
  const LaneSearch& s = out.lane;
  out.laneNormal = laneQuadNormal(s);
  out.surface = static_cast<std::uint32_t>(nearNode.lanePoints[static_cast<std::size_t>(s.lane)].flags) & kSurfaceKindMask;
  if (s.lane == kBlendedLane) {
    const BlendedNormal blended = blendLaneNormal(s, out.laneNormal, room());
    out.laneNormal = blended.normal;
    out.cornerNormal = blended.corner;
  }
  out.height = planeHeight(out.laneNormal, s.seenStart);
  out.world = quadEdges({s.start, s.end, s.farStart, s.farEnd});
  return out;
}

}  // namespace kamata::sim
