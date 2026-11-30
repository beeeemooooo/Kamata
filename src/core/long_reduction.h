#pragma once
// The reduction of a large float argument by pi/2 (the game's `__kernel_rem_pio2f`, 0x2CDC30): the argument, cut into pieces of 8 bits, is
// multiplied by 2/pi held to 198 bytes, and what is left after the whole quadrants is added up in pieces of pi/2. Written from the
// instructions of the game's code (the names are ours); no source text is used. `longReduction` is a pure function of its arguments.
//
// The three tables are mathematical constants, checked two ways when they were entered: they equal the game's static data (0x331120, 0x331518
// and 0x331508 in the disc image) and they equal 2/pi and pi/2 computed in integers (the bytes of 2/pi; pi/2 cut into pieces of 8 bits from
// 2^0; the count of pieces of 2/pi the reduction starts with for each precision).
//
// Valid for one to three pieces of the argument and a precision of 0 to 2 (the game's call is three pieces and precision 2). The work
// arrays hold 20 values; the original does not check that and neither does this (an assertion in a debug build). Assumed: a float argument
// cannot reach the limit.
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/convert.h"
#include "core/float_bits.h"
#include "core/math_library.h"

namespace kamata::core {

// The bytes of 2/pi, one per integer, as the game's table holds them.
inline constexpr std::array<std::int32_t, 198> kTwoOverPi = {
    0xA2, 0xF9, 0x83, 0x6E, 0x4E, 0x44, 0x15, 0x29, 0xFC, 0x27, 0x57, 0xD1, 0xF5, 0x34, 0xDD, 0xC0, 0xDB, 0x62, 0x95, 0x99, 0x3C, 0x43, 0x90, 0x41,
    0xFE, 0x51, 0x63, 0xAB, 0xDE, 0xBB, 0xC5, 0x61, 0xB7, 0x24, 0x6E, 0x3A, 0x42, 0x4D, 0xD2, 0xE0, 0x06, 0x49, 0x2E, 0xEA, 0x09, 0xD1, 0x92, 0x1C,
    0xFE, 0x1D, 0xEB, 0x1C, 0xB1, 0x29, 0xA7, 0x3E, 0xE8, 0x82, 0x35, 0xF5, 0x2E, 0xBB, 0x44, 0x84, 0xE9, 0x9C, 0x70, 0x26, 0xB4, 0x5F, 0x7E, 0x41,
    0x39, 0x91, 0xD6, 0x39, 0x83, 0x53, 0x39, 0xF4, 0x9C, 0x84, 0x5F, 0x8B, 0xBD, 0xF9, 0x28, 0x3B, 0x1F, 0xF8, 0x97, 0xFF, 0xDE, 0x05, 0x98, 0x0F,
    0xEF, 0x2F, 0x11, 0x8B, 0x5A, 0x0A, 0x6D, 0x1F, 0x6D, 0x36, 0x7E, 0xCF, 0x27, 0xCB, 0x09, 0xB7, 0x4F, 0x46, 0x3F, 0x66, 0x9E, 0x5F, 0xEA, 0x2D,
    0x75, 0x27, 0xBA, 0xC7, 0xEB, 0xE5, 0xF1, 0x7B, 0x3D, 0x07, 0x39, 0xF7, 0x8A, 0x52, 0x92, 0xEA, 0x6B, 0xFB, 0x5F, 0xB1, 0x1F, 0x8D, 0x5D, 0x08,
    0x56, 0x03, 0x30, 0x46, 0xFC, 0x7B, 0x6B, 0xAB, 0xF0, 0xCF, 0xBC, 0x20, 0x9A, 0xF4, 0x36, 0x1D, 0xA9, 0xE3, 0x91, 0x61, 0x5E, 0xE6, 0x1B, 0x08,
    0x65, 0x99, 0x85, 0x5F, 0x14, 0xA0, 0x68, 0x40, 0x8D, 0xFF, 0xD8, 0x80, 0x4D, 0x73, 0x27, 0x31, 0x06, 0x06, 0x15, 0x56, 0xCA, 0x73, 0xA8, 0xC9,
    0x60, 0xE2, 0x7B, 0xC0, 0x8C, 0x6B,
};

// How many pieces of 2/pi the reduction starts with, by precision.
inline constexpr std::array<std::int32_t, 3> kInitialTerms = {4, 7, 9};

// pi/2 in pieces of 8 bits, the first from 2^0.
inline constexpr std::array<float, 11> kPio2Pieces = {bitsToFloat(0x3FC90000u), bitsToFloat(0x39F00000u), bitsToFloat(0x37DA0000u), bitsToFloat(0x33A20000u),
                                                      bitsToFloat(0x2E840000u), bitsToFloat(0x2B500000u), bitsToFloat(0x27C20000u), bitsToFloat(0x22D00000u),
                                                      bitsToFloat(0x1FC40000u), bitsToFloat(0x1BC60000u), bitsToFloat(0x17440000u)};

inline constexpr std::int32_t kMostPieces = 3;  // pieces of the argument
inline constexpr float kPieceScale = 256.0f;    // a piece is below this; the next piece is the rest times this
inline constexpr std::int32_t kHighestPrecision = 2;

// The quadrant (the count of quarter turns modulo 8) and the remainder: one float for precision 0, two for 1 and 2 (the second holds what the
// first lost).
struct LongReduction {
  std::int32_t quadrant;
  std::array<float, 2> remainder;
};

namespace long_reduction_detail {

inline constexpr std::size_t kWorkSize = 20;
inline constexpr std::int32_t kPieceBits = 8;
inline constexpr std::int32_t kPieceRange = 1 << kPieceBits;  // a piece is below this
inline constexpr float kPieceScaleInverse = 0.00390625f;
inline constexpr std::int32_t kQuadrantMask = 7;
inline constexpr float kQuadrantCycle = 8.0f, kEighth = 0.125f, kHalf = 0.5f;
inline constexpr std::int32_t kLeadingBits = 3;  // the exponent the first piece of the argument is scaled by, less these, picks the first piece of 2/pi

using FloatWork = std::array<float, kWorkSize>;
using IntWork = std::array<std::int32_t, kWorkSize>;

// Where the remainder lies against half a quadrant: below it, above it by the whole bytes, above it by the fraction left over.
enum class Half : std::int32_t { Below = 0, ByBytes = 1, ByFraction = 2 };

// The terms of the product (argument times 2/pi): `products` are the sums of the argument's pieces times pieces of 2/pi, `digits` the same cut
// into bytes, `termCount` how many terms are in use and `binaryPoint` where the fraction starts in the last of them.
struct Terms {
  FloatWork tablePieces{}, products{}, contributions{};
  IntWork digits{};
  std::int32_t termCount = 0;
  std::int32_t binaryPoint = 0;
};

// An element of a work array (the index is in range for any float argument).
template <typename Array>
inline auto& element(Array& array, std::int32_t i) {
  assert(0 <= i && static_cast<std::size_t>(i) < kWorkSize);
  return array[static_cast<std::size_t>(i)];
}

// A float for each piece of 2/pi, from `first` on; zero before the table starts.
inline void fillPieces(FloatWork& pieces, std::int32_t first, std::int32_t last, std::span<const std::int32_t> twoOverPi) {
  for (std::int32_t i = 0, j = first; i <= last; ++i, ++j) element(pieces, i) = j < 0 ? 0.0f : static_cast<float>(twoOverPi[static_cast<std::size_t>(j)]);
}

// The sum of the argument's pieces times the pieces of 2/pi that line up with term `i`.
inline float product(std::span<const float> x, const FloatWork& tablePieces, std::int32_t i) {
  const std::int32_t last = static_cast<std::int32_t>(x.size()) - 1;
  float sum = 0.0f;
  for (std::int32_t j = 0; j <= last; ++j) sum += x[static_cast<std::size_t>(j)] * element(tablePieces, last + i - j);
  return sum;
}

// A float cut into its whole bytes (above 256) and the rest below 256.
struct ByteSplit {
  float whole;
  std::int32_t low;
};

inline ByteSplit splitByte(float value) {
  const float whole = static_cast<float>(softFloatToInt32(kPieceScaleInverse * value));
  return {whole, softFloatToInt32(value - kPieceScale * whole)};
}

// The first term into bytes, the rest folded into the next, down to the last: the digits are the product from the top, `fraction` what is left.
inline float digitsOfProduct(Terms& terms) {
  float fraction = element(terms.products, terms.termCount);
  for (std::int32_t i = 0, j = terms.termCount; 0 < j; ++i, --j) {
    const ByteSplit split = splitByte(fraction);
    element(terms.digits, i) = split.low;
    fraction = element(terms.products, j - 1) + split.whole;
  }
  return fraction;
}

struct Quadrants {
  float fraction;
  std::int32_t count;
  Half half;
};

// The whole quadrants out of the fraction (modulo 8) and, from the last digit, whether what remains is past half a quadrant.
inline Quadrants takeQuadrants(Terms& terms, float fraction) {
  fraction = scaleByPowerOfTwo(fraction, terms.binaryPoint);
  fraction -= kQuadrantCycle * floorFloat(fraction * kEighth);
  std::int32_t count = softFloatToInt32(fraction);
  fraction -= static_cast<float>(count);
  Half half = Half::Below;
  std::int32_t& last = element(terms.digits, terms.termCount - 1);
  if (0 < terms.binaryPoint) {
    const std::int32_t whole = last >> (kPieceBits - terms.binaryPoint);
    count += whole;
    last -= whole << (kPieceBits - terms.binaryPoint);
    half = static_cast<Half>(last >> (kPieceBits - 1 - terms.binaryPoint));
  } else if (terms.binaryPoint == 0) {
    half = static_cast<Half>(last >> kPieceBits);
  } else if (kHalf <= fraction) {
    half = Half::ByFraction;
  }
  return {fraction, count, half};
}

// Past half a quadrant the remainder is taken from the next quadrant: the digits become their complement and the fraction one minus itself.
inline void takeComplement(Terms& terms, Quadrants& quadrants) {
  quadrants.count += 1;
  bool carry = false;
  for (std::int32_t i = 0; i < terms.termCount; ++i) {
    const std::int32_t digit = element(terms.digits, i);
    if (carry) {
      element(terms.digits, i) = kPieceRange - 1 - digit;
    } else if (digit != 0) {
      carry = true;
      element(terms.digits, i) = kPieceRange - digit;
    }
  }
  // the last digit keeps the bits below the quadrant's (a binary point of 1 or 2; above that the original does nothing)
  if (0 < terms.binaryPoint && terms.binaryPoint <= 2) element(terms.digits, terms.termCount - 1) &= (1 << (kPieceBits - terms.binaryPoint)) - 1;
  if (quadrants.half == Half::ByFraction) {
    quadrants.fraction = 1.0f - quadrants.fraction;
    if (carry) quadrants.fraction -= scaleByPowerOfTwo(1.0f, terms.binaryPoint);
  }
}

// When the fraction is zero and no byte beyond the initial terms is set, every digit that matters cancelled: more pieces of 2/pi are added
// (as many as the zero terms at the top of the initial ones), and the reduction is done again.
inline bool addTermsIfCancelled(Terms& terms, float fraction, std::span<const float> x, std::int32_t tableOffset, std::int32_t initialTerms,
                                std::span<const std::int32_t> twoOverPi) {
  if (fraction != 0.0f) return false;
  std::int32_t any = 0;
  for (std::int32_t i = terms.termCount - 1; initialTerms <= i; --i) any |= element(terms.digits, i);
  if (any != 0) return false;
  std::int32_t more = 1;
  while (element(terms.digits, initialTerms - more) == 0) ++more;
  const std::int32_t lastPiece = static_cast<std::int32_t>(x.size()) - 1;
  for (std::int32_t i = terms.termCount + 1; i <= terms.termCount + more; ++i) {
    element(terms.tablePieces, lastPiece + i) = static_cast<float>(twoOverPi[static_cast<std::size_t>(tableOffset + i)]);
    element(terms.products, i) = product(x, terms.tablePieces, i);
  }
  terms.termCount += more;
  return true;
}

// The digits of the remainder: a zero fraction drops the zero digits at the end; otherwise the fraction becomes the next digit (or two).
inline void trimOrSplit(Terms& terms, float fraction) {
  if (fraction == 0.0f) {
    terms.termCount -= 1;
    terms.binaryPoint -= kPieceBits;
    while (element(terms.digits, terms.termCount) == 0) {
      terms.termCount -= 1;
      terms.binaryPoint -= kPieceBits;
    }
    return;
  }
  fraction = scaleByPowerOfTwo(fraction, -terms.binaryPoint);
  if (kPieceScale <= fraction) {
    const ByteSplit split = splitByte(fraction);
    element(terms.digits, terms.termCount) = split.low;
    terms.termCount += 1;
    terms.binaryPoint += kPieceBits;
    element(terms.digits, terms.termCount) = softFloatToInt32(split.whole);
  } else {
    element(terms.digits, terms.termCount) = softFloatToInt32(fraction);
  }
}

// The digits as floats at their place value, then the pieces of pi/2 times them: `contributions` are the remainder in the order it is summed.
inline void multiplyByPio2(Terms& terms, std::int32_t initialTerms) {
  float scale = scaleByPowerOfTwo(1.0f, terms.binaryPoint);
  for (std::int32_t i = terms.termCount; 0 <= i; --i) {
    element(terms.products, i) = scale * static_cast<float>(element(terms.digits, i));
    scale *= kPieceScaleInverse;
  }
  for (std::int32_t i = terms.termCount; 0 <= i; --i) {
    float sum = 0.0f;
    for (std::int32_t k = 0; k <= initialTerms && k <= terms.termCount - i; ++k) sum += kPio2Pieces[static_cast<std::size_t>(k)] * element(terms.products, i + k);
    element(terms.contributions, terms.termCount - i) = sum;
  }
}

}  // namespace long_reduction_detail

// 0x2CDC30(x, y, e0, nx, precision, twoOverPi): `x` are the pieces of the argument (the argument is their sum, scaled by 2^e0), `twoOverPi`
// the table above (a parameter, as in the original).
inline LongReduction longReduction(std::span<const float> x, std::int32_t e0, std::int32_t precision, std::span<const std::int32_t> twoOverPi) {
  using namespace long_reduction_detail;
  assert(1 <= x.size() && x.size() <= static_cast<std::size_t>(kMostPieces) && 0 <= precision && precision <= kHighestPrecision);
  const std::int32_t lastPiece = static_cast<std::int32_t>(x.size()) - 1;
  const std::int32_t initialTerms = kInitialTerms[static_cast<std::size_t>(precision)];
  const std::int32_t tableOffset = kLeadingBits <= e0 ? (e0 - kLeadingBits) / kPieceBits : 0;
  Terms terms;
  terms.binaryPoint = e0 - kPieceBits * (tableOffset + 1);
  fillPieces(terms.tablePieces, tableOffset - lastPiece, lastPiece + initialTerms, twoOverPi);
  for (std::int32_t i = 0; i <= initialTerms; ++i) element(terms.products, i) = product(x, terms.tablePieces, i);
  terms.termCount = initialTerms;
  Quadrants quadrants{};
  for (;;) {  // again while the digits all cancelled and more of 2/pi was added
    quadrants = takeQuadrants(terms, digitsOfProduct(terms));
    if (quadrants.half != Half::Below) takeComplement(terms, quadrants);
    if (!addTermsIfCancelled(terms, quadrants.fraction, x, tableOffset, initialTerms, twoOverPi)) break;
  }
  trimOrSplit(terms, quadrants.fraction);
  multiplyByPio2(terms, initialTerms);
  const bool negate = quadrants.half != Half::Below;
  LongReduction out{quadrants.count & kQuadrantMask, {0.0f, 0.0f}};
  float sum = 0.0f;
  for (std::int32_t i = terms.termCount; 0 <= i; --i) sum += element(terms.contributions, i);
  out.remainder[0] = negate ? -sum : sum;
  if (0 < precision) {
    sum = element(terms.contributions, 0) - sum;
    for (std::int32_t i = 1; i <= terms.termCount; ++i) sum += element(terms.contributions, i);
    out.remainder[1] = negate ? -sum : sum;
  }
  return out;
}

}  // namespace kamata::core
