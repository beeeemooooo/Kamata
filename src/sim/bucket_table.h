#pragma once
// 0x213338: linear interpolation in a table with one value every 500 units (the role is assumed: a curve indexed by a
// quantity measured in hundreds). A pure function of values; the stage that reads the engine data's curve with it is torqueCurveAt (engine_stage.h).
#include <cstddef>
#include <cstdint>
#include <span>

namespace kamata::sim {

// The bucket is 0 when x <= 500, otherwise the first i in 1..19 with x <= (i + 1) * 500, and 20 when there is none; `upper`
// is (bucket + 1) * 500 for buckets 0 to 19 (500 for bucket 0) and 10000, the last bound tested, for bucket 20.
//   result = table[bucket] + ((below - table[bucket]) * (upper - offset)) / 500
// where below is table[bucket - 1], or 0 for buckets 0 and 1. `table` holds 21 values. A NaN x lands in bucket 20.
inline float interpolateBuckets500(float x, std::span<const float, 21> table, float offset) {
  float upper = 500.0f;
  std::int32_t bucket = 0;
  if (!(x <= upper)) {
    const float step = upper;
    for (bucket = 1; bucket < 20; ++bucket) {
      upper = static_cast<float>(bucket + 1) * step;
      if (x <= upper) break;
    }
  }
  const float below = bucket - 1 > 0 ? table[static_cast<std::size_t>(bucket - 1)] : 0.0f;
  const float at = table[static_cast<std::size_t>(bucket)];
  return at + ((below - at) * (upper - offset)) / 500.0f;
}

}  // namespace kamata::sim
