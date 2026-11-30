#pragma once
// The pad pointers: a word for each player at 0x01DC0BC0 + 4 * player, which 0x2160A0 points at the word the input mode says and the
// autopilot (0x211388) at the car's own pad word; 0x211500 and 0x211778 read it (docs/behaviour/fields-car.md, globals).
#include <cstdint>

namespace kamata::v1 {

inline constexpr std::uint32_t kPadSlotBase = 0x1DC0BC0;

inline std::uint32_t padSlotAddress(std::uint32_t player) { return kPadSlotBase + 4 * player; }

// The word for each player at 0x01DC0BF4 + 4 * player that holds the address of the player's recording buffer (halfwords, one for each frame). The buffer is the
// recorder's and the address is the game's: the state holds neither (a recorded word is an event, a recording slot a frame), the tests read the word from the image.
inline constexpr std::uint32_t kRecordingBufferBase = 0x1DC0BF4;

inline std::uint32_t recordingBufferWord(std::uint32_t player) { return kRecordingBufferBase + 4 * player; }

}  // namespace kamata::v1
