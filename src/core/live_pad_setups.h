#pragma once
// The two players' live pad set-ups as the game keeps them: the 0xB8 bytes at `0x1DBFAF0` (two records of 0x5C bytes, docs/behaviour/pads.md 2). The menus' controller pages edit them in place and the races play with them; the
// one name for the block that the menus' context, the host's screens and the race loads pass about.
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::core {

inline constexpr std::size_t kPadSetupRecordBytes = 0x5C;
inline constexpr std::size_t kLivePadSetupBytes = 2 * kPadSetupRecordBytes;
using LivePadSetups = std::array<std::uint8_t, kLivePadSetupBytes>;

}  // namespace kamata::core
