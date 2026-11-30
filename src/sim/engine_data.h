#pragma once
// Ways of reading the engine data (engine_data_record.h) where the original's tables share words, and the 0x213338 torque curve over it.
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/bucket_table.h"
#include "sim/engine_data_record.h"

namespace kamata::sim {

// What a stage that reads the gear tables did: it ran, or it stopped because a gear it was to look up is not one of the tables' words (the original
// would read the words after the table; the thunk reports it and nothing was stored).
enum class GearTableRead { Done, GearOutsideTables };

// A gear the tables can be asked about. The original indexes them with the car's gear unchecked; a gear outside the tables reads the neighbouring
// words, which the stages report instead of reading.
inline bool gearInTables(std::uint32_t gear) { return gear < kMaxGears; }

// The torque curve as 21 values, the way 0x213338 reads it: a revs value past the last bucket takes the twenty-first word, which in the original's
// block is the first gear's ratio (the curve's 20 words end where the ratios begin; fields-engine-data.md 1). Assumed: the game never meant it as a
// curve value, but the original reads it, so the kernel does.
inline std::array<float, 21> torqueCurveTable(const EngineData& data) {
  std::array<float, 21> table;
  for (std::size_t i = 0; i < data.torqueCurve.size(); ++i) table[i] = data.torqueCurve[i];
  table[20] = data.gearRatios[0];
  return table;
}

// 0x213338: the torque curve at `x`; `revs` is the offset the interpolation counts from (the car's revs).
inline float torqueCurveAt(const EngineData& data, float x, float revs) { return interpolateBuckets500(x, torqueCurveTable(data), revs); }

// The lane of the shift revs that is also the revs at or below which an automatic gearbox goes down a gear (fields-engine-data.md 2).
inline constexpr std::size_t kDownshiftLane = kMaxGears - 1;
inline float downshiftRevs(const EngineData& data) { return data.shiftRevs[kDownshiftLane]; }

}  // namespace kamata::sim
