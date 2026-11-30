// V0 cases of the ports of the soft-float double arithmetic, the steering angle and the square root: each case is the shape of a ported function (its arguments and results in the generated calling
// convention) and the fixup that puts its records and the game's data where the function reads them. The harness is v0_ports.cpp;
// the support is v0_case.h.
#include "v0_case.h"

namespace kamata::v1::v0case {

namespace {

// Doubles in the 64-bit argument registers (a0 and a1), by the domain of the run as the floats are (v0.h): moderate, non-zero with exponents within
// 2^-40 .. 2^40 (the scope the replacement was first measured on, core/double_math.h); wide, any finite normal; full, any bit pattern, biased toward
// zeros, denormals, infinities, NaNs and the largest and smallest normals. A wide or full difference is counted, not required (arithmetic.md 6.9).
std::uint64_t genDouble(Rng& rng, Domain domain) {
  const std::uint64_t sign = rng.coin() ? 1ull << 63 : 0ull;  // each draw is its own statement: the order of evaluation is fixed
  const std::uint64_t high = rng.u32();
  const std::uint64_t low = rng.u32();
  const std::uint64_t mantissa = ((high << 20) ^ low) & 0x000FFFFFFFFFFFFFull;
  if (domain == Domain::Moderate) return sign | ((1023 - 40 + std::uint64_t{rng.below(81)}) << 52) | mantissa;
  if (domain == Domain::Wide) return sign | ((1 + std::uint64_t{rng.below(2046)}) << 52) | mantissa;
  switch (rng.below(10)) {
    case 0: return sign;                                                  // +-0
    case 1: return sign | mantissa;                                       // denormal (or 0)
    case 2: return sign | 0x7FF0000000000000ull;                          // +-Inf
    case 3: return sign | 0x7FF0000000000000ull | (mantissa | 1ull);      // NaN
    case 4: return sign | 0x7FEFFFFFFFFFFFFFull;                          // +-the largest
    case 5: return sign | 0x0010000000000000ull | mantissa;               // the smallest normal binade
    default: return sign | (std::uint64_t{rng.below(2048)} << 52) | mantissa;  // any exponent, the specials included
  }
}
void doubleArgumentsFixup(Side& side, Rng& rng) {
  SET_GPR_U64(&side.ctx, 4, genDouble(rng, side.domain));
  SET_GPR_U64(&side.ctx, 5, genDouble(rng, side.domain));
}
// The steering angle: the car with its mode record, step values and wheel angles, the class table, the constants.
void steeringAngleFixup(Side& side, Rng& rng) {
  SET_GPR_U32(&side.ctx, 4, kRecord);
  SET_GPR_U32(&side.ctx, 28, kGlobals);
  side.mem.write32(kRecord + 0xD6Cu, kPointee);
  side.mem.write32(kPointee + 4u, rng.below(5));
  static const float values[] = {-0.4f, -0.1f, -0.002f, 0.0f, 0.003f, 0.2f, 0.5f, 3.0f};
  side.mem.write32(kRecord + 0xCFCu, f32_bits(values[rng.below(8)]));
  side.mem.write32(kRecord + 0xF8u, f32_bits(values[rng.below(8)]));
  side.mem.write32(kRecord + 0xD48u, f32_bits(values[rng.below(8)]));
  side.mem.write32(kRecord + 0xD38u, f32_bits(values[rng.below(8)]));
  side.mem.write32(kRecord + 0xCA8u, f32_bits(values[rng.below(8)] * 100.0f));
  side.mem.write32(kRecord + 0xD90u, f32_bits(values[rng.below(8)]));
  side.mem.write32(kRecord + 0xD70u, f32_bits(values[rng.below(8)]));
  side.mem.write32(kRecord + 0xD74u, f32_bits(values[rng.below(8)]));
  for (const std::uint32_t offset : {0x510u, 0x6F0u, 0x8D0u, 0xAB0u}) side.mem.write32(kRecord + offset, f32_bits(values[rng.below(8)] * 6.0f));
  side.mem.write32(kRecord + 0x4B4u, 0u);
  side.mem.write32(0x2E22E0u, f32_bits(1.0f + static_cast<float>(rng.below(8))));
  static const float steps[] = {1.0f / 60.0f, 1.0f, 5.0f};  // a step beyond the unit reaches the fold
  setGlobal(side, -0x590C, f32_bits(steps[rng.below(3)]));
  static const std::int32_t zones[] = {-0x7C10, -0x7C0C, -0x7C08, -0x7C04};
  for (unsigned i = 0; i < 4; ++i) setGlobal(side, zones[i], f32_bits(0.004f + 0.001f * static_cast<float>(i)));  // four different ones
  // the wrap groups are (pi, 2 pi, -pi, 2 pi) four words each from gp - 0x7C00 (four groups) and from gp - 0x7BB0 (two groups)
  for (const std::int32_t base : {-0x7C00, -0x7BF0, -0x7BE0, -0x7BD0, -0x7BB0, -0x7BA0}) {
    setGlobal(side, base, 0x40490FDBu);
    setGlobal(side, base + 4, 0x40C90FDBu);
    setGlobal(side, base + 8, 0xC0490FDBu);
    setGlobal(side, base + 12, 0x40C90FDBu);
  }
  side.mem.write32(0x31E530u, 0x9999999Au);  // the game's double 0.2 (0x3FC999999999999A)
  side.mem.write32(0x31E534u, 0x3FC99999u);
  setGlobal(side, -0x7BC0, f32_bits(0.15f));
  setGlobal(side, -0x7BBC, f32_bits(0.610865f));
  setGlobal(side, -0x7BB8, f32_bits(0.0349066f));
  setGlobal(side, -0x7BB4, f32_bits(0.610865f));
  const std::uint32_t pi_words[4] = {0x40490FDBu, 0x40C90FDBu, 0xC0490FDBu, 0x40C90FDBu};
  for (unsigned i = 0; i < 4; ++i) setGlobal(side, -0x7A58 + 4 * static_cast<std::int32_t>(i), pi_words[i]);
}
// The square root of a non-negative float (the root of a negative one is a division of zero by zero, a rule event of the original).
void positiveFloatFixup(Side& side, Rng&) { side.ctx.f[12] = f32_from_bits(f32_bits(side.ctx.f[12]) & 0x7FFFFFFFu); }
// `sqrtf`: the library's mode, the error value it returns and the cell errno lives in. In the IEEE mode the root of a negative number
// is the plain division of zero by zero again, so the argument is made positive there.
void checkedRootFixup(Side& side, Rng& rng) {
  static const std::int32_t modes[] = {-1, 0, 1, 2};
  const std::int32_t mode = modes[rng.below(4)];  // the four values of core::MathLibraryMode
  side.mem.write32(0x331628u, static_cast<std::uint32_t>(mode));
  side.mem.write32(0x330E20u, 0u);
  side.mem.write32(0x330E24u, 0x7FF80000u);
  side.mem.write32(0x3182CCu, kPointee + 0x400u);   // errno
  if (mode == -1) positiveFloatFixup(side, rng);
}

}  // namespace

bool arithmeticShape(std::uint32_t address, Shape* shape) {
  switch (address) {
    case 0x2d2dd0:
      *shape = {.float_arguments = 1, .result_gprs64 = 1u << 2}; return true;
    case 0x2d11d8: case 0x2d1230: case 0x2d1298: case 0x2d1550:
      *shape = {.fixup = &doubleArgumentsFixup, .result_gprs64 = 1u << 2}; return true;
    case 0x2cd978:
      *shape = {.float_arguments = 1, .result_float_registers = 1u << 0, .fixup = &positiveFloatFixup}; return true;
    case 0x2cee98:
      *shape = {.float_arguments = 1, .result_gprs = 1u << 2}; return true;
    case 0x2cbc88:
      *shape = {.float_arguments = 1, .result_float_registers = 1u << 0, .fixup = &checkedRootFixup}; return true;
    case 0x2d1a70:
      *shape = {.result_float_registers = 1u << 0, .fixup = &doubleArgumentsFixup}; return true;
    case 0x2d2cd0:
      *shape = {.float_arguments = 1, .moderate_span = 20, .result_gprs = 1u << 2}; return true;
    case 0x2078c8:
      *shape = {.fixup = &steeringAngleFixup, .moderate_span = 4}; return true;
    default: return false;
  }
}

}  // namespace kamata::v1::v0case
