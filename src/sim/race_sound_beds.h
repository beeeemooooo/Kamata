#pragma once
// The race's own sounds in the main loop's sound call (docs/behaviour/car-sound.md 1, slice Q3d-1): the two bed loops (0x29F738) and their random wind (0x29F868), the replay's
// jingle (0x29F558), the reverb depths of the course node (0x29F3A0) and the nearest car's distance they use (0x29F310). Each is the body of one function of the original (its
// address in the comment); a voice start is the caller's `start(group, pitch, volume, pan, flag, handle, ramp)` (0x2963F0, as in the car voice headers). The roles are assumed from the
// arithmetic.
#include <algorithm>
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "sim/car_effect_inputs.h"
#include "sim/car_sound_state.h"
#include "sim/engine_bank.h"
#include "sim/sound_master.h"
#include "sim/sound_voice_stage.h"
#include "sim/voice_api.h"

namespace kamata::sim {

// The groups of the two beds (0x7E and 0x7F), their pans (0x7F and 0) and their volume on one screen (10000, else the full 0xFFFF).
inline constexpr std::int32_t kBedGroups[2] = {0x7E, 0x7F}, kBedPans[2] = {0x7F, 0};
inline constexpr std::int32_t kBedOneScreenVolume = 10000, kBedFullVolume = 0xFFFF;

// 0x29F738: the beds. With the mode 0 (one screen) and the effects on they sound while the first car's speed is below `speedFloor` (and are stopped from it up); in the other
// modes they sound always, at full volume. A bed that is not playing is started.
template <SoundTables Tables, class Start>
void soundBeds(Tables& tables, std::int8_t mode, bool effectsOff, float firstCarSpeed, float speedFloor, const std::array<HandleRef, 2>& beds, Start start) {
  std::int32_t volume = kBedFullVolume;
  if (mode == 0) {
    if (effectsOff) return;
    if (!(firstCarSpeed < speedFloor)) {
      stopHandleAt(tables, beds[0]);
      stopHandleAt(tables, beds[1]);
      return;
    }
    volume = kBedOneScreenVolume;
  }
  for (std::size_t bed = 0; bed < beds.size(); ++bed)
    if ((tables.handle(beds[bed]).word & kHandlePlaying) == 0) start(kBedGroups[bed], -1, volume, kBedPans[bed], 0, beds[bed], 0);
}

// The pitch spread of a bed's wind, the range of its volume and the pans' sum.
inline constexpr std::int32_t kWindPitchBelow = 0x300, kWindPitchSpread = 0x600, kWindVolumeSpread = 20000, kWindVolumeFloor = 8000, kWindPanSpread = 128, kWindPanSum = 0x7F;

// 0x29F868: the wind of the beds, in the split mode: a pitch near the first bed's group's, a volume and a pan are drawn (in that order), and each bed that plays is given them (the
// second the pan mirrored).
template <SoundTables Tables, class Random, class PanTable>
void modulateBeds(Tables& tables, const std::array<HandleRef, 2>& beds, bool splitMode, Random& random, PanTable panTable) {
  const std::int32_t base = groupBasePitch(tables, kBedGroups[0]);
  const std::int32_t pitch = base - kWindPitchBelow + static_cast<std::int32_t>(random.value()) % kWindPitchSpread;
  const std::int32_t volume = static_cast<std::int32_t>(random.value()) % kWindVolumeSpread + kWindVolumeFloor;
  const std::int32_t pan = static_cast<std::int32_t>(random.value()) % kWindPanSpread;
  if ((tables.handle(beds[0]).word & kHandlePlaying) != 0) {
    setHandlePitchAndVolume(tables, beds[0], static_cast<std::uint16_t>(pitch), static_cast<std::uint16_t>(volume), panTable);
    setHandlePan(tables, beds[0], pan, splitMode, random, panTable);
  }
  if ((tables.handle(beds[1]).word & kHandlePlaying) == 0) return;
  setHandlePitchAndVolume(tables, beds[1], static_cast<std::uint16_t>(pitch), static_cast<std::uint16_t>(volume), panTable);
  setHandlePan(tables, beds[1], kWindPanSum - pan, splitMode, random, panTable);
}

// The jingles of the replay by the selector a listener's record holds: 1 is group 0xD0 (the playing one is compared with 200, a constant of the original), 2 is 0xCD, 3 and 4 are 0xCE,
// started once more at the middle with no handle.
inline constexpr std::int32_t kJingleFirst = 0xD0, kJingleSecond = 0xCD, kJingleThird = 0xCE;
inline constexpr std::uint32_t kJingleFirstPlaying = 200;

// 0x29F558: the replay's jingle: selector 0 stops a jingle that plays. 1 and 2 start theirs, unless the one that plays is of the group the selector means (then nothing is changed);
// else a playing one is stopped first. 3 and 4 stop a playing one and start the third with no handle. Any selector is cleared.
template <SoundTables Tables, class Start>
void soundJingle(Tables& tables, std::uint8_t& selector, HandleRef jingle, Start start) {
  const std::uint32_t word = tables.handle(jingle).word;
  const bool playing = (word & kHandlePlaying) != 0;
  const std::uint32_t group = (word >> kHandleGroupShift) & kHandleGroupMask;
  switch (selector) {
    case 0:
      if (playing) stopHandleAt(tables, jingle);
      break;
    case 1:
    case 2:
      if (playing) {
        if (group == (selector == 1 ? kJingleFirstPlaying : static_cast<std::uint32_t>(kJingleSecond))) break;
        stopHandleAt(tables, jingle);
      }
      start(selector == 1 ? kJingleFirst : kJingleSecond, -1, 0xFFFF, 0x40, 0, jingle, 0);
      break;
    case 3:
    case 4:
      if (playing) stopHandleAt(tables, jingle);
      start(kJingleThird, -1, 0xFFFF, 0x40, 1, 0, 0);
      break;
    default: break;
  }
  selector = 0;
}

// 0x29F310: the least distance of a car that sounds, from `limit` (the game's constant, 0x33393C) down.
inline float nearestCarDistance(const std::array<EffectCar, kEngineCars>& cars, float limit) {
  float nearest = limit;
  for (const EffectCar& car : cars)
    if (car.active != 0 && car.distance < nearest) nearest = car.distance;
  return nearest;
}

inline constexpr std::uint32_t kReverbNibble = 0xF, kReverbUnit = 0x800;  // a nibble of the node's word times this is the half's depth
inline constexpr float kReverbDistanceScale = 50.0f;
inline constexpr std::int32_t kReverbCeiling = 0x7FFF;

// 0x29F3A0: the reverb depth of each half of the voices. The depths are the two nibbles (bits 4 to 7 and 0 to 3) of the word of the first listener's course node, or, unless the
// effects are off, the larger of theirs and the second listener's node's, times 0x800. In the split mode they are the first listener's alone, plus fifty times the distance of the
// nearest car (to 0x7FFF). Each is set as the half's depth target, with no mode.
template <SoundTables Tables, class NodeWord>
NodeReverb setNodeReverbs(Tables& tables, NodeWord nodeWord, std::uint16_t firstNode, std::uint16_t secondNode, std::int8_t mode, bool effectsOff, float nearestDistance) {
  const auto high = [](std::uint32_t word) { return (word >> 4) & kReverbNibble; };
  const auto low = [](std::uint32_t word) { return word & kReverbNibble; };
  std::uint32_t first = high(nodeWord(firstNode)), second = low(nodeWord(firstNode));
  if (!effectsOff) {
    first = std::max(high(nodeWord(secondNode)), first);
    second = std::max(low(nodeWord(secondNode)), second);
  }
  NodeReverb levels{first * kReverbUnit, second * kReverbUnit};
  if (mode == 1) {
    const std::uint32_t word = nodeWord(firstNode);
    levels.first = high(word) * kReverbUnit;
    levels.second = low(word) * kReverbUnit;
    const std::int32_t drawn = core::softFloatToInt32(nearestDistance * kReverbDistanceScale);
    const std::int32_t a = drawn + static_cast<std::int32_t>(levels.first), b = drawn + static_cast<std::int32_t>(levels.second);
    levels.first = a < 0x8000 ? static_cast<std::uint32_t>(a) : static_cast<std::uint32_t>(kReverbCeiling);
    levels.second = b < 0x8000 ? static_cast<std::uint32_t>(b) : static_cast<std::uint32_t>(kReverbCeiling);
  }
  setReverbDepth(tables.reverb(0), static_cast<std::int16_t>(levels.first), static_cast<std::int16_t>(levels.first), kNoReverbMode);
  setReverbDepth(tables.reverb(1), static_cast<std::int16_t>(levels.second), static_cast<std::int16_t>(levels.second), kNoReverbMode);
  return levels;
}

}  // namespace kamata::sim
