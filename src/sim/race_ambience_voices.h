#pragma once
// The race's ambience made from the first player's car: the rain's noise and the road's noise (docs/behaviour/car-sound.md 2). Each function is the body of one function of the original (its address in the comment), in the original's order of operations, draws and calls; the voices are asked of the sound tables (voice_api.h), the handles come from `CarEffectState`, and the voice start 0x2963F0 is the caller's `start`, called with the original's seven arguments: the sound group, the pitch (-1: the group's own), the volume, the pan, the flag, the handle (0: none) and the ramp. The roles are assumed from the arithmetic.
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

inline constexpr std::int32_t kRainGroup = 0x72;

// 0x29E6E8: the rain's noise of a player's car on one screen: two voices (held by `rain`, the second pitched 0x80 higher, pans 0x60 and 0x20), their volume the speed over the start
// times 936 (to 0xFFFF above the ceiling), times the share of the car that is not damp, halved; their pitch the group's base lifted by 0x600 and by 44 times the speed over the
// start (to 3072). A voice not playing starts; one playing has its pitch and volume set.
template <SoundTables Tables, class PanTable, class Start>
void soundRain(Tables& tables, const std::array<HandleRef, 2>& rain, std::int32_t player, bool oneScreen, const EffectCar& car, const RainConstants& k, PanTable panTable,
               Start start) {
  if (!(player < 2) || !oneScreen) return;
  float over = car.speed - k.speedStart;
  if (over < 0.0f) over = 0.0f;
  const float loud = over * 936.0f;
  const std::int32_t loudness = loud < k.loudnessCeiling ? core::softFloatToInt32(loud) : 0xFFFF;
  std::int32_t dry = core::softFloatToInt32((1.0f - car.damp) * static_cast<float>(loudness));
  if (dry < 0) dry = 0;
  if (0xFFFF < dry) dry = 0xFFFF;
  const std::int32_t volume = dry >> 1;
  const float lift = over * 44.0f;
  const float base = static_cast<float>(core::addWrapped(groupBasePitch(tables, kRainGroup), 0x600));
  const std::int32_t pitch = core::softFloatToInt32(base + (lift < 3072.0f ? lift : 3072.0f));
  const std::int32_t pans[2] = {0x60, 0x20};
  for (std::size_t side = 0; side < 2; ++side) {
    if ((tables.handle(rain[side]).word & kHandlePlaying) == 0)
      start(kRainGroup, side == 0 ? pitch : core::addWrapped(pitch, 0x80), volume, pans[side], 0, rain[side], 0);
    else
      setHandlePitchAndVolume(tables, rain[side], static_cast<std::uint16_t>(pitch), static_cast<std::uint16_t>(volume), panTable);
  }
}


// The kind of road in the low nibble of a car's wheels byte that has no noise, and the group, the lift and the weight of the noise of each of the others.
inline constexpr std::uint8_t kRoadKindNone = 10;

// 0x29DE90: the road's noise of the first player's car, one voice (`road`). Nothing is left of it when the kind of road has none. Otherwise the group is chosen by the kind (0x6B,
// 0x70 on the first kind, 0x6E, 0x71, 0x6F), the volume by the speed (at most 10000 after the halving), cut by the distance, halved on one screen, times 4 and lifted by 20000
// (30000 on the first kind; times 1 and no lift with no wheels on anything) to 0xFFFF, and none under the speed that silences the road; the pitch is moved by the car's pitch
// word (by half). The pan is by the wheels (left 0x60, right 0x20, both or neither 0x40) on one screen, the car's own in a mode. A voice that plays this group has its pitch,
// volume and pan set; one that plays another is stopped and the group started; one that does not play starts.
template <SoundTables Tables, class Random, class PanTable, class Start>
void soundRoadNoise(Tables& tables, HandleRef road, const EffectCar& car, bool oneScreen, const RoadNoiseConstants& k, float volumeCap, bool splitMode, Random& random, PanTable panTable, Start start) {
  const std::uint8_t wheels = car.wheels;
  const std::uint8_t kind = wheels & 0xF;
  if (kind == kRoadKindNone) {
    if ((tables.handle(road).word & kHandlePlaying) != 0) stopHandleAt(tables, road);
    return;
  }
  std::int32_t multiplier = 4, lift = 20000, group = 0x6B;
  if (wheels == 0) {
    multiplier = 1;
    lift = 0;
  } else if (kind == 1) {
    lift = 30000;
    group = 0x70;
  } else if (kind == 2) {
    group = 0x6E;
  } else if (kind == 3) {
    group = 0x71;
  } else if (kind == 4) {
    group = 0x6F;
  }
  const std::int32_t speedVolumeOf = core::softFloatToInt32((car.speed * k.speedScale) / 55.0f);
  std::int32_t volume = (speedVolumeOf < 20001 ? speedVolumeOf : 20000) / 2;
  std::int32_t pitch = groupBasePitch(tables, group);
  volume = speedVolume(car.distance, k.distanceScale, volume, volumeCap, true);
  pitch = shiftedPitch(pitch, car.pitchOffset, 0.5f);
  if (oneScreen) volume /= 2;
  const bool left = (wheels & 0x10) != 0, right = (wheels & 0x20) != 0;
  const std::int32_t wheelPan = left == right ? 0x40 : (left ? 0x60 : 0x20);
  volume = core::addWrapped(core::multiplyWrapped(volume, multiplier), lift);
  if (0xFFFF < volume) volume = 0xFFFF;
  if (car.speed < k.silentBelow) volume = 0;
  const std::int32_t pan = oneScreen ? wheelPan : car.pan;
  const std::uint32_t word = tables.handle(road).word;
  if ((word & kHandlePlaying) != 0) {
    if (static_cast<std::int32_t>((word >> kHandleGroupShift) & kHandleGroupMask) == group) {
      setHandlePitchAndVolume(tables, road, static_cast<std::uint16_t>(pitch), static_cast<std::uint16_t>(volume), panTable);
      setHandlePan(tables, road, pan, splitMode, random, panTable);
      return;
    }
    stopHandleAt(tables, road);
  }
  start(group, pitch, volume, pan, 0, road, 0);
}

}  // namespace kamata::sim
