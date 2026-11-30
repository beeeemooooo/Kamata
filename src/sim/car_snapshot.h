#pragma once
// 0x216920: a car copied into a record (the form in which the game keeps a car's state for a replay or a ghost: assumed from what is
// copied): a flag that a level is over a threshold, the level, a 16-bit integer from a float, three vectors, the speed and two 16-bit
// integers. Ported from the instruction order; the roles are assumed. Pure function of values; where the values live is in
// tests/v1/thunks/thunk_216920.cpp and docs/behaviour/fields-car.md.
#include <cstdint>

#include "core/convert.h"
#include "core/vec4.h"

namespace kamata::sim {

struct CarSnapshotInputs {
  float level;
  float levelThreshold;
  float scalar;           // converted to an unsigned integer, of which the low 16 bits are kept
  core::Vec4 first, second, third;
  float speed;
  std::uint16_t node, other;
};

struct CarSnapshot {
  bool aboveThreshold;
  float level;
  std::uint16_t scalar;
  core::Vec4 first, second, third;
  float speed;
  std::uint16_t node, other;
};

inline CarSnapshot makeCarSnapshot(const CarSnapshotInputs& in) {
  return {in.levelThreshold < in.level,
          in.level,
          static_cast<std::uint16_t>(core::truncateToUint32(in.scalar)),
          in.first,
          in.second,
          in.third,
          in.speed,
          in.node,
          in.other};
}

}  // namespace kamata::sim
