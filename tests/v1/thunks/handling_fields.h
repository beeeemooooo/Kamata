#pragma once
// Where the members of the handling record (sim/handling_record.h) sit in the original's block: mirrors docs/behaviour/fields-handling.md.
#include <cstdint>

namespace kamata::v1::handling {

inline constexpr std::uint32_t kSpeedCap = 0x04, kBase = 0x08, kResponse = 0x0C, kTimeConstant = 0x10, kLimitFactor = 0x14, kLateralGain = 0x18;
inline constexpr std::uint32_t kBlockBytes = 0x1C;  // the first word (+0x00) is not read by any function of the tree

}  // namespace kamata::v1::handling
