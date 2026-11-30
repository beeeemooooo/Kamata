#pragma once
// How fast a voice plays (docs/behaviour/audio-mixer.md 3.1): either a ratio the sender computed (the streams send one) or a note, as the game sends it for a bank's voice,
// which the mixer turns into a ratio with the tone's centre note. Kamata's own arithmetic over a table of semitone ratios; no host maths function.
#include <cstdint>
#include <variant>

namespace kamata::audio {

// The sample's rate over the mixer's as a 4.12 number: 0x1000 plays the sample at its own speed, 0x2000 twice as fast.
struct PitchRatio {
  std::uint16_t value = 0x1000;

  bool operator==(const PitchRatio&) const = default;
};

// A note and a fine tune as the game's voice record has them (the high and low byte of its pitch word), with the note and fine tune the tone's sample was recorded at.
struct PitchNote {
  std::uint8_t note = 0;
  std::uint8_t fine = 0;
  std::uint8_t centreNote = 0;
  std::uint8_t centreFine = 0;

  bool operator==(const PitchNote&) const = default;
};

using Pitch = std::variant<PitchRatio, PitchNote>;

// The ratio of a note against the note a sample was recorded at: as the game's driver makes it: the semitone and fine tables multiplied, a fine step being 1/128 of a semitone and the low byte of a note
// spanning two (the sum of the two fine parts carries into the semitones). Exact at whole octaves, capped at 0x3FFF, the driver's ceiling.
std::uint16_t pitchOfNote(std::uint8_t note, std::uint8_t fine, std::uint8_t centreNote, std::uint8_t centreFine);

// The 4.12 ratio of either form.
std::uint16_t pitchRatio(const Pitch& pitch);

}  // namespace kamata::audio
