#pragma once
// 0x2118B8: the angle of the vector (x, y) from a table of the arctangent, as the game computes it (it never calls the
// library atan2). `atan2FromTable(y, x, table)`: `table(i)` returns entry i of the game's table of atan(i / 16383), i in 0 to
// 16383. The table is data of the game (static, 16384 floats, read from the disc by the loader into SimData: simstate 3.1);
// a lookup callable is the interim way to hand it in without copying 64 KB per call. The index is |truncate(16383 * ratio)|
// where ratio is the smaller of |y/x| and |x/y|. Quadrants and axes are the branches below.
//
// Ours: the index is clamped to the table (0 to 16383). Only a NaN or infinite input can leave it, and the original then
// reads past its table; plain float must not (plan 6.1, "rule for a new difference").
#include <concepts>
#include <cstdint>

#include "core/angle.h"
#include "core/convert.h"

namespace kamata::core {

inline constexpr std::int32_t kAtanTableLastIndex = 16383;

namespace detail {
// The original negates a non-positive index and keeps a positive one.
inline std::int32_t tableIndex(float ratio) {
  const std::int32_t i = truncateToInt32(static_cast<float>(kAtanTableLastIndex) * ratio);
  const std::int32_t magnitude = i > 0 ? i : static_cast<std::int32_t>(0u - static_cast<std::uint32_t>(i));
  return magnitude < 0 || magnitude > kAtanTableLastIndex ? kAtanTableLastIndex : magnitude;
}
}  // namespace detail

template <class Table>
  requires std::invocable<Table, std::int32_t>
float atan2FromTable(float y, float x, Table table) {
  if (x == 0.0f) {
    if (0.0f < y) return kHalfPi;
    if (y < 0.0f) return -kHalfPi;
    return 0.0f;
  }
  if (y == 0.0f) return 0.0f < x ? 0.0f : kPi;  // along the negative x axis
  const float magnitudeX = x < 0.0f ? -x : x;
  const float magnitudeY = y < 0.0f ? -y : y;
  float angle;
  if (magnitudeY < magnitudeX) {
    const float t = table(detail::tableIndex(y / x));
    angle = 0.0f < x ? t : kPi - t;
  } else {
    const float t = table(detail::tableIndex(x / y));
    angle = 0.0f < x ? kHalfPi - t : t + kHalfPi;
  }
  return y < 0.0f ? -angle : angle;
}

}  // namespace kamata::core
