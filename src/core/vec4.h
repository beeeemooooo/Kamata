#pragma once
// The game's four-lane vector and 4x4 matrix operations as plain float functions (plan 6.1; ports of the vector helpers
// of the game's vector library, ledger addresses in the comments). Expressions keep the game's order: the vector unit
// rounds after every multiply and after every add, which is what separate float operations do when the compiler does not
// fuse them (the build forbids it). A matrix is four row vectors; applying it to a vector sums the rows scaled by the
// vector's lanes. Nothing here reads memory or a clock.
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <type_traits>

#include "core/convert.h"

namespace kamata::core {

struct Vec4 {
  float x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;
};
static_assert(sizeof(Vec4) == 16 && std::is_trivially_copyable_v<Vec4> && std::is_standard_layout_v<Vec4>);

struct Mat4 {
  Vec4 row[4];
};
static_assert(sizeof(Mat4) == 64 && std::is_trivially_copyable_v<Mat4> && std::is_standard_layout_v<Mat4>);

// 0x2CA438, 0x2CA450, 0x2CA468: lane by lane, all four lanes.
inline Vec4 add(const Vec4& a, const Vec4& b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
inline Vec4 subtract(const Vec4& a, const Vec4& b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
inline Vec4 multiply(const Vec4& a, const Vec4& b) { return {a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w}; }

// 0x2CA530: four integers converted to floats, lane by lane (the vector unit's integer to float conversion, vitof0).
inline Vec4 fromIntegers(std::int32_t x, std::int32_t y, std::int32_t z, std::int32_t w) {
  return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), static_cast<float>(w)};
}

// The size of a float as the game's compiled comparisons take it: the value, or its negation when it is below zero (so -0.0 stays
// -0.0, which `absolute` in math_library.h, the library's sign-bit clear, does not keep).
inline float sizeByNegation(float value) { return value < 0.0f ? -value : value; }

// The vector unit's vftoi0: each lane cut to a 32-bit integer, towards zero, and held at the ends of the range for a lane that is out of it
// (convert.h's truncateToInt32; the machine's saturation is read from the instruction's definition, not measured: no float of that size
// reaches it in the windows).
inline std::array<std::int32_t, 4> toIntegers(const Vec4& v) {
  return {truncateToInt32(v.x), truncateToInt32(v.y), truncateToInt32(v.z), truncateToInt32(v.w)};
}

// 0x2CA480: every lane times one scalar.
inline Vec4 scale(const Vec4& a, float s) { return {a.x * s, a.y * s, a.z * s, a.w * s}; }

// 0x2A38F8: a point moved by an offset: the x, y, z lanes added, w one.
inline Vec4 offsetPoint(const Vec4& point, const Vec4& offset) { return {point.x + offset.x, point.y + offset.y, point.z + offset.z, 1.0f}; }

// 0x2CA298: the cross product of the x, y, z lanes; w is zero.
inline Vec4 crossProduct(const Vec4& a, const Vec4& b) {
  return {a.y * b.z - b.y * a.z, a.z * b.x - b.z * a.x, a.x * b.y - b.x * a.y, 0.0f};
}

// The instruction sqrt.s: the correctly rounded root. The compiler's fallback for a NaN result (a call of sqrtf) is not part of it
// (behaviour/arithmetic.md 6.10).
inline float squareRootInstruction(float value) { return std::sqrt(value); }

// 0x2A3E78: the square root of the magnitude of a value (the vector unit's root takes the magnitude; the original's leaf returns it). Used for the distance of a
// sound's source, the sum of three squares.
inline float squareRootOfMagnitude(float value) { return squareRootInstruction(std::fabs(value)); }

// 0x2CA2B8: the inner product of the x, y, z parts of two vectors: the x and y products added, then the z product.
inline float innerProduct(const Vec4& a, const Vec4& b) { return (a.x * b.x + a.y * b.y) + a.z * b.z; }

// The length of the x and z parts of a vector, as the game computes it before a distance (one sqrt.s of the sum of the squares).
inline float horizontalLength(float x, float z) { return squareRootInstruction(x * x + z * z); }

// 0x2CA220: x * row 0 + y * row 1 + z * row 2 + w * row 3, summed in that order, lane by lane.
inline Vec4 transform(const Mat4& m, const Vec4& v) {
  const auto lane = [&](float r0, float r1, float r2, float r3) { return ((r0 * v.x + r1 * v.y) + r2 * v.z) + r3 * v.w; };
  return {lane(m.row[0].x, m.row[1].x, m.row[2].x, m.row[3].x), lane(m.row[0].y, m.row[1].y, m.row[2].y, m.row[3].y),
          lane(m.row[0].z, m.row[1].z, m.row[2].z, m.row[3].z), lane(m.row[0].w, m.row[1].w, m.row[2].w, m.row[3].w)};
}

// 0x2CA410: `end * t + start * (1 - t)`, each product rounded, all four lanes.
inline Vec4 blend(const Vec4& end, const Vec4& start, float t) { return add(scale(end, t), scale(start, 1.0f - t)); }

// 0x2CA498: the matrix with t added to the x, y, z lanes of row 3; w and the other rows unchanged.
inline Mat4 translated(const Mat4& m, const Vec4& t) {
  Mat4 out = m;
  out.row[3].x = m.row[3].x + t.x;
  out.row[3].y = m.row[3].y + t.y;
  out.row[3].z = m.row[3].z + t.z;
  return out;
}

// 0x2CA540
inline Mat4 identity() {
  return {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
}

// 0x2CA2E0: the x, y, z lanes divided by the length of the x, y, z part; w is zero.
//
// Guard (the one game-logic guard the float census asked for, docs/behaviour/arithmetic.md 6.4): a length of zero is not
// divided by. The reciprocal is then the largest finite float, which is what the original produces (its divide returns
// the largest value for a zero divisor), so a zero vector stays zero and a vector so small that its squares vanish keeps
// the direction the original gives it. With plain float the division would give Inf and Inf times 0 gives NaN.
inline Vec4 normalize(const Vec4& v) {
  const float sum = (v.x * v.x + v.y * v.y) + v.z * v.z;
  const float length = squareRootInstruction(sum);
  const float inverse = length > 0.0f ? 1.0f / length : FLT_MAX;
  return {v.x * inverse, v.y * inverse, v.z * inverse, 0.0f};
}

}  // namespace kamata::core
