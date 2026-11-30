#pragma once
// The game's C library arctangent in single precision: atanf (0x2CAF40), the core of atan2f (0x2CD298) and the atan2f the game calls (0x2CBB60), written from
// the instructions of the game's code in the order it does its operations (docs/behaviour/setup-and-seed.md 6.3: the set-up takes the heading of a car on
// the grid from it). The tables are the values in the game's data section (read from the oracle snapshot of `r2b` tick 12000, `tree-r2b-12000/tree.kotr`,
// 0x330D78 to 0x330DC4). Pure functions of values, no host libm.
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/float_bits.h"
#include "core/math_library.h"

namespace kamata::core {

namespace atan_detail {

// atanhi (0x330D78): the arctangent of 0.5, 1, 1.5 and infinity, and atanlo (0x330D88): what the high parts leave out, then the eleven
// coefficients of the polynomial (0x330D98).
inline constexpr std::array<std::uint32_t, 4> kHighBits = {0x3EED6338u, 0x3F490FDAu, 0x3F7B985Eu, 0x3FC90FDAu};
inline constexpr std::array<std::uint32_t, 4> kLowBits = {0x31AC3769u, 0x33222168u, 0x33140FB4u, 0x33A22168u};
inline constexpr std::array<std::uint32_t, 11> kCoefficientBits = {0x3EAAAAABu, 0xBE4CCCCDu, 0x3E124925u, 0xBDE38E38u, 0x3DBA2E6Eu, 0xBD9D8795u,
                                                                  0x3D886B35u, 0xBD6EF16Bu, 0x3D4BDA59u, 0xBD15A221u, 0x3C8569D7u};

inline float high(std::size_t id) { return bitsToFloat(kHighBits[id]); }
inline float low(std::size_t id) { return bitsToFloat(kLowBits[id]); }
inline float coefficient(std::size_t index) { return bitsToFloat(kCoefficientBits[index]); }

// The cuts on the magnitude's bits, in the order the ranges are tried: from 2^34 up the arctangent is the one of infinity; below 7/16 the argument is used
// as it is (below 2^-29 it is the argument itself); then the argument is reduced by one of four formulas: below 11/16, below 19/16, below 39/16, above.
inline constexpr std::uint32_t kTwoTo34Bits = 0x507FFFFFu, kBelowSevenSixteenthsBits = 0x3EDFFFFFu, kTwoToMinus29Bits = 0x30FFFFFFu,
                               kBelowElevenSixteenthsBits = 0x3F2FFFFFu, kBelowNineteenSixteenthsBits = 0x3F97FFFFu,
                               kBelowThirtyNineSixteenthsBits = 0x401BFFFFu;

// atan2f: pi as the float 0x40490FDA (the one below pi) and the part it leaves out (as the game's code adds it back, 0x34222168 is 1.5099580e-7), pi/2 as
// the float 0x3FC90FDB and, for a ratio too large to count, one unit above it; pi/4 and 3 pi/4 as floats.
inline constexpr std::uint32_t kPiBits = 0x40490FDAu, kPiLowBits = 0x34222168u, kHalfPiBits = 0x3FC90FDBu, kHalfPiAndABitBits = 0x3FC90FDCu,
                               kQuarterPiBits = 0x3F490FDBu, kThreeQuartersPiBits = 0x4016CBE4u;

}  // namespace atan_detail

// 0x2CAF40: the arctangent of x.
inline float arctangent(float x) {
  using namespace atan_detail;
  const std::uint32_t bits = floatToBits(x);
  const std::uint32_t magnitude = bits & ~kSignBit;
  const bool negative = static_cast<std::int32_t>(bits) < 0;
  if (magnitude > kTwoTo34Bits) {
    if (magnitude > kExponentMask) return x + x;  // a NaN
    // x is 2^34 or more in magnitude: the arctangent of infinity, with the sign of x
    if (static_cast<std::int32_t>(bits) > 0) return high(3) + low(3);
    return -high(3) - low(3);
  }
  int id = -1;  // which of the four reductions was used; -1: none
  float reduced = x;
  if (magnitude <= kBelowSevenSixteenthsBits) {
    if (magnitude <= kTwoToMinus29Bits && 1.0f < bitsToFloat(math_detail::kHugeBits) + x) return x;  // |x| < 2^-29: the arctangent is x
  } else {
    reduced = absolute(x);
    if (magnitude <= kBelowNineteenSixteenthsBits) {
      if (magnitude <= kBelowElevenSixteenthsBits) {
        id = 0;
        reduced = ((reduced + reduced) - 1.0f) / (reduced + 2.0f);
      } else {
        id = 1;
        reduced = (reduced - 1.0f) / (reduced + 1.0f);
      }
    } else if (magnitude <= kBelowThirtyNineSixteenthsBits) {
      id = 2;
      reduced = (reduced - 1.5f) / (reduced * 1.5f + 1.0f);
    } else {
      id = 3;
      reduced = -1.0f / reduced;
    }
  }
  const float z = reduced * reduced;
  const float w = z * z;
  // The terms, innermost first, each the sum of a coefficient and w times the term inside it; the even and the odd coefficients are two chains.
  const float evenFrom8 = coefficient(8) + w * coefficient(10);
  const float oddFrom7 = coefficient(7) + w * coefficient(9);
  const float evenFrom6 = coefficient(6) + w * evenFrom8;
  const float oddFrom5 = coefficient(5) + w * oddFrom7;
  const float evenFrom4 = coefficient(4) + w * evenFrom6;
  const float oddFrom3 = coefficient(3) + w * oddFrom5;
  const float evenFrom2 = coefficient(2) + w * evenFrom4;
  const float oddFrom1 = coefficient(1) + w * oddFrom3;
  const float odd = w * oddFrom1;
  const float even = z * (coefficient(0) + w * evenFrom2);
  const float sum = even + odd;
  if (id < 0) return reduced - reduced * sum;
  const float result = high(static_cast<std::size_t>(id)) - ((reduced * sum - low(static_cast<std::size_t>(id))) - reduced);
  return negative ? -result : result;
}

// 0x2CD298: the angle of the point (x, y) from the x axis, in [-pi, pi].
inline float arctangent2Core(float y, float x) {
  using namespace atan_detail;
  const std::uint32_t xBits = floatToBits(x), yBits = floatToBits(y);
  const std::uint32_t xMagnitude = xBits & ~kSignBit, yMagnitude = yBits & ~kSignBit;
  if (xMagnitude > kExponentMask || yMagnitude > kExponentMask) return x + y;  // a NaN
  if (xBits == 0x3F800000u) return arctangent(y);                                // x is 1
  // the quadrant: bit 0 the sign of y, bit 1 the sign of x
  const std::uint32_t quadrant = (yBits >> 31) | (static_cast<std::uint32_t>(static_cast<std::int32_t>(xBits) >> 30) & 2u);
  const float pi = bitsToFloat(kPiBits);
  if (yMagnitude == 0) {
    if (quadrant == 2) return pi;
    if (quadrant == 3) return -pi;
    return y;  // quadrants 0 and 1: y, a zero with the sign of y
  }
  const bool yNegative = static_cast<std::int32_t>(yBits) < 0;
  const float halfPi = yNegative ? -bitsToFloat(kHalfPiBits) : bitsToFloat(kHalfPiBits);
  if (xMagnitude == 0) return halfPi;
  if (xMagnitude == kExponentMask) {
    if (yMagnitude == xMagnitude) {
      switch (quadrant) {
        case 0: return bitsToFloat(kQuarterPiBits);
        case 1: return -bitsToFloat(kQuarterPiBits);
        case 2: return bitsToFloat(kThreeQuartersPiBits);
        default: return -bitsToFloat(kThreeQuartersPiBits);
      }
    }
    switch (quadrant) {
      case 0: return 0.0f;
      case 1: return bitsToFloat(kSignBit);  // minus zero
      case 2: return pi;
      default: return -pi;
    }
  }
  if (yMagnitude == kExponentMask) return halfPi;
  const std::int32_t exponentDifference = static_cast<std::int32_t>(yMagnitude - xMagnitude) >> kExponentShift;
  float z;
  if (exponentDifference > 60) z = bitsToFloat(kHalfPiAndABitBits);                              // the ratio is too large to count
  else if (static_cast<std::int32_t>(xBits) < 0 && exponentDifference < -60) z = 0.0f;           // and too small
  else z = arctangent(absolute(y / x));
  const float piLow = bitsToFloat(kPiLowBits);
  switch (quadrant) {
    case 0: return z;
    case 1: return bitsToFloat(floatToBits(z) ^ kSignBit);
    case 2: return pi - (z - piLow);
    default: return (z - piLow) - pi;
  }
}

struct CheckedAngle {
  float value;
  std::int32_t errorCode;  // 0, or what the library stores in errno
};

// 0x2CBB60: `atan2f`, the arctangent of y over x as the game calls it. In any mode but `Ieee`, a NaN gives the core's result and (0, 0) is a domain error:
// the result is zero (the double the library returns, narrowed) and errno is set to the domain error (the user handler 0x2CEAB8, which the POSIX mode
// skips, always reports "not handled"). In the `Ieee` mode the core's result is returned as it is.
inline CheckedAngle arctangent2(float y, float x, MathLibraryMode mode) {
  const float z = arctangent2Core(y, x);
  if (mode == MathLibraryMode::Ieee || isNan(x) || isNan(y)) return {z, 0};
  if (x == 0.0f && y == 0.0f) return {0.0f, kDomainError};
  return {z, 0};
}

}  // namespace kamata::core
