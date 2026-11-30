#pragma once
// What the game's C maths library (fdlibm-derived) shares between its functions: the mode word that says how errors are reported
// (`_LIB_VERSION`), the code it stores in errno for a domain error, the NaN test (0x2CEE98) and the absolute value (0x2CB2D0). Written
// from the instructions of the game's code; no source text of fdlibm is used. Pure functions.
#include <bit>
#include <cstdint>

#include "core/convert.h"
#include "core/float_bits.h"

namespace kamata::core {

// The values the instructions compare the mode word with are -1, 0 and 2; the game's data holds 1.
enum class MathLibraryMode : std::int32_t { Ieee = -1, Svid = 0, Xopen = 1, Posix = 2 };

inline constexpr std::int32_t kDomainError = 33;  // the code the library stores in errno

// ours: a NaN with fixed bits. The original divides zero by zero in places (a rule event of its arithmetic); the host's result for that
// differs by platform, so the kernels that must return a NaN there return these bits (arithmetic.md 6.9).
inline constexpr std::uint32_t kQuietNanBits = 0x7FC00000u;

// 0x2CEE98: whether the float is a NaN.
inline bool isNan(float value) {
  return (((kExponentMask - (std::bit_cast<std::uint32_t>(value) & ~kSignBit)) >> 31) != 0);
}

// 0x2CB2D0: the sign bit cleared (a NaN keeps its payload).
inline float absolute(float value) { return std::bit_cast<float>(std::bit_cast<std::uint32_t>(value) & ~kSignBit); }

namespace math_detail {
inline constexpr std::uint32_t kHugeBits = 0x7149F2CAu;  // 1e30
inline constexpr std::uint32_t kTinyBits = 0x0DA24260u;  // 1e-30
inline constexpr std::int32_t kScaleBy25 = 25;  // a subnormal is multiplied by 2^25 first
inline constexpr std::uint32_t kTwo25Bits = 0x4C000000u, kTwoMinus25Bits = 0x33000000u;
inline constexpr std::int32_t kFarBeyondRange = 50000;  // the shift that settles an overflow or an underflow without looking at the exponent
inline constexpr std::uint32_t kMinusOneBits = 0xBF800000u;
inline constexpr std::int32_t kSubnormalLimit = 23;  // from this unbiased exponent on a float has no fraction bits left
}  // namespace math_detail

// 0x2CF558: the magnitude of `magnitude` with the sign of `signSource`.
inline float copySign(float magnitude, float signSource) {
  return bitsToFloat((floatToBits(magnitude) & ~kSignBit) | (floatToBits(signSource) & kSignBit));
}

// 0x2CEEC0: x times 2^n. A subnormal is scaled up first; a result beyond the range is huge or tiny times the sign (an overflow is infinity here,
// the largest number on the original's float unit: a difference of the float rules). Zero, infinity and NaN come back as they are (a NaN or
// infinity doubled).
inline float scaleByPowerOfTwo(float x, std::int32_t n) {
  using namespace math_detail;
  std::uint32_t bits = floatToBits(x);
  std::int32_t exponent = exponentField(x);
  if (exponent == 0) {
    if ((bits & ~kSignBit) == 0) return x;
    x = x * bitsToFloat(kTwo25Bits);
    bits = floatToBits(x);
    exponent = exponentField(x) - kScaleBy25;
    if (n < -kFarBeyondRange) return bitsToFloat(kTinyBits) * x;
  }
  if (exponent == kExponentOfInfinity) return x + x;
  exponent = addWrapped(exponent, n);
  const auto withExponent = [&](std::int32_t e) { return bitsToFloat((bits & ~kExponentMask) | (static_cast<std::uint32_t>(e) << kExponentShift)); };
  if (exponent < kExponentOfInfinity) {
    if (0 < exponent) return withExponent(exponent);
    if (-kScaleBy25 < exponent) return withExponent(exponent + kScaleBy25) * bitsToFloat(kTwoMinus25Bits);
    const float limit = bitsToFloat(kFarBeyondRange < n ? kHugeBits : kTinyBits);
    return limit * copySign(limit, x);
  }
  const float huge = bitsToFloat(kHugeBits);
  return huge * copySign(huge, x);
}

// 0x2CB2F0: the largest whole number not above x. (The original raises the inexact flag with `huge + x > 0` before it changes anything; for a
// number below 2^23 in size that is always true, and the flag is not kept here.)
inline float floorFloat(float x) {
  using namespace math_detail;
  const std::uint32_t bits = floatToBits(x);
  const std::int32_t exponent = exponentField(x) - kExponentBias;
  if (kSubnormalLimit <= exponent) return exponent == kExponentOfInfinity - kExponentBias ? x + x : x;
  const bool negative = (bits & kSignBit) != 0;
  if (exponent < 0) return bitsToFloat(negative ? ((bits & ~kSignBit) != 0 ? kMinusOneBits : bits) : 0u);  // -1, -0 or 0
  const std::uint32_t fraction = kFractionMask >> exponent;
  if ((bits & fraction) == 0) return x;
  return bitsToFloat((negative ? bits + (kFractionTopBit >> exponent) : bits) & ~fraction);
}

}  // namespace kamata::core
