#pragma once
// 0x20B270 over the segment-frame record (segment_frame_record.h): the quad of the corners the record names, as quad_frame.h makes it. It reads the offsets
// of the two end points of the segment (`startFirst`, `startSecond`) and the word that is the integer vector's fourth lane (`fourthLane`) from the record and
// leaves the quad's four points in `point0` to `point3`, its normal where 0x20B4F8 later keeps the widening (`widening`), its two edges in `firstEdge` and
// `secondEdge` and the integers of the last corner in `lastCornerX` to `lastCornerZ`; 0x20B4F8 then overwrites what it makes anew (segment_frame_stage.h).
#include <array>
#include <cstdint>

#include "sim/quad_frame.h"
#include "sim/segment_frame_record.h"

namespace kamata::sim {

using QuadCorners = std::array<std::array<std::int32_t, 3>, 4>;

// The stores of the points, the normal and the edges exist for the thunk of 0x20B270, whose record is the original's; 0x20B4F8 overwrites them. `corners` are the sign-extended integers of the four corners, `scale` the game's scale of them.
inline QuadFrame stepQuadFrame(SegmentFrameRecord& frame, const QuadCorners& corners, float scale) {
  QuadFrameInputs in{};
  in.corners = corners;
  in.fourthLane = static_cast<std::int32_t>(frame.fourthLane);
  in.firstOffset = frame.startFirst;
  in.secondOffset = frame.startSecond;
  in.scale = scale;
  const QuadFrame quad = makeQuadFrame(in);
  frame.point0 = quad.points[0];
  frame.point1 = quad.points[1];
  frame.point2 = quad.points[2];
  frame.point3 = quad.points[3];
  frame.widening = quad.normal;
  frame.firstEdge = quad.firstEdge;
  frame.secondEdge = quad.secondEdge;
  frame.lastCornerX = static_cast<std::uint32_t>(corners[3][0]);
  frame.lastCornerY = static_cast<std::uint32_t>(corners[3][1]);
  frame.lastCornerZ = static_cast<std::uint32_t>(corners[3][2]);
  return quad;
}

}  // namespace kamata::sim
