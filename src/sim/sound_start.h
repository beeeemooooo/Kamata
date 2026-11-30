#pragma once
// Starting a sound on a voice (0x296078): the voice that 0x2963F0 chose is filled in from the sound group's record and the sound's own
// values, the handle of the caller is made to hold it (and the handle that held the voice before, or that the caller held before, is
// let go), and the voice is asked to start. The roles are assumed from the arithmetic. Pure functions of values; the records are in
// tests/v1/thunks/sound_map.h and docs/behaviour/fields-sound.md 9.
#include <cstdint>

#include "sim/sound_levels.h"
#include "sim/sound_record.h"
#include "sim/sound_voice.h"

namespace kamata::sim {

inline constexpr std::int32_t kNoGivenPitch = -1;
inline constexpr std::int32_t kPitchMax = 0x7F00;
inline constexpr std::int32_t kPitchStepsPerSpread = 12;
inline constexpr std::uint32_t kStartedUpdateBits = 0x600E3;

// The pitch: the given one (or the group's base when none is given) moved by a step count taken from `draw` when the group has a spread
// (a draw modulo twice the spread, less the spread, times 12), and kept between 0 and 0x7F00. `draw` is the C library's next value.
template <class Draw>
std::uint16_t startPitch(std::int32_t given, const SoundGroup& group, Draw draw) {
  std::int32_t moved = 0;
  if (group.pitchSpread != 0) {
    const std::int32_t spread = group.pitchSpread;
    moved = (static_cast<std::int32_t>(draw()) % (2 * spread) - spread) * kPitchStepsPerSpread;
  }
  const std::int32_t base = given != kNoGivenPitch ? given : static_cast<std::int32_t>(group.basePitch);
  std::int32_t pitch = static_cast<std::int32_t>(static_cast<std::uint32_t>(base) + static_cast<std::uint32_t>(moved));
  if (pitch < 0) pitch = 0;
  if (pitch > kPitchMax) pitch = kPitchMax;
  return static_cast<std::uint16_t>(pitch);
}

// What the new sound sets in the voice.
struct StartedVoice {
  std::uint32_t updateBits;       // +4
  std::uint16_t pitch;
  std::uint16_t baseNote;
  core::SampleRef sample;
  core::SoundEnvelope envelope;
  std::int32_t key;
  std::int32_t slot;
  std::uint32_t silentTicks;
  std::uint8_t flag;
  std::uint16_t pan;
  std::uint16_t group;
  std::uint8_t panMode;
  std::uint8_t ramp;
  std::uint16_t targetVolume;
  std::uint16_t volume;
};

struct NewSound {
  std::int32_t group;
  std::int32_t givenPitch;
  std::uint32_t volume;       // a2 (assumed from its use: it becomes the voice's volume)
  std::uint32_t pan;          // a3 (the voice's pan)
  std::uint16_t flag;         // t0's low half
  std::int32_t voice;
  std::int32_t ramp;
  bool rampMutes;             // the ramp record's byte at +2 is not zero
};

template <class Draw>
StartedVoice startVoice(const NewSound& sound, const SoundGroup& group, Draw draw) {
  StartedVoice v{};
  v.updateBits = kStartedUpdateBits;
  v.pitch = startPitch(sound.givenPitch, group, draw);
  v.baseNote = group.baseNote;
  v.sample = group.sample;
  v.envelope = group.envelope;
  v.key = kKeyOn;
  v.slot = kVoiceSlotUsed;
  v.silentTicks = 0;
  v.flag = static_cast<std::uint8_t>(sound.flag);
  v.pan = static_cast<std::uint16_t>(sound.pan);
  v.group = static_cast<std::uint16_t>(sound.group);
  v.panMode = kPanFromPosition;
  v.ramp = static_cast<std::uint8_t>(sound.ramp);
  v.targetVolume = static_cast<std::uint16_t>(sound.volume);
  v.volume = sound.rampMutes ? 0 : static_cast<std::uint16_t>(sound.volume);
  return v;
}

// 0x296078: the handle that held this voice lets go of it: it holds and plays nothing, if it still names this voice.
inline std::uint32_t releasedByNewSound(std::uint32_t handleWord, std::int32_t voice) {
  if ((handleWord & kHandleHolds) == 0) return handleWord;
  if (heldVoice(handleWord) != voice) return handleWord;
  return unlinkedHandle(handleWord);
}

// The caller's handle word after it takes the voice: it holds and plays it, with the voice in bits 2 to 7 and the sound group in 8 to 19.
inline std::uint32_t claimedHandle(std::uint32_t handleWord, std::int32_t voice, std::int32_t group) {
  std::uint32_t word = handleWord & ~(kHandleVoiceMask << kHandleVoiceShift);
  word |= (static_cast<std::uint32_t>(voice) & kHandleVoiceMask) << kHandleVoiceShift;
  word &= ~(kHandleGroupMask << kHandleGroupShift);
  word |= (static_cast<std::uint32_t>(group) & kHandleGroupMask) << kHandleGroupShift;
  return word | kHandleHolds | kHandlePlaying;
}

}  // namespace kamata::sim
