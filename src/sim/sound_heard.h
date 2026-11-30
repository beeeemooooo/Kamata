#pragma once
// A sound as the listener hears it, from the source's place: the volume, pitch and pan words of a voice, made of what `hearSource` (sound_hearing.h) finds and the
// speed-and-pitch step of sound_space.h (0x2A1C08, and the arithmetic of 0x2A1AC0 before it starts the voice; docs/behaviour/car-sound.md 2, slice Q3c-2). Pure functions
// of values; the original's calls through pointers become optional words in and out.
#include <cstdint>
#include <optional>
#include <span>

#include "sim/sound_hearing.h"
#include "sim/sound_space.h"

namespace kamata::sim {

// What 0x2A1C08 gives back: the volume and pitch words it was given (the volume's cut by the distance, the pitch's moved by the Doppler step), absent where it was given
// none, and the pan byte.
struct HeardWords {
  std::optional<std::int32_t> pitch, volume;
  std::int32_t pan;
};

// 0x2A1C08: `hearSource` with no elevation offset, then the speed-and-pitch step of 0x2A14A0 with the distance as the speed, the volume's soft curve on and `pitchRatio`
// and `volumeScale` as the caller's factors. `volumeCap` is the game's (gp - 0x6D28).
inline HeardWords hearWords(const HearingEnd& listener, const HearingEnd& source, float view, float pitchRatio, float volumeScale, std::optional<std::int32_t> pitch,
                            std::optional<std::int32_t> volume, float volumeCap, const HearingConstants& k, std::span<const std::int32_t, kPitchStepCount> pitchSteps) {
  const Hearing h = hearSource(listener, source, view, 0.0f, k, pitchSteps);
  HeardWords words{pitch, volume, h.pan};
  if (volume) words.volume = speedVolume(h.distance, volumeScale, *volume, volumeCap, true);
  if (pitch) words.pitch = shiftedPitch(*pitch, h.pitchStep, pitchRatio);
  return words;
}

// The words 0x2A1AC0 hands to the voice start (0x2963F0): the pitch, the volume and the pan.
struct HeardStart {
  std::int32_t pitch, volume, pan;
};

// 0x2A1AC0: the group's base pitch and the caller's volume (its low 16 bits) as the words of 0x2A1C08, and the pan mirrored about the middle (0xFF less it) when it is
// 0x80 or more and `mirrorsPan`. Starting the voice with them is the caller's (0x2963F0).
inline HeardStart heardStart(std::int32_t basePitch, std::uint32_t volume, bool mirrorsPan, const HearingEnd& listener, const HearingEnd& source, float view, float pitchRatio,
                             float volumeScale, float volumeCap, const HearingConstants& k, std::span<const std::int32_t, kPitchStepCount> pitchSteps) {
  const HeardWords words =
      hearWords(listener, source, view, pitchRatio, volumeScale, basePitch, static_cast<std::int32_t>(volume & 0xFFFFu), volumeCap, k, pitchSteps);
  const std::int32_t pan = mirrorsPan && words.pan >= 0x80 ? 0xFF - words.pan : words.pan;
  return {*words.pitch, *words.volume, pan};
}

}  // namespace kamata::sim
