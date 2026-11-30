#pragma once
// The engine data a car points at (the car's `engineData` reference): the torque curve, the gears and the engine's scalars. A record kind of its own
// (docs/behaviour/simstate.md 7.10.1 d): the car keeps the reference, the loader of K2 reads this block from the disc, and the stages of the engine
// and the gearbox only read it. The table is docs/behaviour/fields-engine-data.md; the field map is tests/v1/thunks/engine_data_map.h.
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::sim {

// The most gears a car can have: the gear tables hold this many words.
inline constexpr std::size_t kMaxGears = 8;

struct EngineData {
  // The torque at the revs, one value every 500 revs (bucket_table.h reads it as 21 values: the last is a word of `gearRatios`, engine_data.h).
  std::array<float, 20> torqueCurve;
  std::array<float, kMaxGears> gearRatios;
  float driveScale;             // scales the torque that goes to the wheels and the speed the wheels would have
  std::int32_t gearCount;
  float redline;                // the revs never go above this
  float idle;                   // nor below this
  float outputScale;            // the output revs are the revs times this
  float inertia;
  float drag;                   // scales the engine braking
  // The revs at which each gear is left for the next one. The last word is also the revs at or below which an automatic gearbox goes down a gear
  // (the original reads both from the same word): one member, the code says which lane (engine_data.h's `downshiftRevs`).
  std::array<float, kMaxGears> shiftRevs;
  float brakeGain;              // scales the force of the brake (0x211268)
};

}  // namespace kamata::sim
