#pragma once
// The game's single-precision square root: its fdlibm-derived `__ieee754_sqrtf` (0x2CD978, an integer algorithm that returns the
// correctly rounded root) and the `sqrtf` wrapper around it (0x2CBC88) that reports a negative argument through the maths library's
// error convention (math_library.h). Written from the instructions of those functions; no source text of fdlibm is used. Kept in
// integers, as the original is, so no host library decides the result. Pure functions.
#include <bit>
#include <cstdint>

#include "core/double_math.h"
#include "core/math_library.h"

namespace kamata::core {

namespace square_root_detail {
constexpr std::uint32_t kMagnitudeMask = 0x7FFFFFFFu;
constexpr std::uint32_t kMantissaMask = 0x007FFFFFu;
constexpr std::uint32_t kImplicitBit = 0x00800000u;
constexpr std::int32_t kBias = 127;
}  // namespace square_root_detail

// 0x2CD978: the square root. A NaN or an infinity gives x * x + x; a zero gives itself; a negative number gives a NaN (ours: fixed bits, `kQuietNanBits`).
inline float squareRoot(float value) {
  using namespace square_root_detail;
  std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
  if ((bits & kExponentMask) == kExponentMask) return value * value + value;
  if (static_cast<std::int32_t>(bits) <= 0) {
    if ((bits & kMagnitudeMask) == 0) return value;
    return std::bit_cast<float>(kQuietNanBits);  // the original divides zero by zero
  }
  std::int32_t exponent = static_cast<std::int32_t>(bits) >> 23;
  if (exponent == 0) {  // a denormal: shift the mantissa up to its leading bit
    std::int32_t shifts = 0;
    for (; (bits & kImplicitBit) == 0; bits <<= 1) ++shifts;
    exponent = 1 - shifts;
  }
  exponent -= kBias;
  std::uint32_t mantissa = (bits & kMantissaMask) | kImplicitBit;
  if ((exponent & 1) != 0) mantissa += mantissa;
  exponent >>= 1;
  mantissa += mantissa;
  std::uint32_t root = 0, sum = 0, bit = 0x01000000u;
  while (bit != 0) {
    const std::uint32_t trial = sum + bit;
    if (trial <= mantissa) {
      sum = trial + bit;
      mantissa -= trial;
      root += bit;
    }
    mantissa += mantissa;
    bit >>= 1;
  }
  if (mantissa != 0) root += root & 1u;  // round to nearest even
  const std::uint32_t result = (root >> 1) + 0x3F000000u + (static_cast<std::uint32_t>(exponent) << 23);
  return std::bit_cast<float>(result);
}

struct CheckedRoot {
  float value;
  std::int32_t errorCode;  // 0, or what the library stores in errno
};

// 0x2CBC88: `sqrtf`. A negative argument (not a NaN) is a domain error: the result is the library's error value (`errorValue`, a
// double: zero in mode 0, the game's constant otherwise, narrowed to a float) and errno is set to the domain error (the user
// handler 0x2CEAB8, which the POSIX mode skips, always reports "not handled").
inline CheckedRoot checkedSquareRoot(float value, MathLibraryMode mode, double errorValue) {
  const float root = squareRoot(value);
  if (mode == MathLibraryMode::Ieee || isNan(value) || !(value < 0.0f)) return {root, 0};
  const double returned = mode == MathLibraryMode::Svid ? 0.0 : errorValue;
  return {narrow(returned), kDomainError};
}

}  // namespace kamata::core
