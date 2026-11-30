#pragma once
// The course's records in the guest's memory, named once (K2 register row on the course node record): the node (the vector at 0x40 * i of the table the pointer
// at gp - 0x591C names, with its six lane-point entries), the segment record (0x28 bytes a node, the table at gp - 0x5920) and the lane record (0x20 bytes a
// node, the table the word at 0x1DC0058 names). The words have one name each, the fields of `sim::CourseSegment`, `sim::CourseLane` and `sim::CourseNode`; the
// thunks and the test loader read the course through these offsets and nowhere else.
#include <cstdint>

namespace kamata::v1::course_layout {

namespace node {
inline constexpr std::uint32_t kStride = 0x40;
inline constexpr std::uint32_t kPoint = 0;           // the vector
inline constexpr std::uint32_t kLanePoints = 0x10;   // six entries: three halfword offsets and a halfword of flags
inline constexpr std::uint32_t kLanePointStride = 8;
inline constexpr std::uint32_t kLanePointFlags = 6;  // in an entry
}  // namespace node

namespace segment {
inline constexpr std::uint32_t kStride = 0x28;
inline constexpr std::uint32_t kLengthWord = 0x0;  // the length that moves a car's key (0x20C358)
inline constexpr std::uint32_t kRoadAngle = 0x4;   // 0x203A80
inline constexpr std::uint32_t kLeftWidth = 0x8, kRightWidth = 0xC;
inline constexpr std::uint32_t kLeftRoom = 0x10, kRightRoom = 0x14;  // the room on the side of a negative and of a positive z
inline constexpr std::uint32_t kAngle = 0x18, kLength = 0x1C, kTaper = 0x20;
}  // namespace segment

namespace lane {
inline constexpr std::uint32_t kStride = 0x20;
inline constexpr std::uint32_t kShift = 0x0;  // three halfwords
inline constexpr std::uint32_t kAngle = 0x8, kBase = 0xC, kFactor = 0x10, kCenter = 0x14, kLeft = 0x18, kRight = 0x1C;
}  // namespace lane

}  // namespace kamata::v1::course_layout
