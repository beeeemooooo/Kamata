#pragma once
// The game's world words that the update's glue reads, in one place (absolute guest addresses; docs/behaviour/fields-car.md, the section on
// the update of the cars). The course record and the world record are neighbours: the world record starts 0x450 after the course record.
#include <cstdint>

namespace kamata::v1::world {

inline constexpr std::uint32_t kCourse = 0x1DBFCE0;     // +0x34 cars the ring visits, +0xAC and +0xB0 counts of the two lists, +0x38 and +0x40 the lists, +0x10 a word the countdown compares
inline constexpr std::uint32_t kWorld = 0x1DC0130;      // +0x10 the mode, +0x8E4 a count, +0xA04 the countdown slots, +0xA0C the beep flag, +0xA54 the ring's cars, +0xA8C its cursor, +0xAA0 the rumble's gate, +0xAA8 the pad channel's block word
inline constexpr std::uint32_t kSurfaceWord = 0x1DBFCF8;  // the course's surface word (the race's third word)
inline constexpr std::uint32_t kMode = kWorld + 0x10;   // 0x01DC0140: the game's mode word (2 or 3 while racing)
inline constexpr std::uint32_t kWorkRecordBytes = 0xB50;  // what the per-car update clears of the work record (the global at gp - 0x5928)

}  // namespace kamata::v1::world
