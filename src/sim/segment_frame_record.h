#pragma once
// The frame of the course segment a position is in (0x20B4F8): the original passes it by address, it sits at +0x880 of the work record, and it has a
// caller outside the update tree (0x200518, with a block of its own). The contact with the course edge (0x20B850) puts the position, the segment to start from
// and the key in it and reads the depths and the normals; 0x20B4F8 makes the frame (segment_frame_stage.h) and leaves the quad of the segment and the
// view in it. Where each member sits in the block is the field map in tests/v1/thunks/frame_map.h.
#include <cstdint>

#include "core/vec4.h"

namespace kamata::sim {

struct SegmentFrameRecord {
  core::Vec4 position;         // the point to make the frame for (State: the contact puts a wheel point here)
  float depthForward;          // how far the point is along the frame's forward side (Output of 0x20B4F8: the z of `anchor`)
  float depthBackward;         // and along its backward side (Output; the side the frame was not made for keeps the last value)
  std::int32_t segment;        // the segment to search from (State)
  float key;                   // its sign says which way round the frame is made (State: the car's lateral position)
  std::int32_t segmentFound;   // the segment the search found
  std::int32_t segmentNext;    // the one after it
  std::int32_t cornerFirst, cornerSecond;  // the marked corner of each end point of the segment (kept from the last time when nothing is marked)
  core::Vec4 point0, point1, point2, point3;  // the quad of the segment (0x20B270), two of its points moved by the widening
  core::Vec4 startFirst, startSecond;         // the start points of the two segments (x, y, z written; w kept)
  core::Vec4 widening;         // the quad's normal scaled by ten
  core::Vec4 normalForward;    // the new normal when made forwards (Output), its w the horizontal length
  core::Vec4 normalBackward;   // and when made backwards (Output)
  core::Vec4 firstEdge, secondEdge;           // the edges of the moved points
  std::uint32_t lastCornerX, lastCornerY, lastCornerZ;  // the integers of the quad's last corner (0x20B270 leaves them)
  std::uint32_t fourthLane;    // the word after them, which the integer vector of the next quad takes as its fourth lane
  core::Vec4 anchor;           // the first point through the view matrix
  core::Mat4 matrix;           // the view of the new normal from the position
};

}  // namespace kamata::sim
