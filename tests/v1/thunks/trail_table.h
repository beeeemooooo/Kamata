#pragma once
// The game's trail table (the levels the fade of the light trails steps, 0x229168; sim/trail_fade_stage.h): per view 0x2800 bytes, per slot 0x280, per channel a
// byte at +0x40 (eight levels 0x50 apart) and a flag at +0x43. Named once, for the thunk and the codec.
#include <cstdint>

namespace kamata::v1::trail_table {
inline constexpr std::uint32_t kBase = 0x1DE1440, kViewStride = 0x2800, kSlotStride = 0x280, kLevelStride = 0x50, kFirstLevel = 0x40, kFirstFlag = 0x43;
}  // namespace kamata::v1::trail_table
