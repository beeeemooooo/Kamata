#pragma once
// 0x2A3C90: the arctangent of a ratio by a four-term polynomial, as the car sound's elevation angle takes it (the original runs it on its vector unit's registers; this
// is its arithmetic in plain float, each product and sum rounded in the original's order). A pure function of values; docs/behaviour/car-sound.md 2.
//
// The angle of the point (x, y) in (-pi, pi], like an atan2 with the original's own constants (pi/4 and pi are the floats one step below the nearest ones). The ratio's
// magnitude t is put through the odd series t - t^3/3 + t^5/5 - t^7/7 + t^9/9 when it is at most one and the point is on the right, otherwise through the same series of
// (1 - t) / (1 + t) taken from pi/4 (the identity atan t = pi/4 - atan((1 - t) / (1 + t))). Not quite the series' own test: the original asks whether the magnitude's
// excess over one, with the sign lane of the x register beside it, is all zero bits, and the sign lane holds the sign of x, so a point on the left always takes the second form.
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdint>

namespace kamata::core {

namespace atan_polynomial_detail {
// The quad the original loads: 1/3, 1/5, 1/7, 1/9 as floats (0x3124D0).
inline constexpr float kCoefficient[4] = {std::bit_cast<float>(0x3EAAAAABu), std::bit_cast<float>(0x3E4CCCCDu), std::bit_cast<float>(0x3E124925u),
                                          std::bit_cast<float>(0x3DE38E39u)};
inline constexpr float kBitsQuarterPi = std::bit_cast<float>(0x3F490FD8u);
inline constexpr float kBitsHalfPi = std::bit_cast<float>(0x3FC90FDBu);
inline constexpr float kBitsPi = std::bit_cast<float>(0x40490FD8u);

// The series of the original's registers: the term is multiplied by the negated square, and each term by its coefficient, added one at a time.
inline float series(float t) {
  const float negatedSquare = 0.0f - t * t;
  float power = t * negatedSquare;
  float sum = t + power * kCoefficient[0];
  power = power * negatedSquare;
  sum = sum + power * kCoefficient[1];
  power = power * negatedSquare;
  sum = sum + power * kCoefficient[2];
  power = power * negatedSquare;
  return sum + power * kCoefficient[3];
}

// The quotient register's divide: a zero divisor gives the largest finite value with the quotient's sign (the original's; plain float gives infinity, which the
// next step would turn into a NaN). Only a negative zero reaches it: a positive zero is answered before.
inline float quotient(float a, float b) {
  if (b == 0.0f) return ((std::bit_cast<std::uint32_t>(a) ^ std::bit_cast<std::uint32_t>(b)) >> 31) != 0 ? -FLT_MAX : FLT_MAX;
  return a / b;
}
}  // namespace atan_polynomial_detail

// 0x2A3C90: the angle of the point (x, y); a y of positive-zero bits gives zero (pi for a negative x), an x of positive-zero bits gives half a pi (negated for a negative y).
inline float polynomialArctangent2(float y, float x) {
  using namespace atan_polynomial_detail;
  const bool xNegative = (std::bit_cast<std::uint32_t>(x) >> 31) != 0;
  const bool yNegative = (std::bit_cast<std::uint32_t>(y) >> 31) != 0;
  float angle;
  if (std::bit_cast<std::uint32_t>(y) == 0) {
    angle = 0.0f;
  } else if (std::bit_cast<std::uint32_t>(x) == 0) {
    angle = kBitsHalfPi;
  } else {
    const float t = std::fabs(0.0f + quotient(y, x));
    if (t - 1.0f > 0.0f || xNegative) angle = kBitsQuarterPi - series(0.0f + (0.0f - t + 1.0f) / (t + 1.0f));
    else angle = series(t);
  }
  if (xNegative) angle = kBitsPi - angle;
  if (yNegative) angle = 0.0f - angle;
  return angle;
}

}  // namespace kamata::core
