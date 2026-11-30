#pragma once
// 0x204F90: how soon the cars listed beside a car (up to seven) would reach it, and which two are the soonest. For each listed car the
// gap along the track (extentGap, less a weight for the car) is divided by the speed at which the horizontal distance between the two
// is closing (its change over the time step, from the positions of last tick to those of now); a car that is not closing gets no time.
// The times between 0 and 1.5 are kept for the two soonest, with a value of each car; the values are kept sorted, and the lead is set
// by the last listed car that has no flag of its own. The roles are assumed. Pure function of values; where the values live is in
// tests/v1/thunks/thunk_204f90.cpp and docs/behaviour/fields-car.md.
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "core/vec4.h"
#include "sim/bubble_sort.h"
#include "sim/course.h"

namespace kamata::sim {

inline constexpr std::int32_t kMaxListedCars = 7;
inline constexpr std::int32_t kMaxSoonest = 2;
inline constexpr float kSoonestBelow = 1.5f;  // an immediate of the instructions


struct ListedCar {
  CarExtent extent;
  std::int32_t weight;             // the car's word for this one, turned into a float
  core::Vec4 position, lastPosition;
  bool hasFlag;                    // the listed car's flag word is not zero
  float lateral;                   // the listed car's lateral position, kept for the soonest
};

struct ApproachInputs {
  CarExtent extent;
  core::Vec4 position, lastPosition;
  std::array<ListedCar, kMaxListedCars> cars;
  std::int32_t listed;             // how many of them (the list ends at a null pointer); under 1 the function does nothing
  float weightScale, timeStep;
  float speed, speedScale;         // the car's speed times the scale is the gap under which a car that is not closing still sets the lead
  float leadStart;                 // the lead before any car sets it
  float soonestStart;              // the time the two soonest start from
  std::int32_t count;              // how many soonest values are kept so far: 0 to 2 (the sort of the original reads that many words)
  std::array<float, kMaxSoonest> values;
};

struct Approach {
  bool hadCars;                    // the list was not empty
  float lead;
  std::int32_t count;
  std::array<float, kMaxSoonest> values;
};

inline float distanceBetween(const core::Vec4& a, const core::Vec4& b) {
  const core::Vec4 apart = core::subtract(a, b);
  return core::horizontalLength(apart.x, apart.z);
}

inline Approach approachCars(const ApproachInputs& in) {
  Approach out{};
  out.lead = in.leadStart;
  out.count = in.count;
  out.values = in.values;
  if (in.listed < 1) return out;
  out.hadCars = true;
  std::array<float, kMaxListedCars> times{};
  for (std::int32_t i = 0; i < in.listed; ++i) {
    const ListedCar& car = in.cars[static_cast<std::size_t>(i)];
    const float gap = static_cast<float>(car.weight) * in.weightScale -
                      extentGap(in.extent.forward, in.extent.backward, car.extent.forward, car.extent.backward, false);
    const float closing = (distanceBetween(in.position, car.position) - distanceBetween(in.lastPosition, car.lastPosition)) / in.timeStep;
    if (closing < 0.0f) times[static_cast<std::size_t>(i)] = gap / -closing;
    const float time = times[static_cast<std::size_t>(i)];
    if (car.hasFlag) continue;
    if (time != 0.0f) out.lead = time;
    else if (gap < in.speed * in.speedScale) out.lead = -closing;
  }
  float soonest = in.soonestStart, second = in.soonestStart;  // the two soonest times: second is the later of them
  for (std::int32_t i = 0; i < kMaxListedCars; ++i) {
    const float time = times[static_cast<std::size_t>(i)];
    if (!(time < kSoonestBelow) || !(0.0f < time)) continue;
    if (time < second) {
      second = time;
      out.values[1] = in.cars[static_cast<std::size_t>(i)].lateral;
      if (out.count < kMaxSoonest) ++out.count;
    }
    if (second < soonest) {
      std::swap(second, soonest);
      std::swap(out.values[0], out.values[1]);
    }
  }
  if (out.count > 1) bubbleSort(out.values, out.count, [](float later, float earlier) { return later < earlier; });
  return out;
}

}  // namespace kamata::sim
