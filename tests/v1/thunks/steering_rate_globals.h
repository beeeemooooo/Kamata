#pragma once
// The game's floats the two steering-rate entries of 0x20FFA8 read (gp - 0x7AF8 to gp - 0x7AB4), named once (docs/behaviour/simstate.md 7.6), and the
// words of a car's records that they read lazily: the handling record's time constant and the tuning record's four floats.
#include <cstdint>

#include "car_body_map.h"
#include "car_map.h"
#include "car_spec_map.h"
#include "handling_map.h"
#include "sim/steering_rate_stage.h"
#include "thunk.h"

namespace kamata::v1::globals {

inline sim::SteeringRateConstants steeringRateConstants(Call& call) {
  const std::uint32_t gp = call.globalPointer();
  const auto f = [&](std::uint32_t fromGp) { return call.readFloat(gp - fromGp); };
  return {f(0x7AF8), f(0x7AF4),
          {f(0x7AF0), f(0x7AEC)}, {f(0x7AE8), f(0x7AE4)},
          {f(0x7AE0), f(0x7ADC)}, {f(0x7AD8), f(0x7AD4)},
          {f(0x7AD0), f(0x7ACC), f(0x7AC8)},
          f(0x7AC4), f(0x7AC0), f(0x7ABC),
          f(0x7AB8), f(0x7AB4)};
}

// The handling record's time constant and the tuning record's floats, from the words of the car that name them. The tuning ref is 4 bytes before the
// specification's data (car_spec_map.h's offsets are the data's), so a word of the tuning record is the specification's plus 4.
inline constexpr std::uint32_t kHandlingWordInCar = KAMATA_GAME_OFFSET(kCarBodyMap, sim::CarBody, handling), kTuningWordInCar = KAMATA_GAME_OFFSET(kCarBodyMap, sim::CarBody, corneringTuning);
inline constexpr std::uint32_t kTuningBias = 4;
inline float steeringTimeConstant(Call& call, std::uint32_t car) {
  return call.readFloat(call.readU32(car + kHandlingWordInCar) + KAMATA_GAME_OFFSET(kHandlingMap, sim::Handling, timeConstant));
}
inline sim::SteeringRateTuning steeringRateTuning(Call& call, std::uint32_t car) {
  const std::uint32_t tuning = call.readU32(car + kTuningWordInCar) + kTuningBias;
  const auto word = [&](std::uint32_t specOffset) { return call.readFloat(tuning + specOffset); };
  return {word(KAMATA_GAME_OFFSET(kCarSpecMap, sim::CarSpec, lookAhead)), word(KAMATA_GAME_OFFSET(kCarSpecMap, sim::CarSpec, steerBlend)),
          word(KAMATA_GAME_OFFSET(kCarSpecMap, sim::CarSpec, steerMix)), word(KAMATA_GAME_OFFSET(kCarSpecMap, sim::CarSpec, steerResponse))};
}

}  // namespace kamata::v1::globals
