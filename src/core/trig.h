#pragma once
// The game's own sine and cosine (plan 6.1: no host libm in the simulation). They are the float kernels of fdlibm in the
// version the game was linked with (k_sinf, k_cosf, e_rem_pio2f, s_sinf, s_cosf; identified from the constants and the
// structure, which are those of the Cygnus/newlib float conversion), ported from the code with the constants as the bit
// patterns the code loads; every operation is a float operation in the order of the original. The constants carry fdlibm's
// names.
//
// The reduction of an argument above 64 pi (|x| above kLongReductionBits as bits, about 201 radians) uses a long
// multiple-precision routine (the original's __kernel_rem_pio2f, 0x2CDC30), in long_reduction.h.
//
// The names are not `sinf`/`cosf` on purpose: <cmath> declares those in the global namespace, and an unqualified call in
// `kamata::sim` would silently find the host's.
#include <array>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/convert.h"
#include "core/float_bits.h"
#include "core/long_reduction.h"

namespace kamata::core {

namespace trig_detail {

inline std::uint32_t magnitudeBits(float x) { return std::bit_cast<std::uint32_t>(x) & 0x7FFFFFFFu; }
constexpr std::uint32_t kInfinityBits = 0x7F800000u;
constexpr std::uint32_t kLargestFiniteBits = 0x7F7FFFFFu;

// k_sinf: sin(x) ~ x + S1 x^3 + ... + S6 x^13
constexpr float S1 = bitsToFloat(0xBE2AAAABu), S2 = bitsToFloat(0x3C088889u), S3 = bitsToFloat(0xB9500D01u);
constexpr float S4 = bitsToFloat(0x3638EF1Bu), S5 = bitsToFloat(0xB2D72F34u), S6 = bitsToFloat(0x2F2EC9D3u);
// k_cosf: cos(x) ~ 1 + C1 x^4 + ... + C6 x^14
constexpr float C1 = bitsToFloat(0x3D2AAAABu), C2 = bitsToFloat(0xBAB60B61u), C3 = bitsToFloat(0x37D00D01u);
constexpr float C4 = bitsToFloat(0xB493F27Cu), C5 = bitsToFloat(0x310F74F6u), C6 = bitsToFloat(0xAD47D74Eu);
// e_rem_pio2f: 2/pi, and pi/2 in three pieces of 8 bits (pio2_1, pio2_2, pio2_3) each followed by its tail
constexpr float invpio2 = bitsToFloat(0x3F22F984u);
constexpr float pio2_1 = bitsToFloat(0x3FC90F80u), pio2_1t = bitsToFloat(0x37354443u);
constexpr float pio2_2 = bitsToFloat(0x37354400u), pio2_2t = bitsToFloat(0x2E85A308u);
constexpr float pio2_3 = bitsToFloat(0x2E85A300u), pio2_3t = bitsToFloat(0x248D3132u);

// The original's table of the high words of n * pi/2 (static data at 0x331438): decides when the first round is enough.
constexpr std::array<std::uint32_t, 32> kNpio2Hw = {
    0x3FC90F00u, 0x40490F00u, 0x4096CB00u, 0x40C90F00u, 0x40FB5300u, 0x4116CB00u, 0x412FED00u, 0x41490F00u,
    0x41623100u, 0x417B5300u, 0x418A3A00u, 0x4196CB00u, 0x41A35C00u, 0x41AFED00u, 0x41BC7E00u, 0x41C90F00u,
    0x41D5A000u, 0x41E23100u, 0x41EEC200u, 0x41FB5300u, 0x4203F200u, 0x420A3A00u, 0x42108300u, 0x4216CB00u,
    0x421D1400u, 0x42235C00u, 0x4229A500u, 0x422FED00u, 0x42363600u, 0x423C7E00u, 0x4242C700u, 0x42490F00u};

}  // namespace trig_detail

// 0x2CE4E0: sin(x + y) for |x| below about pi/4, y the tail of x; iy == 0 means y is zero.
inline float kernelSin(float x, float y, std::int32_t iy) {
  using namespace trig_detail;
  const std::uint32_t ix = magnitudeBits(x);
  if (ix <= 0x31FFFFFFu && softFloatToInt32(x) == 0) return x;
  const float z = x * x;
  const float v = z * x;
  const float r = z * (z * (z * (z * S6 + S5) + S4) + S3) + S2;
  if (iy == 0) return x + v * (z * r + S1);
  return x - ((z * (y * 0.5f - v * r) - y) - v * S1);
}

// 0x2CDAA8: cos(x + y) for |x| below about pi/4.
inline float kernelCos(float x, float y) {
  using namespace trig_detail;
  const std::uint32_t ix = magnitudeBits(x);
  if (ix <= 0x31FFFFFFu && softFloatToInt32(x) == 0) return 1.0f;
  const float z = x * x;
  const float p = z * (z * (z * (z * (z * C6 + C5) + C4) + C3) + C2) + C1;
  const float r = z * p;
  if (ix < 0x3E99999Au) return 1.0f - (z * 0.5f - (z * r - x * y));
  const float qx = ix > 0x3F480000u ? bitsToFloat(0x3E900000u) : bitsToFloat(ix - 0x01000000u);
  return (1.0f - qx) - ((z * 0.5f - qx) - (z * r - x * y));
}

struct [[nodiscard]] RemPio2 {
  std::int32_t quadrant;  // n: the argument is n * pi/2 + (y[0] + y[1]); modulo 8 above 64 pi
  std::array<float, 2> y;
};

namespace trig_detail {

// Arguments below 3 pi/4 (and above pi/4): one step of pi/2, with a finer tail when the argument is close to pi/2.
inline RemPio2 remPio2OneStep(float x) {
  const bool positive = std::bit_cast<std::int32_t>(x) > 0;
  const bool close = (std::bit_cast<std::uint32_t>(x) & 0x7FFFFFF0u) == 0x3FC90FD0u;  // within a few ulp of pi/2
  // `combine(a, b)` is a - b for a positive x and a + b for a negative one, in each place the original has that sign.
  const auto step = [&](auto combine) {
    float z = combine(x, pio2_1);
    float t = pio2_1t;
    if (close) {
      z = combine(z, pio2_2);
      t = pio2_2t;
    }
    const float y0 = combine(z, t);
    return RemPio2{positive ? 1 : -1, {y0, combine(z - y0, t)}};
  };
  if (positive) return step([](float a, float b) { return a - b; });
  return step([](float a, float b) { return a + b; });
}

// Arguments up to 64 pi: n = round(|x| * 2/pi), then up to three subtractions of pi/2 in pieces.
inline RemPio2 remPio2MultiStep(float x) {
  const std::uint32_t ix = magnitudeBits(x);
  const float t = std::bit_cast<float>(ix);
  const std::int32_t n = softFloatToInt32(t * invpio2 + 0.5f);
  const float fn = static_cast<float>(n);
  const std::int32_t exponent = static_cast<std::int32_t>(ix >> 23);
  const auto exponentOf = [](float v) { return static_cast<std::int32_t>((std::bit_cast<std::uint32_t>(v) >> 23) & 0xFF); };
  float r = t - fn * pio2_1;
  float w = fn * pio2_1t;
  float y0 = r - w;
  if (!(n < 32 && (ix & 0xFFFFFF00u) != kNpio2Hw[static_cast<std::size_t>(n - 1)])) {
    if (exponent - exponentOf(y0) > 8) {  // second round
      const float before = r;
      w = fn * pio2_2;
      r = before - w;
      w = fn * pio2_2t - ((before - r) - w);
      y0 = r - w;
      if (exponent - exponentOf(y0) > 25) {  // third round
        const float before3 = r;
        w = fn * pio2_3;
        r = before3 - w;
        w = fn * pio2_3t - ((before3 - r) - w);
        y0 = r - w;
      }
    }
  }
  const float y1 = (r - y0) - w;
  if (std::bit_cast<std::int32_t>(x) < 0) return {-n, {-y0, -y1}};
  return {n, {y0, y1}};
}

// Above this magnitude (as bits; 64 pi, about 201 radians) a finite argument is reduced by the long reduction.
inline constexpr std::uint32_t kLongReductionBits = 0x43490F80u;

// The biased exponent the argument is brought to before it is cut into pieces (2^7: it then lies in 128 to 256).
inline constexpr std::int32_t kLongReductionBiasedExponent = 134;
inline constexpr std::size_t kLongReductionPieces = static_cast<std::size_t>(kMostPieces);

// Arguments above 64 pi (0x2CD580 from 0x2CD880): e0, the exponent less 134, is moved out of the argument; two whole bytes of what is left and
// the rest are the pieces of the long reduction (trailing zero pieces dropped), with the bytes of 2/pi and precision 2; a negative argument
// gives the negated remainder and quadrant.
inline RemPio2 remPio2Long(float x) {
  const std::uint32_t ix = magnitudeBits(x);
  const std::int32_t e0 = static_cast<std::int32_t>(ix >> kExponentShift) - kLongReductionBiasedExponent;
  float rest = bitsToFloat(ix - (static_cast<std::uint32_t>(e0) << kExponentShift));
  std::array<float, kLongReductionPieces> pieces{};
  for (std::size_t i = 0; i + 1 < kLongReductionPieces; ++i) {
    pieces[i] = static_cast<float>(softFloatToInt32(rest));
    rest = (rest - pieces[i]) * kPieceScale;
  }
  pieces[kLongReductionPieces - 1] = rest;
  assert(pieces[0] != 0.0f);  // the first piece is 128 to 255
  std::size_t count = kLongReductionPieces;
  while (pieces[count - 1] == 0.0f) --count;
  const LongReduction r = longReduction(std::span<const float>(pieces.data(), count), e0, kHighestPrecision, kTwoOverPi);
  if (std::bit_cast<std::int32_t>(x) < 0) return {-r.quadrant, {-r.remainder[0], -r.remainder[1]}};
  return {r.quadrant, {r.remainder[0], r.remainder[1]}};
}

}  // namespace trig_detail

// 0x2CD580: reduction of x to [-pi/4, pi/4] (a double-float remainder y); the quadrant is the count of quarter turns (modulo 8 above 64 pi).
inline RemPio2 remPio2(float x) {
  using namespace trig_detail;
  const std::uint32_t ix = magnitudeBits(x);
  if (ix <= 0x3F490FD8u) return {0, {x, 0.0f}};
  if (ix < 0x4016CBE4u) return remPio2OneStep(x);
  if (ix > kLargestFiniteBits) return {0, {x - x, x - x}};  // Inf or NaN
  if (ix > kLongReductionBits) return remPio2Long(x);
  return remPio2MultiStep(x);
}

// 0x2CB3D8: sine
inline float gameSin(float x) {
  const std::uint32_t ix = trig_detail::magnitudeBits(x);
  if (ix < 0x3F490FD9u) return kernelSin(x, 0.0f, 0);
  if (ix >= trig_detail::kInfinityBits) return x - x;
  const RemPio2 r = remPio2(x);
  switch (r.quadrant & 3) {
    case 0: return kernelSin(r.y[0], r.y[1], 1);
    case 1: return kernelCos(r.y[0], r.y[1]);
    case 2: return -kernelSin(r.y[0], r.y[1], 1);
    default: return -kernelCos(r.y[0], r.y[1]);
  }
}

// 0x2CB1E8: cosine
inline float gameCos(float x) {
  const std::uint32_t ix = trig_detail::magnitudeBits(x);
  if (ix < 0x3F490FD9u) return kernelCos(x, 0.0f);
  if (ix >= trig_detail::kInfinityBits) return x - x;
  const RemPio2 r = remPio2(x);
  switch (r.quadrant & 3) {
    case 0: return kernelCos(r.y[0], r.y[1]);
    case 1: return -kernelSin(r.y[0], r.y[1], 1);
    case 2: return -kernelCos(r.y[0], r.y[1]);
    default: return kernelSin(r.y[0], r.y[1], 1);
  }
}

}  // namespace kamata::core
