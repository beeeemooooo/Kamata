#pragma once
// The pad word the game's cars are driven by, the same layout for a player and for a computer driver: two pedal levels of three bits
// each, the throttle in bits 8 to 10 and the brake in bits 11 to 13 (assumed from what the code does with them: a car that crawls
// is given full throttle and no brake, a car that is too fast full brake). The other bits are buttons (gearbox.h reads two).
#include <cstdint>

namespace kamata::sim {

inline constexpr std::uint32_t kLevelMask = 7;
inline constexpr std::uint32_t kMaxLevel = 7;
inline constexpr unsigned kThrottleShift = 8;
inline constexpr unsigned kBrakeShift = 11;
inline constexpr std::uint32_t kThrottleBits = kLevelMask << kThrottleShift;  // 0x700
inline constexpr std::uint32_t kBrakeBits = kLevelMask << kBrakeShift;        // 0x3800
inline constexpr std::uint32_t kPedalBits = kThrottleBits | kBrakeBits;

inline std::uint32_t throttleLevel(std::uint32_t word) { return (word >> kThrottleShift) & kLevelMask; }
inline std::uint32_t brakeLevel(std::uint32_t word) { return (word >> kBrakeShift) & kLevelMask; }
inline std::uint32_t withThrottleLevel(std::uint32_t word, std::uint32_t level) {
  return (word & ~kThrottleBits) | ((level & kLevelMask) << kThrottleShift);
}
inline std::uint32_t withBrakeLevel(std::uint32_t word, std::uint32_t level) {
  return (word & ~kBrakeBits) | ((level & kLevelMask) << kBrakeShift);
}

}  // namespace kamata::sim
