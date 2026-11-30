#pragma once
// The handle words of the cars' sound (docs/behaviour/car-sound.md 5): the original keeps them in its tables (the engines' 32 for each car and listener, the cars' own voices', wind,
// tyre, surface and ride, the passing pool, the road, the rain, the beds, the jingle and the fading voices) and names each by its address; here each is a `HandleRef` after the
// voices' and the game's (sound_record.h), by its place, and the words are `SoundState::carHandles`. The refs are a function of the place, so a state of zeros gets them from
// `bindCarHandles`, once: `sim::setup` and the loaders of an image of the original's memory (V1, V4) bind, and the cars' sound's tick does not.
#include <array>
#include <cstddef>
#include <cstdint>

#include "sim/car_effect_state.h"
#include "sim/engine_bank.h"
#include "sim/sound_record.h"

namespace kamata::sim::car_handle {

inline constexpr HandleRef kFirst = kGameHandleRef + 1;
inline constexpr std::size_t kEngines = kEngineListeners * kEngineCars * kEngineSets * kEngineParts;
// The tyre handles are the two players' only: the table at gp - 0x5A48 runs on into the words of the beds, the rain and the fading voices for the other cars, which do not use them.
inline constexpr std::size_t kBodies = kEngineCars * kCarBodyVoices, kTyres = 2, kBeds = 2, kFading = 5, kRain = 2;
inline constexpr std::size_t kEnginesAt = 0, kBodiesAt = kEnginesAt + kEngines, kWindAt = kBodiesAt + kBodies, kTyreAt = kWindAt + kEngineCars, kSurfaceAt = kTyreAt + kTyres,
                             kRideAt = kSurfaceAt + kEngineCars, kPassingAt = kRideAt + kEngineCars, kRoadAt = kPassingAt + kPassingVoices, kRainAt = kRoadAt + 1, kBedsAt = kRainAt + kRain,
                             kJingleAt = kBedsAt + kBeds, kFadingAt = kJingleAt + 1, kCount = kFadingAt + kFading;

// No handle: a car beyond the two players has no tyre handle, and the table's words for it are another sound's. The tyres' sound reads the first two cars only (`soundCarTyre` takes
// the listener's number), and the state's tables refuse this ref, so a read of it would stop the run.
inline constexpr HandleRef kNone = 0;

constexpr HandleRef of(std::size_t index) { return kFirst + static_cast<HandleRef>(index); }
constexpr bool names(HandleRef ref) { return kFirst <= ref && ref < kFirst + kCount; }
constexpr std::size_t indexOf(HandleRef ref) { return ref - kFirst; }

constexpr HandleRef engine(std::size_t listener, std::size_t car, std::size_t set, std::size_t part) {
  return of(kEnginesAt + ((listener * kEngineCars + car) * kEngineSets + set) * kEngineParts + part);
}
constexpr HandleRef body(std::size_t car, std::size_t part) { return of(kBodiesAt + car * kCarBodyVoices + part); }
constexpr HandleRef wind(std::size_t car) { return of(kWindAt + car); }
constexpr HandleRef tyre(std::size_t car) { return of(kTyreAt + car); }
constexpr HandleRef surface(std::size_t car) { return of(kSurfaceAt + car); }
constexpr HandleRef ride(std::size_t car) { return of(kRideAt + car); }
constexpr HandleRef passing(std::size_t place) { return of(kPassingAt + place); }
constexpr HandleRef road() { return of(kRoadAt); }
constexpr HandleRef rain(std::size_t n) { return of(kRainAt + n); }
constexpr HandleRef bed(std::size_t n) { return of(kBedsAt + n); }
constexpr HandleRef jingle() { return of(kJingleAt); }
constexpr HandleRef fading(std::size_t n) { return of(kFadingAt + n); }

}  // namespace kamata::sim::car_handle

namespace kamata::sim {

// Gives every handle of the cars' engines and effects the ref of its place.
inline void bindCarHandles(std::array<std::array<EngineVoiceSlots, kEngineCars>, kEngineListeners>& engines, CarEffectState& effects) {
  for (std::size_t listener = 0; listener < kEngineListeners; ++listener)
    for (std::size_t car = 0; car < kEngineCars; ++car)
      for (std::size_t set = 0; set < kEngineSets; ++set)
        for (std::size_t part = 0; part < kEngineParts; ++part) engines[listener][car].handles[set][part] = car_handle::engine(listener, car, set, part);
  for (std::size_t car = 0; car < kEngineCars; ++car) {
    CarEffectVoices& voices = effects.cars[car];
    for (std::size_t part = 0; part < kCarBodyVoices; ++part) voices.body[part] = car_handle::body(car, part);
    voices.wind = car_handle::wind(car);
    voices.tyre = car < car_handle::kTyres ? car_handle::tyre(car) : car_handle::kNone;
    voices.surface = car_handle::surface(car);
    voices.ride = car_handle::ride(car);
  }
  for (std::size_t place = 0; place < kPassingVoices; ++place) effects.passing[place].handle = car_handle::passing(place);
  effects.road = car_handle::road();
  for (std::size_t n = 0; n < effects.rain.size(); ++n) effects.rain[n] = car_handle::rain(n);
}

}  // namespace kamata::sim
