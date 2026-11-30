#pragma once
// Where the status table of the players sits in the original's memory and the offsets inside a record: mirrors docs/behaviour/fields-player-status.md.
// One layout home for the table: the map of sim::PlayerStatus (player_status_map.h), which every thunk of the table reads and writes through,
// takes the base and the stride from here.
#include <cstdint>

namespace kamata::v1::player_status {

inline constexpr std::uint32_t kTableBase = 0x01DE0EF0, kStride = 0x2C;
// Mapped by sim::PlayerStatus: the flags of 0x203DF0, the catch-up flag of 0x205E90 and the slot of 0x2289F8 (docs/behaviour/fields-player-status.md).
inline constexpr std::uint32_t kIndex = 0x00, kFollowing = 0x01, kLevelFlag = 0x02, kBitFlag = 0x03, kCatchUpFlag = 0x04, kRamp = 0x28;
inline constexpr std::uint32_t kSlotFirst = 0x08, kSlotSecond = 0x0C, kSlotSixth = 0x10, kSlotCounter = 0x14, kSlotThird = 0x18, kSlotFourth = 0x1C, kSlotFifth = 0x20,
                               kSlotAmount = 0x24;

constexpr std::uint32_t recordOf(std::uint32_t player) { return kTableBase + kStride * player; }

}  // namespace kamata::v1::player_status
