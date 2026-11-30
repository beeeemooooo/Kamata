#pragma once
// Where the members of the pad record (sim/pad_record.h) sit in the original's block: mirrors docs/behaviour/fields-pad.md. The pads are a table of
// 0x90-byte records from 0x368380, one for each player.
#include <cstdint>

namespace kamata::v1::pad {

inline constexpr std::uint32_t kTableBase = 0x368380, kStride = 0x90;
inline constexpr std::uint32_t kKind = 0x0C, kConnection = 0x10, kScheme = 0x14, kButtons = 0x1C, kLastButtons = 0x1E, kPressedButtons = 0x20,
                               kAnalog = 0x28, kChannelSmall = 0x3A, kChannelPeak = 0x3B, kVibrationReady = 0x42, kChannelMode = 0x52, kChannelFirstCount = 0x56, kChannelSecondCount = 0x5A,
                               kChannelThirdCount = 0x60, kOutputStrength = 0x75, kWheel = 0x76, kOutputEnabled = 0x7A, kOutputKind = 0x7C,
                               kThrottleSignal = 0x8C, kBrakeSignal = 0x8D;

constexpr std::uint32_t recordOf(std::uint32_t player) { return kTableBase + kStride * player; }

}  // namespace kamata::v1::pad
