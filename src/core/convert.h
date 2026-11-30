#pragma once
// Float to integer conversion that cannot be undefined behaviour ("ours", plan 6.1; not a PS2 rule): truncation toward zero,
// and a value too large for 32 bits (or Inf or NaN) gives INT32_MAX or INT32_MIN by its sign bit, because a plain
// static_cast out of range is undefined in C++. Inside the range it is the truncation the game does. The out-of-range test
// is on the exponent field, so a value of 2^31 or more saturates.
#include <bit>
#include <cstdint>
#include <limits>

#include "core/float_bits.h"

namespace kamata::core {

inline std::int32_t truncateToInt32(float value) {
  const std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
  constexpr std::uint32_t kFirstSaturating = 0x4E800000u;  // exponent field above this: 2^31 or more
  if ((bits & kExponentMask) > kFirstSaturating)
    return (bits & 0x80000000u) != 0 ? std::numeric_limits<std::int32_t>::min() : std::numeric_limits<std::int32_t>::max();
  return static_cast<std::int32_t>(value);
}

// The game's software conversion (its routine 0x2D2C40, called by its library and by code that converts that way; checked by
// V0 and V1): the same, except that a NaN gives 0 instead of saturating. Code that uses the hardware instruction (cvt.w.s,
// as 0x2118B8 does) is truncateToInt32.
inline std::int32_t softFloatToInt32(float value) {
  return (std::bit_cast<std::uint32_t>(value) & 0x7FFFFFFFu) > 0x7F800000u ? 0 : truncateToInt32(value);
}

// 0x2D2CD0: a float truncated to an unsigned integer (the game's software conversion). V0 checks it on floats of moderate size; the
// edges (zero for a negative one or a NaN, all ones for one of 2^32 or more) are from reading the routine, not measured.
inline std::uint32_t truncateToUint32(float value) {
  if (!(0.0f <= value)) return 0;  // negative and NaN (negative zero gives zero below)
  if (value >= 4294967296.0f) return 0xFFFFFFFFu;
  return static_cast<std::uint32_t>(value);
}

// The console's float divide as the results pages use it (K8 U6): a zero divisor gives the largest finite float of the quotient's sign instead of an infinity or a NaN.
inline float consoleQuotient(float dividend, float divisor) {
  if (divisor != 0.0f) return dividend / divisor;
  return (std::bit_cast<std::uint32_t>(dividend) ^ std::bit_cast<std::uint32_t>(divisor)) >> 31 != 0 ? -std::numeric_limits<float>::max() : std::numeric_limits<float>::max();
}

// Integer addition that wraps as the machine's addu does (signed overflow is undefined in C++).
inline std::int32_t addWrapped(std::int32_t a, std::int32_t b) {
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
}

// And subtraction, as subu does.
inline std::int32_t subtractWrapped(std::int32_t a, std::int32_t b) {
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) - static_cast<std::uint32_t>(b));
}

// And multiplication, as the low word of mult.
inline std::int32_t multiplyWrapped(std::int32_t a, std::int32_t b) {
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b));
}

}  // namespace kamata::core
