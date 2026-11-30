#pragma once
// 0x20A270: the cell of the course round a point (assumed roles; the point is a car's, put at the origin by the view matrix). The cell
// between two neighbouring nodes is the quad of their outer lane points (the first and the last of the six across the road; the same lines
// as road_lane.h's lanes): the point is in it when both end lines have it on the inner side (the z of a cross product, in the plane of the
// view, at least a threshold). Up to seven candidate nodes are tried from the car's last one (one after, one before, two after, ... as the
// search of segment_search.h steps); in the cell found, the lanes of road_lane.h (findLane, with a threshold of zero) are searched, and the
// plane of the lane it ends on, at the origin, and the unit normal of that lane's quad in the world come out. Pure functions of values; where
// the values live is in src/sim/cell_stage.h and tests/v1/thunks/road_map.h. `node` is the callable `RoadNode(std::int32_t)`;
// the ring has nodes (the original traps on a count of zero, as nextNodeIndex does).
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/vec4.h"
#include "sim/course.h"
#include "sim/quad_frame.h"
#include "sim/road_lane.h"

namespace kamata::sim {

inline constexpr std::int32_t kCellSearchAttempts = 7;

// The four outer corners of a cell: the node's first and last lane points, then the next node's, in the world and in the view.
struct CellCorners {
  std::array<core::Vec4, 4> world, seen;
};

struct CellSearch {
  bool found;
  std::int32_t candidate;  // the node the search stands at when it ends: the one found, or the one after the last failure
  std::int32_t tried;      // the last node looked at, and the one after it
  std::int32_t triedNext;
  CellCorners corners;     // of the last cell looked at
};

template <class Reader>
CellSearch searchCell(std::int32_t start, std::int32_t count, const core::Mat4& view, float scale, float threshold, Reader node) {
  CellSearch out{};
  out.candidate = start;
  for (std::int32_t attempt = 0; attempt < kCellSearchAttempts; ++attempt) {
    out.tried = out.candidate;
    out.triedNext = nextNodeIndex(out.tried, count);
    const RoadNode near = node(out.tried), far = node(out.triedNext);
    out.corners.world = {lanePoint(near, kFirstLanePoint, scale), lanePoint(near, kLastLanePoint, scale), lanePoint(far, kFirstLanePoint, scale),
                         lanePoint(far, kLastLanePoint, scale)};
    for (std::size_t corner = 0; corner < 4; ++corner) out.corners.seen[corner] = core::transform(view, out.corners.world[corner]);
    const float first = sideCross(out.corners.seen[1], out.corners.seen[0]).z;
    const float second = sideCross(out.corners.seen[2], out.corners.seen[3]).z;
    if (threshold <= first && threshold <= second) {
      out.found = true;
      return out;
    }
    out.candidate = ringOffset(out.candidate, attempt + 1, ((attempt + 1) & 1) != 0, count);
  }
  return out;
}

// The lane of a cell the point is in (or ends the search on), the height of the lane's plane at the origin (kNoHeight when it is edge on) and
// the unit normal of the lane's quad in the world.
struct CellPlane {
  LaneSearch lane;  // which lane the search ended on (the stage does not need it; the tests read it)
  float height;
  core::Vec4 worldNormal;
};

inline CellPlane cellPlane(const core::Mat4& view, const RoadNode& near, const RoadNode& far, float scale) {
  CellPlane out{};
  out.lane = findLane(view, near, far, scale, 0.0f);
  const LaneSearch& s = out.lane;
  out.height = planeHeight(laneQuadNormal(s), s.seenStart);
  // The world quad of the lane itself: findLane's own points are the copies it makes towards the next lane when none holds the point.
  const std::size_t k = static_cast<std::size_t>(s.lane);
  out.worldNormal = quadEdges({lanePoint(near, k, scale), lanePoint(near, k + 1, scale), lanePoint(far, k, scale), lanePoint(far, k + 1, scale)}).normal;
  return out;
}

}  // namespace kamata::sim
