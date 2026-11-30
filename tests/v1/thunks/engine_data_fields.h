#pragma once
// Where the members of the engine data record (sim/engine_data_record.h) sit in the original's block: mirrors docs/behaviour/fields-engine-data.md.
#include <cstdint>

namespace kamata::v1::engine_data {

inline constexpr std::uint32_t kTorqueCurve = 0x04, kGearRatios = 0x54, kDriveScale = 0x74, kGearCount = 0x78, kRedline = 0x7C, kIdle = 0x80,
                               kOutputScale = 0x84, kInertia = 0x88, kDrag = 0x8C, kShiftRevs = 0x90, kBrakeGain = 0xB0;
inline constexpr std::uint32_t kBlockBytes = 0xB4;  // up to the brake gain; the first word (+0x00) is not read by any function of the tree

}  // namespace kamata::v1::engine_data
