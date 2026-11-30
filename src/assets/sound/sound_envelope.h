#pragma once
// The two packed 16-bit words that carry a tone's envelope on the disc and in the game's sound calls (docs/formats/SOUND_BANK.md 4), read as the envelope they say (`core::SoundEnvelope`).
#include <cstdint>

#include "core/sound_envelope.h"

namespace kamata::assets {

// The envelope the two words say. Every pair of words is an envelope (bit 13 of the second is not read).
constexpr core::SoundEnvelope decodeEnvelopeWords(std::uint16_t first, std::uint16_t second) {
  core::SoundEnvelope envelope;
  envelope.attackCurve = (first & 0x8000) != 0 ? core::EnvelopeCurve::Exponential : core::EnvelopeCurve::Linear;
  envelope.attackRate = static_cast<std::uint8_t>((first >> 8) & 0x7F);
  envelope.decayRate = static_cast<std::uint8_t>((first >> 4) & 0xF);
  envelope.sustainLevel = static_cast<std::uint8_t>(first & 0xF);
  envelope.sustainCurve = (second & 0x8000) != 0 ? core::EnvelopeCurve::Exponential : core::EnvelopeCurve::Linear;
  envelope.sustainDirection = (second & 0x4000) != 0 ? core::EnvelopeDirection::Fall : core::EnvelopeDirection::Rise;
  envelope.sustainRate = static_cast<std::uint8_t>((second >> 6) & 0x7F);
  envelope.releaseCurve = (second & 0x20) != 0 ? core::EnvelopeCurve::Exponential : core::EnvelopeCurve::Linear;
  envelope.releaseRate = static_cast<std::uint8_t>(second & 0x1F);
  return envelope;
}

}  // namespace kamata::assets
