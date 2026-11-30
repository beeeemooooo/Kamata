#pragma once
// What the stage of 0x20B4F8 (sim/segment_frame_stage.h) reads of the course in guest memory: the start of a segment, and the flags and the three offsets of
// one of the corner entries of its node (the entries run across the road, 8 bytes from +0x10: segment_record.h).
#include <array>
#include <cstdint>

#include "course_globals.h"
#include "segment_record.h"
#include "sim/segment_frame_stage.h"

namespace kamata::v1 {

namespace frame {
inline constexpr std::uint32_t kQuadScaleFromGp = 0x7B40;  // the scale of the quad's corners
}  // namespace frame

class GuestFrameCourse {
 public:
  explicit GuestFrameCourse(Call& call) : call_(call) {}

  core::Vec4 startOf(std::int32_t segment) const { return segmentStart(call_, static_cast<std::uint32_t>(segment)); }
  std::uint16_t markOf(std::int32_t segment, std::uint32_t entry) const { return cornerMark(call_, nodeAddress(segment), entry); }
  std::array<std::int32_t, 3> cornerOf(std::int32_t segment, std::uint32_t entry) const { return readEdgeOffset(call_, nodeEntryAddress(nodeAddress(segment), entry)); }

 private:
  std::uint32_t nodeAddress(std::int32_t segment) const { return segmentStartAddress(call_, static_cast<std::uint32_t>(segment)); }
  Call& call_;
};

inline sim::FrameWorld frameWorld(Call& call) { return {globals::nodeCount(call), call.readFloat(call.globalPointer() - frame::kQuadScaleFromGp)}; }

}  // namespace kamata::v1
