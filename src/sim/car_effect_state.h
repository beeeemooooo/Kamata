#pragma once
// What the cars' tyre, wind, surface, collision and passing sounds keep between ticks (docs/behaviour/car-sound.md 2, slice Q3c-4): the handles their voices are held by
// and the small counters that time them. The tables are contiguous arrays of 20 cars in the game's memory (0x1D9C108 to 0x1D9C730 and a few words of the data section); here
// they are one record for each car. Handles are `HandleRef`s (sound_record.h), as in `EngineVoiceSlots`; their words are in the sound tables. The roles are assumed.
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/engine_bank.h"
#include "sim/sound_record.h"

namespace kamata::sim {

inline constexpr std::size_t kCarBodyVoices = 8, kPassingVoices = 4;

// One car's voices of the effects.
struct CarEffectVoices {
  std::array<HandleRef, kCarBodyVoices> body{};  // 0x1D9C218 + 0x20 a car: the eight voices of a car's own sound (0x29C2C8 sets or starts them, 0x29C438 stops them)
  HandleRef wind = 0;                           // 0x1D9C498 + 4 a car: the car's wind (group 0x75; 0x29C488, 0x29C568)
  HandleRef tyre = 0;                           // gp - 0x5A48 + 4 a car: the car's tyre sound (group 0x6A; 0x29CB88)
  HandleRef surface = 0;                        // 0x1D9C588 + 4 a car: the surface under the car (groups 0x68, 0x69; 0x29D150, 0x29D3C8, 0x29D850)
  std::int32_t surfaceTimer = 0, surfaceKind = 0;  // 0x1D9C4E8 + 8 a car and the word after it: the ticks the surface sound holds and what it is (a surface number, 99 or 100)
  std::int32_t rideTimer = 0, rideActive = 0;   // 0x1D9C128 + 0xC a car and the next word: the ticks the ride sound (group 0x76) holds and whether it is on
  HandleRef ride = 0;                           // the word after those: the ride sound's handle
  std::int32_t markNode = 0;                    // 0x1D9C690 + 4 a car: the course node of the last mark sound (-1 none; 0x29CE10)
  std::int32_t markDelay = 0;                   // 0x1D9C6E0 + 4 a car: the ticks until the next one (-1 stays)

  bool operator==(const CarEffectVoices&) const = default;
};

// A voice of the pool of passing cars: the car it sounds for (0x1D9C108 + 8 a place) and its handle.
struct PassingVoice {
  std::int32_t car = 0;
  HandleRef handle = 0;

  bool operator==(const PassingVoice&) const = default;
};

struct CarEffectState {
  std::array<CarEffectVoices, kEngineCars> cars;
  std::array<PassingVoice, kPassingVoices> passing;  // 0x1D9C108
  HandleRef road = 0;                                // gp - 0x62E8: the road's noise (0x29DE90)
  std::array<HandleRef, 2> rain{};                   // 0x334C40, 0x334C44: the two voices of the rain (0x29E6E8)
  std::int32_t toggle = 0;                           // 0x3343C0: the word 0x29D3C8 flips after a request (0 or 1)

  bool operator==(const CarEffectState&) const = default;
};

}  // namespace kamata::sim
