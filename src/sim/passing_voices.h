#pragma once
// The pool of passing-car voices: the place of a car in it and the sound of a car passing the listener (docs/behaviour/car-sound.md 2). Each function is the body of one function of the original (its address in the comment), in the original's order of operations, draws and calls; the voices are asked of the sound tables (voice_api.h), the handles come from `CarEffectState`, and the voice start 0x2963F0 is the caller's `start`, called with the original's seven arguments: the sound group, the pitch (-1: the group's own), the volume, the pan, the flag, the handle (0: none) and the ramp. The roles are assumed from the arithmetic.
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "core/vec4.h"
#include "sim/car_effect_inputs.h"
#include "sim/car_effect_state.h"
#include "sim/car_sound_constants.h"
#include "sim/course.h"
#include "sim/engine_bank.h"
#include "sim/sound_heard.h"
#include "sim/sound_space.h"
#include "sim/voice_api.h"

namespace kamata::sim {

// 0x29C6B8: the place of a car in the pool of passing voices: the place that already sounds for it, else the last place whose voice is not playing, else -1.
template <SoundTables Tables>
std::int32_t passingPlace(Tables& tables, const std::array<PassingVoice, kPassingVoices>& pool, std::int32_t car) {
  std::int32_t free = -1;
  for (std::size_t place = 0; place < pool.size(); ++place) {
    if (pool[place].car == car) return static_cast<std::int32_t>(place);
    if ((tables.handle(pool[place].handle).word & kHandlePlaying) == 0) free = static_cast<std::int32_t>(place);
  }
  return free;
}

// The group of a passing car's sound.
inline constexpr std::int32_t kPassingGroup = 0x7B;

// 0x29C700: the sound of a car passing the listener, on the pool of four voices. With no place for the car nothing sounds. A car whose place plays: while it is near enough
// (its distance 20 or under, its speed 16 or over) the voice follows its loudness and pan, else it is stopped and the place freed. A car whose place does not: when it is
// in the listener's box (or, on one screen, within 0x50 nodes of the listener, by the ring) and is not a car the view follows, and is closing at over 40 and nearer than
// 10, the segment its position and velocity make is tested against the listener: the sound starts when the listener is on its line, within `reach` along it and under 5 off.
template <SoundTables Tables, class Random, class PanTable, class Start>
void soundPassingCar(Tables& tables, std::array<PassingVoice, kPassingVoices>& pool, std::int32_t car, const EffectCar& record, const EffectListener& listener, bool oneScreen,
                     const PassingConstants& k, std::int32_t ringNodes, bool splitMode, Random& random, PanTable panTable, Start start) {
  const std::int32_t place = passingPlace(tables, pool, car);
  if (place == -1) return;
  PassingVoice& voice = pool[static_cast<std::size_t>(place)];
  std::int32_t pan = record.pan;
  if (0x7F < pan) pan = 0xFF - pan;
  if ((tables.handle(voice.handle).word & kHandlePlaying) != 0) {
    if (record.distance <= 20.0f && 16.0f <= record.speed) {
      setHandleVolume(tables, voice.handle, static_cast<std::uint16_t>(core::softFloatToInt32(record.loudness * k.loudnessScale)), panTable);
      setHandlePan(tables, voice.handle, core::addWrapped(pan, 0x80), splitMode, random, panTable);
      return;
    }
    stopHandleAt(tables, voice.handle);
    voice.car = -1;
    return;
  }
  float closing;
  const auto beyond = [](float amount, float limit) { return 0.0f < amount ? limit <= amount : limit <= -amount; };
  if (oneScreen && ringDistance(listener.node, record.node, ringNodes) < 0x50) {
    closing = record.closing;
  } else {
    if (beyond(record.elevation, listener.halfHeightAngle * k.elevationShare)) return;
    if (beyond(record.azimuth, listener.halfWidthAngle * k.azimuthShare)) return;
    if (listener.flag == 1) return;
    closing = record.closing;
  }
  if (40.0f < closing && record.distance < 10.0f) {
    const core::Vec4 end = core::add(record.position, record.velocity);
    const auto closest = closestOnSegment(record.position, end, listener.position);
    if (closest && 0.0f <= closest->fraction && closest->fraction <= k.reach && closest->distance < 5.0f) {
      start(kPassingGroup, -1, 0xFFFA, core::addWrapped(pan, 0x80), 1, voice.handle, 0);
      voice.car = car;
    }
  }
}

}  // namespace kamata::sim
