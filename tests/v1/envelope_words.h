#pragma once
// A tone's envelope as the game's two packed words say it, in the two directions (the test side keeps the game's words; the records of `src/sim` keep the envelope: K4_PLAN decision 6).
// `assets::decodeEnvelopeWords` reads them; `encodeEnvelopeWords` is its inverse for everything the envelope says. The second word's bit 13 is in no field of the envelope, so a word
// that is encoded has it clear (the disc's words carry it set or clear at will, and nothing reads it: two spellings of one envelope), so the round trip of an image is the identity once
// that bit is cleared in the image (`clearUnreadEnvelopeBits`, sim_image.h).
#include <cstdint>

#include "assets/sound/sound_envelope.h"
#include "core/sound_envelope.h"

namespace kamata::v1 {

inline constexpr std::uint16_t kSecondWordUnreadBits = 0x2000;

struct EnvelopeWords {
  std::uint16_t first, second;
};

constexpr EnvelopeWords encodeEnvelopeWords(const core::SoundEnvelope& envelope) {
  const auto exponential = [](core::EnvelopeCurve curve) -> std::uint32_t { return curve == core::EnvelopeCurve::Exponential ? 1u : 0u; };
  const std::uint32_t first = exponential(envelope.attackCurve) << 15 | (envelope.attackRate & 0x7Fu) << 8 | (envelope.decayRate & 0xFu) << 4 | (envelope.sustainLevel & 0xFu);
  const std::uint32_t second = exponential(envelope.sustainCurve) << 15 | (envelope.sustainDirection == core::EnvelopeDirection::Fall ? 1u : 0u) << 14 |
                               (envelope.sustainRate & 0x7Fu) << 6 | exponential(envelope.releaseCurve) << 5 | (envelope.releaseRate & 0x1Fu);
  return {static_cast<std::uint16_t>(first), static_cast<std::uint16_t>(second)};
}

}  // namespace kamata::v1
