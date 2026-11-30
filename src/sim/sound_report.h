#pragma once
// What the driver says of each voice, as the game reads it back at the start of a flush (K4_PLAN decision 9; docs/behaviour/fields-sound.md 15; D726): one key-status byte for each
// voice, read two ticks after the key. 0 a voice at rest, 1 the key held and the voice sounding, 3 the voice ended under a held key, 2 released and still sounding. Bit 0 is the key; bit 1
// says the key and the voice disagree. The host fills it from the mixer, a test from the oracle's trace; the default says every voice is at rest.
#include <array>
#include <cstdint>

#include "sim/sound_voice.h"

namespace kamata::sim {

inline constexpr std::uint8_t kReportOn = 1;
inline constexpr std::uint8_t kReportKeyDisagrees = 2;

// A byte above this is not a state of a voice: the flush refuses it.
inline constexpr std::uint8_t kReportMax = kReportOn | kReportKeyDisagrees;

struct SoundReport {
  std::array<std::uint8_t, static_cast<std::size_t>(kVoiceCount)> voices{};
};

}  // namespace kamata::sim
