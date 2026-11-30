#pragma once
// The loudness envelope of a tone (docs/formats/SOUND_BANK.md 4): how fast the sound comes in, falls to its held level, changes while held and dies away after its release.
// Plain named fields, which is what every layer above the file reader holds (K4_PLAN decisions 2 and 6: the two packed 16-bit words of the disc and of the game's sound calls are read at
// load by `assets::decodeEnvelopeWords` and never kept for play). What a rate is in time is the mixer's (`src/audio`).
#include <cstdint>

namespace kamata::core {

enum class EnvelopeCurve : std::uint8_t { Linear, Exponential };
enum class EnvelopeDirection : std::uint8_t { Rise, Fall };

struct SoundEnvelope {
  EnvelopeCurve attackCurve = EnvelopeCurve::Linear;
  std::uint8_t attackRate = 0;       // 0 (the fastest) to 127
  std::uint8_t decayRate = 0;        // 0 to 15; the decay is always exponential
  std::uint8_t sustainLevel = 0;     // 0 to 15: the decay ends at (level + 1) sixteenths of full
  EnvelopeCurve sustainCurve = EnvelopeCurve::Linear;
  EnvelopeDirection sustainDirection = EnvelopeDirection::Rise;
  std::uint8_t sustainRate = 0;      // 0 to 127
  EnvelopeCurve releaseCurve = EnvelopeCurve::Linear;
  std::uint8_t releaseRate = 0;      // 0 to 31

  bool operator==(const SoundEnvelope&) const = default;
};

// The envelope has two halves, which the game's sound calls set apart: the attack, the decay and the sustain level, and the sustain's course and the release.
// `base` with the named halves of `from` in place of its own.
constexpr SoundEnvelope withHalvesOf(SoundEnvelope base, const SoundEnvelope& from, bool attackAndDecay, bool sustainAndRelease) {
  if (attackAndDecay) {
    base.attackCurve = from.attackCurve;
    base.attackRate = from.attackRate;
    base.decayRate = from.decayRate;
    base.sustainLevel = from.sustainLevel;
  }
  if (sustainAndRelease) {
    base.sustainCurve = from.sustainCurve;
    base.sustainDirection = from.sustainDirection;
    base.sustainRate = from.sustainRate;
    base.releaseCurve = from.releaseCurve;
    base.releaseRate = from.releaseRate;
  }
  return base;
}

}  // namespace kamata::core
