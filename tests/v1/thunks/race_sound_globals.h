#pragma once
// The words of the game's memory the race's sound loops keep or read (sim/sound_master.h, sim/race_sound_beds.h, sim/car_sound_loops.h; docs/behaviour/car-sound.md 2, slice Q3d-1).
#include <array>
#include <cstdint>

#include "car_effect_globals.h"
#include "sim/car_sound_loops.h"
#include "sim/race_sound_beds.h"
#include "sim/sound_master.h"

namespace kamata::v1::globals {

inline constexpr std::uint32_t kLevelChoicesFromGp = 0x62F0, kLevelTable = 0x1E37468, kLevelTableRamp = 0x40, kLevelTableChoice = 4;
inline constexpr std::uint32_t kFadingHandlesFromGp = 0x5A00, kFadingHandleBytes = 8;

// What the options give the four levels: the choice byte of each and, for each, the halfword of the 16 words of its row.
inline sim::SoundLevelOptions readLevelOptions(Call& call) {
  sim::SoundLevelOptions options;
  for (std::uint32_t ramp = 0; ramp < sim::kOptionLevels; ++ramp) {
    options.choice[ramp] = call.readU8(call.globalPointer() - kLevelChoicesFromGp + ramp);
    for (std::uint32_t choice = 0; choice < sim::kOptionChoices; ++choice)
      options.level[ramp][choice] = static_cast<std::uint16_t>(call.readU16(kLevelTable + ramp * kLevelTableRamp + choice * kLevelTableChoice));
  }
  return options;
}

inline std::array<sim::HandleRef, 5> fadingHandles(Call& call) {
  std::array<sim::HandleRef, 5> handles;
  for (std::uint32_t n = 0; n < handles.size(); ++n) handles[n] = call.globalPointer() - kFadingHandlesFromGp + kFadingHandleBytes * n;
  return handles;
}

// The cars' records and effect voices and the engines' records, from the first car up to (not including) the last. The cars outside the range are left at their defaults (not sounding).
inline std::array<sim::EffectCar, sim::kEngineCars> readCars(Call& call, std::uint32_t first, std::uint32_t last) {
  std::array<sim::EffectCar, sim::kEngineCars> cars{};
  for (std::uint32_t car = first; car < last; ++car) cars[car] = readEffectCar(call, car);
  return cars;
}

inline void readEngines(Call& call, sim::EngineVoiceTable& engines, std::uint32_t first, std::uint32_t last) {
  for (std::uint32_t listener = 0; listener < sim::kEngineListeners; ++listener)
    for (std::uint32_t car = first; car < last; ++car) engines[listener][car] = readEngineSlots(call, engineSlotsAt(car, listener));
}
inline void writeEngines(Call& call, const sim::EngineVoiceTable& engines, std::uint32_t first, std::uint32_t last) {
  for (std::uint32_t listener = 0; listener < sim::kEngineListeners; ++listener)
    for (std::uint32_t car = first; car < last; ++car) writeEngineSlots(call, engineSlotsAt(car, listener), engines[listener][car]);
}

inline sim::CarEffectState readEffectState(Call& call, std::uint32_t first, std::uint32_t last) {
  sim::CarEffectState effects;
  for (std::uint32_t car = first; car < last; ++car) effects.cars[car] = readCarEffectVoices(call, car);
  effects.passing = readPassingPool(call);
  effects.road = call.globalPointer() - kRoadHandleFromGp;
  for (std::uint32_t n = 0; n < effects.rain.size(); ++n) effects.rain[n] = call.globalPointer() - kRainHandlesFromGp + 4 * n;
  return effects;
}

}  // namespace kamata::v1::globals
