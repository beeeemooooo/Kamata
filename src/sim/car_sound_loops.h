#pragma once
// The loops over the cars of the main loop's sound call (docs/behaviour/car-sound.md 1 and 2, slice Q3d-1): for each view the first cars' sound (0x29E8C8) and the others'
// (0x29ED90, the six nearest chosen by 0x29EC50), and the stops of a car's voices (0x29B718, 0x29F1D0, 0x29F270, 0x29C650). Each is the body of one function of the original
// (its address in the comment), in the original's order of calls and writes. The loops hold the decisions, the order and the writes to a car's record; what a car's sound makes of
// the record (the hearing, the engine, the effects) is the callees', asked through `Calls` by meaning, so that the loops are not bound to the constants those need (the loader reads
// them, Q3d-2). The roles are assumed from the arithmetic.
//
// `Calls` is a type that satisfies `CarCalls` (below).
#include <array>
#include <concepts>
#include <cstdint>

#include "core/convert.h"
#include "sim/car_effect_inputs.h"
#include "sim/car_effect_state.h"
#include "sim/car_body_voices.h"
#include "sim/car_contact_voices.h"
#include "sim/car_mark_voices.h"
#include "sim/passing_voices.h"
#include "sim/race_ambience_voices.h"
#include "sim/engine_bank.h"
#include "sim/sound_space.h"

namespace kamata::sim {

// The cars of the sound call: the two players' and the 18 others'.
inline constexpr std::size_t kSoundPlayers = 2, kSoundOthers = 18;
static_assert(kSoundPlayers + kSoundOthers == kEngineCars);

// What the loops ask of the callees, one member for each function of the original that makes a car's sound with the record as it is now (the arguments are those the original
// passes, in its order: a callee that does not read one ignores it, and the V0 harness's callee forwards them all to the generated function):
//   bool hear(view, car, EffectCar&)           0x2A1748: the car's distance, closing, pan, pitch offset and angles from the view's listener are set in the record; true when the
//                                              two are at one place on the ground
//   void engine(view, car, const EffectCar&)   0x29AC38 with the record's set, revs, pitch offset, pan, distance, loudness and mark loudness
//   void roadNoise(car)                        0x29DE90
//   void body(car, const EffectCar&, volume)   0x29C2C8 with the record's distance, pitch, the volume, pitch offset and pan
//   void wind(car, const EffectCar&)           0x29C488 with the record's distance, pitch offset and pan, the base pitch and the full volume
//   void landing(car, view), contact(car, view)  0x29D850, 0x29D3C8
//   void surface(car, view)                    0x29D150
//   void tyre(view)                            0x29CB88
//   void passing(car, view), marks(car, view)  0x29C700, 0x29CE10
//   void mark(car), rain(car)                  0x29E6B8, 0x29E6E8
template <class C>
concept CarCalls = requires(C& calls, EffectCar& record, const EffectCar& heard, std::int32_t n) {
  { calls.hear(n, n, record) } -> std::convertible_to<bool>;
  calls.engine(n, n, heard);
  calls.roadNoise(n);
  calls.body(n, heard, n);
  calls.wind(n, heard);
  calls.landing(n, n);
  calls.contact(n, n);
  calls.surface(n, n);
  calls.tyre(n);
  calls.passing(n, n);
  calls.marks(n, n);
  calls.mark(n);
  calls.rain(n);
};

using EngineVoiceTable = std::array<std::array<EngineVoiceSlots, kEngineCars>, kEngineListeners>;  // [listener][car]

// 0x29B718: every voice of a car's engine is stopped for each listener (the parts of both sets, in order), and its record cleared: no set sounded, no part held or doing anything.
template <SoundTables Tables>
void stopCarEngine(Tables& tables, EngineVoiceTable& slots, std::size_t car) {
  for (auto& listener : slots) {
    EngineVoiceSlots& mine = listener[car];
    for (std::size_t part = 0; part < kEngineParts; ++part)
      for (std::size_t set = 0; set < kEngineSets; ++set) stopHandleAt(tables, mine.handles[set][part]);
    mine.set = -1;
    mine.held = {};
    mine.state = {};
  }
}

// 0x29C650: the four passing voices are stopped and free.
template <SoundTables Tables>
void stopPassingVoices(Tables& tables, std::array<PassingVoice, kPassingVoices>& pool) {
  for (PassingVoice& voice : pool) {
    stopHandleAt(tables, voice.handle);
    voice.car = -1;
  }
}

// 0x29F270: the engines of the 18 cars after the players' are stopped.
template <SoundTables Tables>
void stopOtherEngines(Tables& tables, EngineVoiceTable& slots) {
  for (std::size_t car = kSoundPlayers; car < kEngineCars; ++car) stopCarEngine(tables, slots, car);
}

// The farthest a car is chosen as one of the nearest, and how many are chosen.
inline constexpr float kNearestReach = 800.0f;
inline constexpr std::size_t kNearestCount = 6;

// 0x29EC50: the numbers (from the first of the 18 others, 0) of the six nearest of them that sound and are less than 800 away, nearest first (-1 where fewer). A car that ties with
// one chosen goes after it.
inline std::array<std::int32_t, kNearestCount> nearestOthers(const std::array<EffectCar, kEngineCars>& cars) {
  std::array<std::int32_t, kNearestCount> chosen;
  chosen.fill(-1);
  std::array<float, kNearestCount> distance{};
  for (std::size_t other = 0; other < kSoundOthers; ++other) {
    const EffectCar& car = cars[kSoundPlayers + other];
    if (car.active == 0 || !(car.distance < kNearestReach)) continue;
    const float d = car.distance;
    const std::int32_t number = static_cast<std::int32_t>(other);
    if (chosen[0] == -1) {
      chosen[0] = number;
      distance[0] = d;
      continue;
    }
    std::size_t at = 0;
    for (;;) {
      if (d < distance[at]) {
        for (std::size_t k = kNearestCount - 1; k > at; --k) {
          chosen[k] = chosen[k - 1];
          distance[k] = distance[k - 1];
        }
        chosen[at] = number;
        distance[at] = d;
        break;
      }
      if (++at >= kNearestCount) break;
      if (chosen[at] == -1) {
        chosen[at] = number;
        distance[at] = d;
        break;
      }
    }
  }
  return chosen;
}

// The game's mode word of the sound (0x1E37440, a signed byte: 0 one screen, 1 the two-player split, 2 and over the end) and the byte that keeps the effects off (0x1E373D0).
struct CarSoundMode {
  std::int8_t mode = 0;
  bool effectsOff = false;
};

// What the loops read and write of the cars: their records, the two listeners', each car's effect voices and engine records.
struct CarSoundWorld {
  std::array<EffectCar, kEngineCars>& cars;
  std::array<EffectListener, 2>& listeners;
  CarEffectState& effects;
  EngineVoiceTable& engines;
  CarSoundMode mode;
  ConeConstants cone;
  std::int32_t ringNodes;
};

// The pan the engine and the effects are given: the half above the middle is mirrored.
inline std::int32_t mirroredPan(std::int32_t pan) { return pan < 0x80 ? pan : 0xFF - pan; }

// The mark loudness of a car for a listener, from the angle between its heading and the view's (0x29CAD0 over the record, the listener and the car's own heading).
inline float markLoudnessOf(const EffectCar& car, const EffectListener& listener, const ConeConstants& cone) {
  return headingMatch(car.azimuth, listener.angle, car.heading, cone);
}

// A car's records after the first two cars are heard with the two-player split: when the two are not at one place the loudness factors are made from the angles; otherwise the car is
// heard at the middle at full level (the pitch word 0x8000, the pan 0x40, both loudness 1).
inline void setFirstCarTail(EffectCar& car, const EffectListener& listener, bool coincident, std::int8_t mode, const ConeConstants& cone) {
  if (!coincident && mode == 1) {
    car.loudness = kPassingLoudness;
    car.markLoudness = markLoudnessOf(car, listener, cone);
  } else {
    car.pitchOffset = 0x8000;
    car.markLoudness = 1.0f;
    car.pan = 0x40;
    car.loudness = 1.0f;
  }
}

// 0x29E8C8: the sound of the first two cars for the listener of view `view`. A car that sounds (and, with the mode not 0, or when it is the view's) is heard (the record's tail), its
// engine sounds, its road noise (when the second car does not exist), its own voices or their stop, its wind or its stop, the landing or the contact the listener noted, the timers
// of the surface and the ride, the surface sound, the tyres (one screen), the passing, the marks and (unless the effects are off) the car's mark and the rain.
template <SoundTables Tables, CarCalls Calls>
void soundFirstCars(Tables& tables, Calls& calls, CarSoundWorld& w, std::int32_t view) {
  EffectListener& listener = w.listeners[static_cast<std::size_t>(view)];
  for (std::int32_t car = 0; car < static_cast<std::int32_t>(kSoundPlayers); ++car) {
    EffectCar& record = w.cars[static_cast<std::size_t>(car)];
    CarEffectVoices& voices = w.effects.cars[static_cast<std::size_t>(car)];
    if (record.active == 0 || !(w.mode.mode != 0 || car == view)) continue;
    const bool coincident = calls.hear(view, car, record);
    setFirstCarTail(record, listener, coincident, w.mode.mode, w.cone);
    record.pan = mirroredPan(record.pan);
    calls.engine(view, car, record);
    if (w.cars[1].active == 0) calls.roadNoise(car);
    if (record.kind - 2u < 2u) calls.body(car, record, record.bodyVolume);
    else stopCarBodyVoices(tables, voices);
    if (record.kind == 3) calls.wind(car, record);
    else stopCarWind(tables, voices);
    if (listener.noted != kNotedNone) {
      if (listener.noted == kNotedLanding) calls.landing(car, view);
      else calls.contact(car, view);
      listener.noted = kNotedNone;
    }
    if (voices.surfaceTimer != 0 && --voices.surfaceTimer == 0) stopHandleAt(tables, voices.surface);
    if (0 < voices.rideTimer && --voices.rideTimer == 0) stopHandleAt(tables, voices.ride);
    if (record.surface != 0) {
      calls.surface(car, view);
      if (record.surface == 2) record.surface = 0;
    }
    if (w.mode.mode == 0) calls.tyre(view);
    calls.passing(car, view);
    calls.marks(car, view);
    if (!w.mode.effectsOff) {
      calls.mark(car);
      calls.rain(car);
    }
  }
}

// How far above or below the listener a car is, and how near in distance, for its distance to be made greater (0x29ED90), and the nodes of the ring it must be apart.
inline constexpr float kFarHeight = 10.0f, kNearDistance = 400.0f, kFarFloor = 100.0f, kFarFactor = 4.0f, kHalfVolume = 0.5f;
inline constexpr std::int32_t kApartNodes = 0x118;

// 0x29ED90: the sound of the 18 other cars for the listener of view `view`. Each that sounds is heard; one nearer than 400 that is more than 0x118 nodes away round the ring and
// more than 10 above or below the listener has its distance made four times greater (at least 100); its own voices sound at half volume, or stop. The cars that are not among the
// six nearest have their engines stopped; the six nearest sound their engines (the farthest of them last); and, unless the effects are off, each car's passing, ride timer, surface
// sound and mark.
template <SoundTables Tables, CarCalls Calls>
void soundOtherCars(Tables& tables, Calls& calls, CarSoundWorld& w, std::int32_t view) {
  const EffectListener& listener = w.listeners[static_cast<std::size_t>(view)];
  for (std::int32_t other = 0; other < static_cast<std::int32_t>(kSoundOthers); ++other) {
    const std::int32_t car = other + static_cast<std::int32_t>(kSoundPlayers);
    EffectCar& record = w.cars[static_cast<std::size_t>(car)];
    if (record.active == 0) continue;
    const bool coincident = calls.hear(view, car, record);
    if (record.distance < kNearDistance && kApartNodes < ringDistance(listener.node, record.node, w.ringNodes)) {
      const float height = listener.position.y - record.position.y;
      if (0.0f < height ? kFarHeight < height : kFarHeight < -height) {
        const float farther = record.distance * kFarFactor;
        record.distance = farther <= kFarFloor ? kFarFloor : farther;
      }
    }
    record.markLoudness = 1.0f;
    record.loudness = 1.0f;
    if (!coincident) {
      record.loudness = kPassingLoudness;
      record.markLoudness = markLoudnessOf(record, listener, w.cone);
    }
    if (record.kind - 2u < 2u) calls.body(car, record, core::softFloatToInt32(static_cast<float>(record.bodyVolume) * kHalfVolume));
    else stopCarBodyVoices(tables, w.effects.cars[static_cast<std::size_t>(car)]);
  }
  const std::array<std::int32_t, kNearestCount> nearest = nearestOthers(w.cars);
  for (std::int32_t other = 0; other < static_cast<std::int32_t>(kSoundOthers); ++other) {
    const std::int32_t car = other + static_cast<std::int32_t>(kSoundPlayers);
    if (w.cars[static_cast<std::size_t>(car)].active == 0) continue;
    bool chosen = false;
    for (const std::int32_t number : nearest) chosen = chosen || number == other;
    if (!chosen) stopCarEngine(tables, w.engines, static_cast<std::size_t>(car));
  }
  for (const std::int32_t number : nearest) {
    if (number == -1) continue;
    const std::int32_t car = number + static_cast<std::int32_t>(kSoundPlayers);
    EffectCar& record = w.cars[static_cast<std::size_t>(car)];
    record.pan = mirroredPan(record.pan);
    calls.engine(view, car, record);
  }
  if (w.mode.effectsOff) return;
  for (std::int32_t other = 0; other < static_cast<std::int32_t>(kSoundOthers); ++other) {
    const std::int32_t car = other + static_cast<std::int32_t>(kSoundPlayers);
    EffectCar& record = w.cars[static_cast<std::size_t>(car)];
    CarEffectVoices& voices = w.effects.cars[static_cast<std::size_t>(car)];
    if (record.active == 0) continue;
    calls.passing(car, view);
    if (0 < voices.rideTimer && --voices.rideTimer == 0) stopHandleAt(tables, voices.ride);
    if (record.surface != 0) {
      calls.surface(car, view);
      if (record.surface == 2) record.surface = 0;
    }
    calls.mark(car);
  }
}

// 0x29F1D0: the end of the race: the first two cars that sound have their own voices and engines stopped, then the two players' tyre voices, the road's and the rain's two.
template <SoundTables Tables>
void stopRaceSounds(Tables& tables, const std::array<EffectCar, kEngineCars>& cars, CarEffectState& effects, EngineVoiceTable& engines) {
  for (std::size_t car = 0; car < kSoundPlayers; ++car) {
    if (cars[car].active == 0) continue;
    stopCarBodyVoices(tables, effects.cars[car]);
    stopCarEngine(tables, engines, car);
  }
  for (std::size_t car = 0; car < kSoundPlayers; ++car) stopHandleAt(tables, effects.cars[car].tyre);
  stopHandleAt(tables, effects.road);
  for (const HandleRef handle : effects.rain) stopHandleAt(tables, handle);
}

}  // namespace kamata::sim
