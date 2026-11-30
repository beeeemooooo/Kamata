#pragma once
// The course as the aim stages of src/sim/aim_stage.h ask for it, read from guest memory when asked: the table point of a node (the table the pointer at
// gp - 0x591C names, 0x40 bytes a node), its record (the table at gp - 0x5920, 0x28 bytes: segment_record.h) and its lane record (0x20 bytes, three
// halfwords, the widths at +0x18 and +0x1C: driver_globals.h). And the height below a point, which the original gets from 0x20ACE8
// through the registry with the point in a frame of the thunk's own on the guest stack.
#include <bit>

#include "driver_globals.h"
#include "segment_record.h"
#include "sim/course_aim.h"
#include "sim/segment.h"

namespace kamata::v1 {

namespace aim_course {
inline constexpr std::uint32_t kGroundFunction = 0x20ACE8;
inline constexpr std::uint32_t kFrameBytes = 0x20;  // the point (16 bytes) and the function's second vector (16)
}  // namespace aim_course

class GuestCourse {
 public:
  explicit GuestCourse(Call& call) : call_(call) {}

  core::Vec4 point(std::int32_t node) const {
    const std::uint32_t at = segmentStartAddress(call_, static_cast<std::uint32_t>(node));
    return {call_.readFloat(at), call_.readFloat(at + 4), call_.readFloat(at + 8), 0.0f};
  }
  sim::SegmentRecord segment(std::int32_t node) const { return readSegmentRecord(call_, static_cast<std::uint32_t>(node)); }
  sim::LaneShift laneShift(std::int32_t node) const {
    const std::uint32_t lane = laneRecord(node);
    const std::uint32_t shift = lane + course_layout::lane::kShift;
    return {static_cast<std::int16_t>(call_.readU16(shift)), static_cast<std::int16_t>(call_.readU16(shift + 2)), static_cast<std::int16_t>(call_.readU16(shift + 4))};
  }
  sim::NodeRoom laneRoom(std::int32_t node) const {
    const std::uint32_t lane = laneRecord(node);
    return {call_.readFloat(lane + course_layout::lane::kLeft), call_.readFloat(lane + course_layout::lane::kRight)};
  }

 private:
  std::uint32_t laneRecord(std::int32_t node) const { return globals::laneRecord(call_, node); }
  Call& call_;
};

// The height below `probe` as 0x20ACE8 gives it: the point goes to a frame of the thunk's own on the guest stack, with the vector (0, 1, 0, 1) the original
// sets beside it for the function's second argument; the callee's frames are below it. `flushCar` stores what the stage has changed in the records in
// flight before the call and `reloadCar` reads them again after it (simstate 7.3).
template <class Flush, class Reload>
float groundHeightBelow(Call& call, const core::Vec4& probe, Flush&& flushCar, Reload&& reloadCar) {
  flushCar();
  call.pushFrame(aim_course::kFrameBytes);
  const std::uint32_t frame = call.stackPointer();
  const float point[4] = {probe.x, probe.y, probe.z, probe.w};
  const float unit[4] = {0.0f, 1.0f, 0.0f, 1.0f};
  for (std::uint32_t i = 0; i < 4; ++i) {
    call.writeU32(frame + 4 * i, std::bit_cast<std::uint32_t>(point[i]));
    call.writeU32(frame + 0x10 + 4 * i, std::bit_cast<std::uint32_t>(unit[i]));
  }
  call.setArgument(0, frame + 0x10);
  call.setArgument(1, frame);
  call.call(aim_course::kGroundFunction);
  call.popFrame(aim_course::kFrameBytes);
  const float height = call.floatRegister(0);
  reloadCar();
  return height;
}

}  // namespace kamata::v1
