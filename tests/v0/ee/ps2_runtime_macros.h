// V0 execution layer, instruction helpers (tests/v0 only, never part of kamata).
//
// Written from the generated sources, the R5900 instruction set and
// docs/PLAN.md 6.1 only, without the Fukami runtime headers (2026-11-01).
//
// Float rules (plan 6.1, the table of Fukami's arithmetic contract):
//   COP1 operands and results: a denormal reads as a signed zero; an Inf or a
//     NaN reads as the largest finite value with its sign.
//   COP2 operands and results: an Inf or a NaN reads as the largest finite
//     value with its sign; denormals are not flushed.
//   Conversions to integer truncate, and saturate by sign when the magnitude
//     is at or above 2^31 (the exponent field is above 0x9D, or the value is
//     an Inf or a NaN).
// Every float operation is a plain host float operation between those values,
// round to nearest, in the order the generated code writes it.
#pragma once

#include <bit>

#include "ps2_runtime.h"

// ---- Guest registers ---------------------------------------------------------

inline std::uint64_t GPR_U64(const R5900Context* cpu, unsigned slot) {
  return static_cast<std::uint64_t>(_mm_cvtsi128_si64(cpu->r[slot]));
}
inline std::int64_t GPR_S64(const R5900Context* cpu, unsigned slot) {
  return static_cast<std::int64_t>(GPR_U64(cpu, slot));
}
inline std::uint32_t GPR_U32(const R5900Context* cpu, unsigned slot) {
  return static_cast<std::uint32_t>(GPR_U64(cpu, slot));
}
inline std::int32_t GPR_S32(const R5900Context* cpu, unsigned slot) {
  return static_cast<std::int32_t>(GPR_U32(cpu, slot));
}
inline std::uint32_t getRegU32(const R5900Context* cpu, unsigned slot) { return GPR_U32(cpu, slot); }
inline __m128i GPR_VEC(const R5900Context* cpu, unsigned slot) { return cpu->r[slot]; }

// The register with its low 64 bits replaced and its high 64 kept.
inline __m128i gpr_splice_low(__m128i reg, std::uint64_t low) {
  return _mm_unpacklo_epi64(_mm_cvtsi64_si128(static_cast<long long>(low)), _mm_unpackhi_epi64(reg, reg));
}

// Writes to register 0 are dropped. A 32-bit value is sign-extended to 64.
inline void SET_GPR_U64(R5900Context* cpu, unsigned slot, std::uint64_t datum) {
  if (slot != 0u) cpu->r[slot] = gpr_splice_low(cpu->r[slot], datum);
}
inline void SET_GPR_S64(R5900Context* cpu, unsigned slot, std::int64_t datum) {
  SET_GPR_U64(cpu, slot, static_cast<std::uint64_t>(datum));
}
inline void SET_GPR_S32(R5900Context* cpu, unsigned slot, std::int32_t datum) {
  SET_GPR_U64(cpu, slot, static_cast<std::uint64_t>(static_cast<std::int64_t>(datum)));
}
inline void SET_GPR_U32(R5900Context* cpu, unsigned slot, std::uint32_t datum) {
  SET_GPR_S32(cpu, slot, static_cast<std::int32_t>(datum));
}
inline void SET_GPR_VEC(R5900Context* cpu, unsigned slot, __m128i datum) {
  if (slot != 0u) cpu->r[slot] = datum;
}

// ---- 32-bit integer operations ----------------------------------------------

// Address arithmetic. The immediate may be wide; the sum wraps to 32 bits.
inline std::uint32_t ADD32(std::uint32_t lhs, std::int64_t imm) {
  return static_cast<std::uint32_t>(static_cast<std::uint64_t>(lhs) + static_cast<std::uint64_t>(imm));
}
inline std::uint32_t SUB32(std::uint32_t lhs, std::uint32_t rhs) { return lhs - rhs; }

// Subtraction with the overflow flag of the signed 32-bit result.
inline void SUB32_OV(std::int32_t lhs, std::int32_t rhs, std::uint32_t& result, bool& overflow) {
  const std::int64_t diff = static_cast<std::int64_t>(lhs) - static_cast<std::int64_t>(rhs);
  result = static_cast<std::uint32_t>(diff);
  overflow = (diff < std::int64_t{INT32_MIN}) || (diff > std::int64_t{INT32_MAX});
}

// Addition with the overflow flag of the signed 32-bit result.
inline void ADD32_OV(std::int32_t lhs, std::int32_t rhs, std::uint32_t& result, bool& overflow) {
  const std::int64_t sum = static_cast<std::int64_t>(lhs) + static_cast<std::int64_t>(rhs);
  result = static_cast<std::uint32_t>(sum);
  overflow = (sum < std::int64_t{INT32_MIN}) || (sum > std::int64_t{INT32_MAX});
}

// Shift counts use their low five bits.
inline std::uint32_t SLL32(std::uint32_t value, unsigned shift) { return value << (shift & 31u); }
inline std::uint32_t SRL32(std::uint32_t value, unsigned shift) { return value >> (shift & 31u); }
inline std::uint32_t SRA32(std::uint32_t value, unsigned shift) {
  const unsigned n = shift & 31u;
  // Arithmetic shift written without relying on the sign of a right shift.
  return (value & 0x80000000u) ? ~((~value) >> n) : (value >> n);
}

inline std::uint64_t Ps2SignExt32ToU64(std::uint32_t word) {
  return static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(word)));
}
// Joins the low halves of two 64-bit values: the high word of the result is
// the low word of upper, the low word is the low word of lower.
inline std::uint64_t Ps2HiLoToU64(std::uint64_t upper, std::uint64_t lower) {
  return ((upper & 0xFFFFFFFFu) << 32) | (lower & 0xFFFFFFFFu);
}

// ---- Guest memory macros ------------------------------------------------------
// The generated code names rdram and runtime in the function signature.

#define READ8(a) runtime->guestLoad<std::uint8_t>(rdram, (a))
#define READ16(a) runtime->guestLoad<std::uint16_t>(rdram, (a))
#define READ32(a) runtime->guestLoad<std::uint32_t>(rdram, (a))
#define READ64(a) runtime->guestLoad<std::uint64_t>(rdram, (a))
#define READ128(a) runtime->guestLoad<__m128i>(rdram, (a))

#define WRITE8(a, v) runtime->guestStore<std::uint8_t>(rdram, (a), static_cast<std::uint8_t>(v))
#define WRITE16(a, v) runtime->guestStore<std::uint16_t>(rdram, (a), static_cast<std::uint16_t>(v))
#define WRITE32(a, v) runtime->guestStore<std::uint32_t>(rdram, (a), static_cast<std::uint32_t>(v))
#define WRITE64(a, v) runtime->guestStore<std::uint64_t>(rdram, (a), static_cast<std::uint64_t>(v))
#define WRITE128(a, v) runtime->guestStore<__m128i>(rdram, (a), (v))

// ---- Float helpers -------------------------------------------------------------

inline std::uint32_t ee_bits(float f) { return std::bit_cast<std::uint32_t>(f); }
inline float ee_float(std::uint32_t u) { return std::bit_cast<float>(u); }

// COP1 rule: denormal -> signed zero; Inf or NaN -> signed largest finite.
inline float ee_cop1(float x) {
  const std::uint32_t bits = ee_bits(x);
  const std::uint32_t sgn = bits & 0x80000000u;
  const std::uint32_t exponent = bits & 0x7F800000u;
  if (exponent == 0x7F800000u) return ee_float(sgn | 0x7F7FFFFFu);
  // Shifting left by nine drops the sign and the exponent: what is left is
  // the mantissa, nonzero exactly for a denormal here.
  if (exponent == 0u && (bits << 9) != 0u) return ee_float(sgn);
  return x;
}

// COP2 rule: Inf or NaN -> signed largest finite; denormals pass.
inline float ee_cop2(float x) {
  const std::uint32_t bits = ee_bits(x);
  if ((bits << 1) >= 0xFF000000u) return ee_float((bits & 0x80000000u) ^ 0x7F7FFFFFu);
  return x;
}

// Applies op to each of the four lanes of left and right.
template <class Op>
inline __m128 ee_lanes2(__m128 left, __m128 right, Op op) {
  float x[4], y[4], z[4];
  _mm_storeu_ps(x, left);
  _mm_storeu_ps(y, right);
  for (unsigned lane = 0; lane < 4; ++lane) z[lane] = op(x[lane], y[lane]);
  return _mm_loadu_ps(z);
}

// ---- COP1 (scalar float) -------------------------------------------------------

inline float FPU_ADD_S(float a, float b) { return ee_cop1(ee_cop1(a) + ee_cop1(b)); }
inline float FPU_SUB_S(float a, float b) { return ee_cop1(ee_cop1(a) - ee_cop1(b)); }
inline float FPU_MUL_S(float a, float b) { return ee_cop1(ee_cop1(a) * ee_cop1(b)); }

inline float FPU_SQRT_S(float a) {
  const float x = ee_cop1(a);
  const std::uint32_t magnitude = ee_bits(x) & 0x7FFFFFFFu;
  if (magnitude == 0u) return x;  // a zero keeps its sign
  const float root = _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(ee_float(magnitude))));
  return ee_cop1(root);
}

// Bit copy and exact sign flip: no rule applies.
inline float FPU_MOV_S(float a) { return ee_float(ee_bits(a)); }
inline float FPU_NEG_S(float a) { return ee_float(ee_bits(a) ^ 0x80000000u); }

inline bool FPU_C_EQ_S(float a, float b) { return ee_cop1(a) == ee_cop1(b); }
inline bool FPU_C_OLT_S(float a, float b) { return ee_cop1(a) < ee_cop1(b); }
inline bool FPU_C_OLE_S(float a, float b) { return ee_cop1(a) <= ee_cop1(b); }

// The argument is the integer register's bit pattern, read as a 32-bit int.
inline float FPU_CVT_S_W(std::int32_t v) { return static_cast<float>(v); }

// Truncation toward zero. Values whose exponent field is above 0x9D (magnitude
// of 2^31 or more, Inf, NaN) saturate to INT32_MAX or INT32_MIN by sign.
inline std::int32_t FPU_CVT_W_S(float a) {
  const std::uint32_t raw = ee_bits(a);
  if ((raw & 0x7F800000u) > 0x4E800000u) return (raw & 0x80000000u) ? INT32_MIN : INT32_MAX;
  return static_cast<std::int32_t>(a);
}

// Divide. A zero or denormal divisor gives the largest finite value with the
// sign of the quotient. The flag word is accepted and not written: nothing
// reads the flags that the layer does not model.
inline float ps2FpuDivS(float a, float b, std::uint32_t /*fcr31*/) {
  if (!(ee_bits(b) & 0x7F800000u)) {
    return ee_float(0x7F7FFFFFu | ((ee_bits(a) ^ ee_bits(b)) & 0x80000000u));
  }
  return ee_cop1(ee_cop1(a) / ee_cop1(b));
}

// ---- COP2 (four-lane vector unit) ----------------------------------------------

inline __m128 PS2_VADD(__m128 left, __m128 right) {
  return ee_lanes2(left, right, [](float p, float q) { return ee_cop2(ee_cop2(p) + ee_cop2(q)); });
}
inline __m128 PS2_VSUB(__m128 left, __m128 right) {
  return ee_lanes2(left, right, [](float p, float q) { return ee_cop2(ee_cop2(p) - ee_cop2(q)); });
}
inline __m128 PS2_VMUL(__m128 left, __m128 right) {
  return ee_lanes2(left, right, [](float p, float q) { return ee_cop2(ee_cop2(p) * ee_cop2(q)); });
}
// MAX and MINI: the lanes compared as signed integers of their bit patterns, so that two negatives order the other way round (sign and magnitude); the instruction set's
// definition (the same rule as census::rule::cop2_max and cop2_min), K3 S4: the light's tint (0x22AC88) uses them.
inline __m128 ps2VuMax(__m128 left, __m128 right) {
  return ee_lanes2(left, right, [](float p, float q) {
    const int32_t a = static_cast<int32_t>(ee_bits(p)), b = static_cast<int32_t>(ee_bits(q));
    const bool bothNegative = (a & b) < 0;
    return ee_float(static_cast<uint32_t>(bothNegative ? (a < b ? a : b) : (a > b ? a : b)));
  });
}
inline __m128 ps2VuMin(__m128 left, __m128 right) {
  return ee_lanes2(left, right, [](float p, float q) {
    const int32_t a = static_cast<int32_t>(ee_bits(p)), b = static_cast<int32_t>(ee_bits(q));
    const bool bothNegative = (a & b) < 0;
    return ee_float(static_cast<uint32_t>(bothNegative ? (a > b ? a : b) : (a < b ? a : b)));
  });
}

// The quotient and square-root register (Q) of the vector unit, COP2 rule: operands as
// PS2_VADD. A zero divisor gives the largest finite value with the sign of the quotient;
// the square root is taken of the magnitude.
inline float ps2Vu0Div(float a, float b) {
  const float x = ee_cop2(a), y = ee_cop2(b);
  if ((ee_bits(y) & 0x7FFFFFFFu) == 0u) return ee_float(0x7F7FFFFFu | ((ee_bits(x) ^ ee_bits(y)) & 0x80000000u));
  return ee_cop2(x / y);
}
inline float ps2Vu0Sqrt(float a) {
  const float x = ee_cop2(a);
  return ee_cop2(_mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(ee_float(ee_bits(x) & 0x7FFFFFFFu)))));
}

// Each lane comes from b where the sign bit of the mask lane is set.
inline __m128 PS2_VBLEND(__m128 a, __m128 b, __m128 mask) {
  const __m128 select = _mm_castsi128_ps(_mm_srai_epi32(_mm_castps_si128(mask), 31));
  return _mm_or_ps(_mm_and_ps(select, b), _mm_andnot_ps(select, a));
}

// The low four halfwords of odd_src go to the odd halfwords of the result and
// those of even_src to the even ones, interleaved from the bottom.
inline __m128i PS2_PEXTLH(__m128i odd_src, __m128i even_src) {
  std::uint16_t odd[8], even[8], out[8];
  std::memcpy(odd, &odd_src, sizeof odd);
  std::memcpy(even, &even_src, sizeof even);
  for (unsigned k = 0; k < 4; ++k) {
    out[2 * k] = even[k];
    out[2 * k + 1] = odd[k];
  }
  __m128i result;
  std::memcpy(&result, out, sizeof result);
  return result;
}

// Vector float to integer with a scale: each lane is multiplied by scale and
// truncated, saturating by sign. The integers are returned as the lanes'
// bit patterns.
inline __m128 ps2VuFtoi(__m128 v, float scale) {
  float x[4];
  std::int32_t out[4];
  _mm_storeu_ps(x, v);
  for (unsigned lane = 0; lane < 4; ++lane) {
    out[lane] = FPU_CVT_W_S(ee_cop2(ee_cop2(x[lane]) * ee_cop2(scale)));
  }
  return _mm_castsi128_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(out)));
}
