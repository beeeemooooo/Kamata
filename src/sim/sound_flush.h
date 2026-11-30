#pragma once
// The small rules of the sound flush (0x294F08 and what it calls, docs/behaviour/fields-sound.md 15 to 17): how a voice's levels, a reverb's depth and a ramp move a
// step a tick, and when a voice that the mixer no longer plays is let go. Pure functions of values; the stage that runs them over the records is sound_flush_stage.h.
#include <cstdint>

#include "core/convert.h"
#include "sim/sim_fault.h"
#include "sim/sound_event.h"
#include "sim/sound_record.h"
#include "sim/sound_voice.h"

namespace kamata::sim {

// 0x294230 and 0x294B00 move a value toward its target by at most this much a tick (the voices' levels, and the reverb's depth).
inline constexpr std::int32_t kLevelStep = 0x1FFF;
inline constexpr std::int32_t kReverbDepthStep = 0x2000;
// 0x294F08: a voice is let go after it has been silent for more than this many ticks.
inline constexpr std::uint32_t kSilentTicksLimit = 0x10;
// The literal at 0x333844, the divisor of the cars' count (SoundGlobals::followCount) that 0x294230 scales the target volume by when the ratio is over 1.
inline constexpr float kFollowUnit = 22000.0f;

inline std::int32_t clampedStep(std::int32_t difference, std::int32_t limit) { return difference < -limit ? -limit : (difference > limit ? limit : difference); }

// 0x294230, pan mode 0: the voice's volume moves toward its target volume (the target is divided by the ratio of the cars' count to `kFollowUnit` when that is over 1),
// or toward zero when the voice's ramp mutes.
inline std::uint16_t followedVolume(std::uint16_t volume, std::uint16_t targetVolume, std::int32_t followCount, bool muted) {
  float target = static_cast<float>(targetVolume);
  const float ratio = static_cast<float>(followCount) / kFollowUnit;
  if (1.0f < ratio) target = target / ratio;
  std::int32_t difference = core::softFloatToInt32(target) - static_cast<std::int32_t>(volume);
  if (muted) difference = -static_cast<std::int32_t>(volume);
  return static_cast<std::uint16_t>(volume + clampedStep(difference, kLevelStep));
}

// 0x294230, pan mode 1: a given level (a halfword, signed) moves toward its target, or toward zero when the ramp mutes.
inline std::uint16_t followedLevel(std::uint16_t given, std::uint16_t target, bool muted) {
  const std::int32_t current = static_cast<std::int16_t>(given);
  const std::int32_t difference = muted ? -current : static_cast<std::int16_t>(target) - current;
  return static_cast<std::uint16_t>(current + clampedStep(difference, kLevelStep));
}

// 0x294230, pan mode 1 for a voice's pair: both given levels move toward their targets.
struct GivenLevels {
  std::uint16_t left, right;
};
inline GivenLevels followedGivenLevels(GivenLevels given, GivenLevels target, bool muted) {
  return {followedLevel(given.left, target.left, muted), followedLevel(given.right, target.right, muted)};
}

// 0x294B00: a reverb depth (a halfword) moves toward its target (a word).
inline std::int16_t steppedDepth(std::int16_t depth, std::int32_t target) {
  return static_cast<std::int16_t>(depth + clampedStep(target - static_cast<std::int32_t>(depth), kReverbDepthStep));
}

// 0x294EA8 for one ramp: an active ramp adds its step and counts down, and at the end (the counter, a signed halfword, at 0 or less) it stops at its target.
inline void stepRamp(SoundRamp& ramp) {
  if (ramp.active == 0) return;
  ramp.current = static_cast<std::uint16_t>(ramp.current + static_cast<std::uint16_t>(ramp.step));
  ramp.counter = static_cast<std::uint16_t>(ramp.counter - 1u);
  if (static_cast<std::int16_t>(ramp.counter) < 1) {
    ramp.active = 0;
    ramp.current = ramp.target;
  }
}

// 0x294F08: what the flush does about the end of a voice that has a slot, is not locked, and is reported by the mixer as `status`: the count of silent ticks goes up
// (the voice has no owner, or its owner does not play, with the mixer reporting 0; or the mixer reports 3 for a voice of the flag 1) or back to 0, and over the limit the
// voice is let go (`release`: its slot is freed, its owner unlinked) and keyed off when the mixer still reports it.
struct VoiceEnd {
  std::uint32_t silentTicks;
  bool release;
  bool keyOff;
};

inline VoiceEnd voiceEndStep(bool locked, std::int32_t status, bool hasOwner, bool ownerPlays, std::uint8_t flag, std::uint32_t silentTicks) {
  if (locked) return {0, false, false};
  const bool counts = status == 0 ? (!hasOwner || !ownerPlays) : (status == 3 && flag == 1);
  if (!counts) return {0, false, false};
  silentTicks += 1;
  if (silentTicks <= kSilentTicksLimit) return {silentTicks, false, false};
  return {0, true, status != 0};
}

// 0x294F08 at its end: a word of the state table that the flush set itself ages by one tick up to 2, and from then on takes the mixer's byte for the voice.
inline void agedStatus(VoiceStateWord& word, std::uint8_t reported) {
  if (word.age < 2) {
    word.age += 1;
  } else {
    word.word = static_cast<std::int8_t>(reported);
  }
}

// The bits of a voice's pending-change word (`SoundVoice::updateBits`) as the game numbers them, and the fields they name. A bit the flush has no field for is refused.
inline constexpr std::uint32_t kUpdateLeft = 1u << 0, kUpdateRight = 1u << 1, kUpdateNote = 1u << 5, kUpdateBaseNote = 1u << 6, kUpdateSample = 1u << 7, kUpdateAdsr1 = 1u << 17,
                               kUpdateAdsr2 = 1u << 18;
inline constexpr std::uint32_t kUpdateKnown = kUpdateLeft | kUpdateRight | kUpdateNote | kUpdateBaseNote | kUpdateSample | kUpdateAdsr1 | kUpdateAdsr2;

inline VoiceFields fieldsOfUpdateBits(std::uint32_t bits) {
  if ((bits & ~kUpdateKnown) != 0) throw SimFault("sound flush: a voice's pending-change word names a field the flush has no meaning for");
  return {(bits & kUpdateLeft) != 0, (bits & kUpdateRight) != 0, (bits & kUpdateNote) != 0, (bits & kUpdateBaseNote) != 0, (bits & kUpdateSample) != 0, (bits & kUpdateAdsr1) != 0,
          (bits & kUpdateAdsr2) != 0};
}

}  // namespace kamata::sim
