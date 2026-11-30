#pragma once
// The bits of a float, and the names of its fields: what the game's maths library does with a float as an integer. Pure functions.
#include <bit>
#include <cstdint>

namespace kamata::core {

inline constexpr std::uint32_t kSignBit = 0x80000000u;
inline constexpr std::uint32_t kExponentMask = 0x7F800000u;
inline constexpr std::uint32_t kFractionMask = 0x007FFFFFu;
inline constexpr std::uint32_t kFractionTopBit = 0x00800000u;  // the lowest bit of the exponent field, as an increment
inline constexpr std::uint32_t kExponentShift = 23;
inline constexpr std::int32_t kExponentBias = 127;
inline constexpr std::int32_t kExponentOfInfinity = 0xFF;

constexpr float bitsToFloat(std::uint32_t bits) { return std::bit_cast<float>(bits); }
constexpr std::uint32_t floatToBits(float value) { return std::bit_cast<std::uint32_t>(value); }

// The exponent field, from 0 (zero and subnormals) to 0xFF (infinity and NaN).
constexpr std::int32_t exponentField(float value) { return static_cast<std::int32_t>((floatToBits(value) & kExponentMask) >> kExponentShift); }

// Whether `value` is a positive normal power of two (an empty fraction): dividing by it is multiplying by its exact reciprocal.
constexpr bool isPowerOfTwo(float value) {
  const std::uint32_t bits = floatToBits(value);
  const std::int32_t exponent = exponentField(value);
  return (bits & kSignBit) == 0 && (bits & kFractionMask) == 0 && exponent != 0 && exponent != kExponentOfInfinity;
}

}  // namespace kamata::core
