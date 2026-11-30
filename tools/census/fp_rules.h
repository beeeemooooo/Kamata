#pragma once
// The arithmetic contract of plan section 6.1, as plain functions on float.
//
// Each function returns what Fukami's recompiled game computes for the
// operation, written from the rule table of the plan (denormal, Inf and NaN
// handling), not from any machine model. They are the reference the counting
// variants (census.h) wrap, and the unit tests check them against the table.
//
// Assumes the host's default rounding (nearest) and no flush-to-zero modes
// (default MXCSR on x64). Built under the simulation's float rules (6.1).
#include <bit>
#include <cmath>
#include <cstdint>

namespace kamata::census::rule {

constexpr std::uint32_t kSignBit = 0x80000000u;
constexpr std::uint32_t kExpMask = 0x7F800000u;
constexpr std::uint32_t kFmaxBits = 0x7F7FFFFFu;

inline std::uint32_t bits(float f) { return std::bit_cast<std::uint32_t>(f); }
inline float from_bits(std::uint32_t u) { return std::bit_cast<float>(u); }

// COP1 operand: denormal -> signed zero, Inf or NaN -> signed Fmax.
inline float cop1_operand(float f) {
  const std::uint32_t u = bits(f);
  switch (u & kExpMask) {
    case 0x00000000u: return from_bits(u & kSignBit);
    case kExpMask:    return from_bits((u & kSignBit) | kFmaxBits);
    default:          return f;
  }
}

// COP1 result: Inf or NaN -> signed Fmax, denormal -> signed zero.
inline float cop1_result(float f) {
  const std::uint32_t u = bits(f);
  if ((u & ~kSignBit) >= kExpMask) return from_bits((u & kSignBit) | kFmaxBits);
  if ((u & kExpMask) == 0u) return from_bits(u & kSignBit);
  return f;
}

inline float cop1_add(float a, float b) { return cop1_result(cop1_operand(a) + cop1_operand(b)); }
inline float cop1_sub(float a, float b) { return cop1_result(cop1_operand(a) - cop1_operand(b)); }
inline float cop1_mul(float a, float b) { return cop1_result(cop1_operand(a) * cop1_operand(b)); }

// A zero or denormal divisor gives a signed Fmax (sign of the xor of signs).
inline float cop1_div(float a, float b) {
  const std::uint32_t ua = bits(a), ub = bits(b);
  if ((ub & kExpMask) == 0u) return from_bits(((ua ^ ub) & kSignBit) | kFmaxBits);
  return cop1_result(cop1_operand(a) / cop1_operand(b));
}

// A zero or denormal operand gives a signed zero; else sqrt of |flushed operand|.
inline float cop1_sqrt(float a) {
  const std::uint32_t u = bits(a);
  if ((u & kExpMask) == 0u) return from_bits(u & kSignBit);
  return std::sqrt(std::fabs(cop1_operand(a)));
}

// CVT.W.S: truncate; saturate by sign when the exponent field exceeds 0x4E800000.
inline std::int32_t cop1_cvt_w_s(float a) {
  const std::uint32_t u = bits(a);
  if ((u & kExpMask) <= 0x4E800000u) return static_cast<std::int32_t>(a);
  return (u & kSignBit) == 0u ? INT32_MAX : INT32_MIN;
}

// C.EQ, C.LT, C.LE compare the flushed operands.
inline bool cop1_c_eq(float a, float b) { return cop1_operand(a) == cop1_operand(b); }
inline bool cop1_c_lt(float a, float b) { return cop1_operand(a) < cop1_operand(b); }
inline bool cop1_c_le(float a, float b) { return cop1_operand(a) <= cop1_operand(b); }

// COP2 (VU0 macro mode), one lane. Operand and result: Inf or NaN -> signed
// Fmax; no denormal flush.
inline float cop2_clamp(float f) {
  const std::uint32_t u = bits(f);
  return (u & kExpMask) == kExpMask ? from_bits((u & kSignBit) | kFmaxBits) : f;
}
inline float cop2_add(float a, float b) { return cop2_clamp(cop2_clamp(a) + cop2_clamp(b)); }
inline float cop2_sub(float a, float b) { return cop2_clamp(cop2_clamp(a) - cop2_clamp(b)); }
inline float cop2_mul(float a, float b) { return cop2_clamp(cop2_clamp(a) * cop2_clamp(b)); }

// VDIV: a zero divisor (after the clamp) gives signed Fmax (xor of the raw
// signs); otherwise clamp(clamp(a) / clamp(b)).
inline float cop2_div(float a, float b) {
  const float fs = cop2_clamp(a), ft = cop2_clamp(b);
  if (ft == 0.0f) return from_bits(((bits(a) ^ bits(b)) & kSignBit) | kFmaxBits);
  return cop2_clamp(fs / ft);
}

// max and min compare the raw bits as signed integers; when both are
// negative the order reverses (sign-magnitude).
inline float cop2_max(float a, float b) {
  const std::int32_t ia = static_cast<std::int32_t>(bits(a)), ib = static_cast<std::int32_t>(bits(b));
  const bool both_neg = (ia & ib) < 0;
  const std::int32_t r = both_neg ? (ia < ib ? ia : ib) : (ia > ib ? ia : ib);
  return from_bits(static_cast<std::uint32_t>(r));
}
inline float cop2_min(float a, float b) {
  const std::int32_t ia = static_cast<std::int32_t>(bits(a)), ib = static_cast<std::int32_t>(bits(b));
  const bool both_neg = (ia & ib) < 0;
  const std::int32_t r = both_neg ? (ia > ib ? ia : ib) : (ia < ib ? ia : ib);
  return from_bits(static_cast<std::uint32_t>(r));
}

// FTOI: scale, then truncate; saturate by sign when the scaled exponent field
// exceeds 0x4EFFFFFF as a signed compare (so negative values saturate too).
inline std::int32_t cop2_ftoi(float src, float scale) {
  const float f = src * scale;
  const std::uint32_t u = bits(f);
  if (static_cast<std::int32_t>(u & kExpMask) > 0x4EFFFFFF) {
    return static_cast<std::int32_t>(0x7FFFFFFFu ^ static_cast<std::uint32_t>(static_cast<std::int32_t>(u) >> 31));
  }
  return static_cast<std::int32_t>(f);
}

}  // namespace kamata::census::rule
