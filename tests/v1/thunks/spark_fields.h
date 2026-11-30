#pragma once
// The spark table in guest memory, in one place (docs/behaviour/fields-spark.md 1). Offsets are in bytes. Eight slots of 0x18D0 bytes from
// 0x01D9CAB0; a slot holds a head of four bytes, the life bytes of its 96 places, four tables of 96 vectors and the launched flag of each place.
// The game's constants a spark reads are floats of the data section, addressed from gp.
#include <cstdint>

namespace kamata::v1::spark {

inline constexpr std::uint32_t kTable = 0x1D9CAB0;
inline constexpr std::uint32_t kSlotStride = 0x18D0;
inline constexpr std::uint32_t kTableBytes = 8 * kSlotStride;

// In a slot.
inline constexpr std::uint32_t kInUse = 0x00;         // 0x2A2CA0 looks for a slot with 0 here
inline constexpr std::uint32_t kClearedOne = 0x01;    // cleared by a burst; nothing in the tree reads it
inline constexpr std::uint32_t kLaunched = 0x02;      // sparks launched: 72 after a burst
inline constexpr std::uint32_t kClearedThree = 0x03;  // as +1
inline constexpr std::uint32_t kLife = 0x04;          // 96 bytes
inline constexpr std::uint32_t kPathFar = 0x70;       // 96 vectors
inline constexpr std::uint32_t kPathNear = 0x670;
inline constexpr std::uint32_t kPosition = 0xC70;
inline constexpr std::uint32_t kVelocity = 0x1270;
inline constexpr std::uint32_t kLaunchedFlag = 0x1870;  // 96 bytes

// gp - these: the divisors of the sideways and of the vertical draws and what the vertical draw is reduced by.
inline constexpr std::uint32_t kSidewaysDivisorFromGp = 0x6CA0;
inline constexpr std::uint32_t kVerticalDivisorFromGp = 0x6C9C;
inline constexpr std::uint32_t kVerticalOffsetFromGp = 0x6C98;

inline constexpr std::uint32_t slotAddress(std::uint32_t slot) { return kTable + slot * kSlotStride; }

}  // namespace kamata::v1::spark
