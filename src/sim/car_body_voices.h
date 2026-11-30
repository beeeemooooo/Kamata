#pragma once
// A car's own voices: the eight voices of its own sound, its wind and its tyres (docs/behaviour/car-sound.md 2, slice Q3c-4). Each function is the body of one function of the original (its address in the comment), in the original's order of operations, draws and calls; the voices are asked of the sound tables (voice_api.h), the handles come from `CarEffectState`, and the voice start 0x2963F0 is the caller's `start`, called with the original's seven arguments: the sound group, the pitch (-1: the group's own), the volume, the pan, the flag, the handle (0: none) and the ramp. The roles are assumed from the arithmetic.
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

// 0x29C438: every one of a car's eight own voices stopped.
template <SoundTables Tables>
void stopCarBodyVoices(Tables& tables, const CarEffectVoices& voices) {
  for (const HandleRef handle : voices.body) stopHandleAt(tables, handle);
}

// 0x29C568: a car's wind stopped.
template <SoundTables Tables>
void stopCarWind(Tables& tables, const CarEffectVoices& voices) {
  stopHandleAt(tables, voices.wind);
}

// 0x29C2C8: the sound of one car's own eight voices, from the engine's rows (the sound group of each, -1 ends the list): a player's car (below 2) has its volume scaled and
// cut at 0xFFFF; the volume and pitch are then moved by the speed (`speedVolume`, `shiftedPitch`) and the pitch lowered by 0x200. A voice that is not held and playing is
// started; one that is has its pitch, volume and pan set.
template <SoundTables Tables, class Random, class PanTable, class Start>
void soundCarBody(Tables& tables, const CarEffectVoices& voices, const EngineSoundTables& rows, std::uint8_t model, std::uint8_t carClass, std::int32_t car, float speed,
                  std::int32_t pitch, std::int32_t volume, std::int32_t offsetWord, std::int32_t pan, const EffectVolume& k, float volumeCap, bool splitMode, Random& random, PanTable panTable,
                  Start start) {
  if (car < 2) {
    volume = core::softFloatToInt32(static_cast<float>(volume) * k.playerScale);
    if (0xFFFF < volume) volume = 0xFFFF;
  }
  volume = speedVolume(speed, k.speedScale, volume, volumeCap, true);
  pitch = core::subtractWrapped(shiftedPitch(pitch, offsetWord, 1.0f), 0x200);
  for (std::size_t part = 0; part < voices.body.size(); ++part) {
    const std::int32_t group = engineRowParameter(rows, car, model, carClass, static_cast<std::int32_t>(part));
    if (group == -1) return;
    const HandleRef handle = voices.body[part];
    const std::uint32_t word = tables.handle(handle).word;
    if ((word & kHandleHolds) == 0 || (word & kHandlePlaying) == 0) {
      start(group, pitch, volume, pan, 0, handle, 0);
    } else {
      setHandlePitchAndVolume(tables, handle, static_cast<std::uint16_t>(pitch), static_cast<std::uint16_t>(volume), panTable);
      setHandlePan(tables, handle, pan, splitMode, random, panTable);
    }
  }
}

// The group of the car's wind.
inline constexpr std::int32_t kWindGroup = 0x75;

// 0x29C488: a car's wind: the pitch (-1: the group's base pitch) and volume moved by the speed; started when it is not playing; then, always, its pitch, volume and pan are set.
template <SoundTables Tables, class Random, class PanTable, class Start>
void soundCarWind(Tables& tables, const CarEffectVoices& voices, float speed, std::int32_t pitch, std::int32_t volume, std::int32_t offsetWord, std::int32_t pan, float volumeCap,
                  bool splitMode, Random& random, PanTable panTable, Start start) {
  if (pitch == -1) pitch = groupBasePitch(tables, kWindGroup);
  volume = speedVolume(speed, 1.0f, volume, volumeCap, true);
  pitch = shiftedPitch(pitch, offsetWord, 1.0f);
  if ((tables.handle(voices.wind).word & kHandlePlaying) == 0) start(kWindGroup, pitch, volume, pan, 0, voices.wind, 0);
  setHandlePitchAndVolume(tables, voices.wind, static_cast<std::uint16_t>(pitch), static_cast<std::uint16_t>(volume), panTable);
  setHandlePan(tables, voices.wind, pan, splitMode, random, panTable);
}

// The group of the tyres' sound.
inline constexpr std::int32_t kTyreGroup = 0x6A;

// 0x29CB88: the tyres of a car. Its loudness follows the car's speed above the start, the listener's speed (scaled, backwards or forwards) and a two-bit field of the course
// node's word (`nodeWord`, shifted by 8 for backwards and 10 for forwards); its pitch rises with the car's speed. A voice not playing starts when it has a volume; one that
// plays is set, or stopped when it has none. The pan is 100 backwards and 27 forwards.
template <SoundTables Tables, class Random, class PanTable, class Start>
void soundCarTyre(Tables& tables, const CarEffectVoices& voices, float carSpeed, float listenerSpeed, std::uint32_t nodeWord, const TyreConstants& k, bool splitMode, Random& random,
                  PanTable panTable, Start start) {
  float rise = (carSpeed - k.speedStart) / k.speedRange;
  if (rise < 0.0f) rise = 0.0f;
  std::int32_t pan = 100;
  float amount;
  std::uint32_t bits;
  if (listenerSpeed < 0.0f) {
    amount = -listenerSpeed * k.backScale;
    bits = nodeWord >> 8;
  } else {
    pan = 0x1B;
    amount = listenerSpeed * k.forwardScale;
    bits = nodeWord >> 10;
  }
  const std::int32_t volume = levelCurve(static_cast<float>(core::softFloatToInt32(amount * static_cast<float>(bits & 3) * rise)), 50000);
  const std::int32_t base = groupBasePitch(tables, kTyreGroup);
  const std::int32_t pitch = addPitchSteps(static_cast<std::uint32_t>(base), core::subtractWrapped(core::multiplyWrapped(core::softFloatToInt32(rise * 10.0f), 0x100), 0x500) >> 1);
  if ((tables.handle(voices.tyre).word & kHandlePlaying) == 0) {
    if (0 < volume) start(kTyreGroup, pitch, volume, pan, 0, voices.tyre, 0);
    return;
  }
  if (0 < volume) {
    setHandlePitchAndVolume(tables, voices.tyre, static_cast<std::uint16_t>(pitch), static_cast<std::uint16_t>(volume), panTable);
    setHandlePan(tables, voices.tyre, pan, splitMode, random, panTable);
    return;
  }
  stopHandleAt(tables, voices.tyre);
}

}  // namespace kamata::sim
