#pragma once
// The voices of the marks: a car crossing the marks of the course and the marks (a slide, a bump) sounded on one screen or on the split (docs/behaviour/car-sound.md 2). Each function is the body of one function of the original (its address in the comment), in the original's order of operations, draws and calls; the voices are asked of the sound tables (voice_api.h), the handles come from `CarEffectState`, and the voice start 0x2963F0 is the caller's `start`, called with the original's seven arguments: the sound group, the pitch (-1: the group's own), the volume, the pan, the flag, the handle (0: none) and the ramp. The roles are assumed from the arithmetic.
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

// The two groups of the node marks' sound, the speed from which they sound and the course nodes' flag (the sign of a node's word).
inline constexpr std::int32_t kNodeMarkGroup = 0x7C, kNodeMarkRepeatGroup = 0x7D;
inline constexpr float kNodeMarkSpeed = 14.0f;
inline constexpr std::uint32_t kNodeMarkBit = 31;

namespace car_voice_detail {

// The pitch the node marks start with: the group's base moved by the speed (a rise of the pitch from 15 up to a ceiling above 83).
template <SoundTables Tables>
std::int32_t nodeMarkPitch(Tables& tables, std::int32_t group, float speed) {
  const std::int32_t base = groupBasePitch(tables, group);
  const std::int32_t step = speed < 83.0f ? core::softFloatToInt32((speed * 20.0f - 300.0f) * 0.5f) : 0x2A8;
  return addPitchSteps(static_cast<std::uint32_t>(base), step);
}

}  // namespace car_voice_detail

// 0x29CE10: the sound of a car crossing the marks of the course (nodes whose word has its sign bit set; 0x2991E0 finds the first on the way from the car's last node to its
// node): the volume follows the speed (to 0x6666 above the ceiling) and the car's distance. Above 14 a mark not sounded yet starts group 0x7C, with a pitch that rises with
// the speed, notes the node and sets the delay to the next (0x10, or over the speed), and for a player's car asks the pad to vibrate; when the delay has run out the second
// group (0x7D) sounds. `askPad` is 0x203F78 (the player, the kind, the level); `flagWordAt` the course nodes' words.
template <SoundTables Tables, class FlagWordAt, class Start, class AskPad>
void soundNodeMarks(Tables& tables, CarEffectVoices& voices, std::int32_t car, const EffectCar& record, const NodeMarkSoundConstants& k, float volumeCap, std::int32_t ringNodes, FlagWordAt flagWordAt, Start start, AskPad askPad) {
  std::int32_t volume = effectSpeedLoudness(record.speed, k.volumeCeiling, k.volumeScale, 0x6666);
  volume = speedVolume(record.distance, 1.0f, volume, volumeCap, true);
  if (voices.markDelay != -1) --voices.markDelay;
  if (volume == 0) return;
  if (!(kNodeMarkSpeed <= record.speed)) {
    voices.markNode = -1;
  } else {
    const std::int32_t node = firstFlaggedNode(record.node, record.previousNode, ringNodes, kNodeMarkBit, flagWordAt);
    if (node == -1) {
      voices.markNode = -1;
    } else if (node != voices.markNode) {
      start(kNodeMarkGroup, car_voice_detail::nodeMarkPitch(tables, kNodeMarkGroup, record.speed), volume, record.pan, 1, 0, 0);
      voices.markNode = node;
      const float ratio = record.speed / kNodeMarkSpeed;
      voices.markDelay = ratio < 1.0f ? 0x10 : static_cast<std::int32_t>(static_cast<std::uint32_t>(core::softFloatToInt32(8.0f / ratio)) << 1);
      if (car < 2) {
        const float louder = record.speed + 110.0f;
        askPad(car, 0, static_cast<std::uint32_t>(180.0f < louder ? 0xB4 : core::softFloatToInt32(louder)));
      }
    }
  }
  if (voices.markDelay != 0 || !(kNodeMarkSpeed <= record.speed)) return;
  start(kNodeMarkRepeatGroup, car_voice_detail::nodeMarkPitch(tables, kNodeMarkRepeatGroup, record.speed), volume, record.pan, 1, 0, 0);
}

// The distance within which a car's mark sounds when not every car does (the byte at 0x1E36811 is zero).
inline constexpr float kMarkNearDistance = 25.0f;

namespace car_voice_detail {

// A car's mark sound: its gain from where the car is against the first listener's box (the far gain outside it, the offset strictly over the limit), cut to the near gain (and
// nothing beyond 25) when not every car sounds, times the car's loudness; then, with a mark to sound, its volume: the distance's cut of 0xFFFF, `lift` more up to the ceiling,
// times the gain, and none beyond `silentBeyond`. Nothing when the car is too far or has no mark.
struct MarkVolume {
  bool sounds = false;
  std::int32_t volume = 0;
};
inline MarkVolume markVolume(const EffectCar& car, const EffectListener& first, bool wide, const MarkSoundConstants& k, float volumeCap, std::int32_t lift, float silentBeyond) {
  const auto beyond = [](float amount, float limit) { return 0.0f < amount ? limit < amount : limit < -amount; };
  float gain = 1.0f;
  if (beyond(car.elevation, first.halfHeightAngle * k.elevationShare) || beyond(car.azimuth, first.halfWidthAngle * k.azimuthShare)) gain = k.farGain;
  if (!wide) {
    if (kMarkNearDistance < car.distance) return {};
    gain = k.nearGain;
  }
  gain = gain * car.markLoudness;
  if (car.mark == 0) return {};
  std::int32_t volume = speedVolume(car.distance, k.distanceScale, 0xFFFF, volumeCap, true);
  volume = core::addWrapped(volume, lift);
  if (0xFFFF < volume) volume = 0xFFFF;
  volume = core::softFloatToInt32(static_cast<float>(volume) * gain);
  if (silentBeyond < car.distance) volume = 0;
  return {true, volume};
}

// The pitch of a near mark sound: the group's base lowered by three times the mark's shortfall from 255.
template <SoundTables Tables>
std::int32_t markPitch(Tables& tables, std::int32_t group, std::uint8_t mark) {
  const std::int32_t shortfall = static_cast<std::int32_t>(mark) - 0xFF;
  return addPitchSteps(static_cast<std::uint32_t>(groupBasePitch(tables, group)), core::addWrapped(core::multiplyWrapped(shortfall, 2), shortfall));
}

}  // namespace car_voice_detail

// The groups of the marks' sounds: the near (a drag), the middle and the far.
inline constexpr std::int32_t kMarkNearGroup = 0x80, kMarkMiddleGroup = 0x81, kMarkFarGroup = 0x82;

// 0x29E1D0: a car's mark (a slide, a bump) sounded on one screen. Within 15 of the listener the near group sounds (for a player's car on one screen, 0x81: its volume lowered by a
// draw of the generator over 0xCCCC, to nothing when that takes it below zero, else by a second draw), its pitch lowered by three times the mark's shortfall from 255; within 30
// the middle group sounds, beyond the far one. The mark is cleared. `wide` is the byte at 0x1E36811 (every car sounds), `oneScreen` the game's mode being 0.
template <SoundTables Tables, class Random, class Start>
void soundCarMarkOneScreen(Tables& tables, std::int32_t player, EffectCar& car, const EffectListener& first, bool wide, bool oneScreen, const MarkSoundConstants& k, float volumeCap, Random& random,
                           Start start) {
  const car_voice_detail::MarkVolume heard = car_voice_detail::markVolume(car, first, wide, k, volumeCap, 40000, 50.0f);
  if (!heard.sounds) return;
  std::int32_t volume = heard.volume;
  std::int32_t group, pitch;
  if (car.distance < 15.0f) {
    group = kMarkNearGroup;
    if (player < 2 && oneScreen) {
      group = kMarkMiddleGroup;
      const std::int32_t drawn = static_cast<std::int32_t>(random.value()) % 0xCCCC;
      if (core::subtractWrapped(volume, drawn) < 0) volume = 0;
      else volume = core::subtractWrapped(volume, static_cast<std::int32_t>(random.value()) % 0xCCCC);
    }
    pitch = car_voice_detail::markPitch(tables, group, car.mark);
  } else {
    group = car.distance < 30.0f ? kMarkMiddleGroup : kMarkFarGroup;
    pitch = groupBasePitch(tables, group);
  }
  start(group, pitch, volume, car.pan, 1, 0, 0);
  car.mark = 0;
}

// 0x29E490: the same on the two-player split: the limits are the listener's own, the volume lifted by 30000 and silent beyond 300, no draws; within 30 the near group sounds
// (its pitch lowered by the mark's shortfall), within 60 the middle, beyond the far.
template <SoundTables Tables, class Start>
void soundCarMarkSplit(Tables& tables, EffectCar& car, const EffectListener& first, bool wide, const MarkSoundConstants& k, float volumeCap, Start start) {
  const car_voice_detail::MarkVolume heard = car_voice_detail::markVolume(car, first, wide, k, volumeCap, 30000, 300.0f);
  if (!heard.sounds) return;
  std::int32_t group = kMarkFarGroup, pitch;
  if (car.distance < 30.0f) {
    group = kMarkNearGroup;
    pitch = car_voice_detail::markPitch(tables, group, car.mark);
  } else {
    if (car.distance < 60.0f) group = kMarkMiddleGroup;
    pitch = groupBasePitch(tables, group);
  }
  start(group, pitch, heard.volume, car.pan, 1, 0, 0);
  car.mark = 0;
}

// 0x29E6B8: the marks' sound by the game's mode: one screen (0) or the split (1); nothing otherwise.
template <SoundTables Tables, class Random, class Start>
void soundCarMark(Tables& tables, std::int8_t mode, std::int32_t player, EffectCar& car, const EffectListener& first, bool wide, const MarkSoundConstants& oneScreen,
                  const MarkSoundConstants& split, float volumeCap, Random& random, Start start) {
  if (mode == 0) soundCarMarkOneScreen(tables, player, car, first, wide, true /* the mode is 0 here */, oneScreen, volumeCap, random, start);
  else if (mode == 1) soundCarMarkSplit(tables, car, first, wide, split, volumeCap, start);
}

}  // namespace kamata::sim
