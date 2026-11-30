#include "audio/output_hash.h"

namespace kamata::audio {

std::uint64_t hashOutput(std::span<const std::int16_t> samples, std::uint64_t seed) {
  std::uint64_t hash = seed;
  for (const std::int16_t sample : samples) {
    const auto bits = static_cast<std::uint16_t>(sample);
    const std::uint8_t bytes[2] = {static_cast<std::uint8_t>(bits & 0xFF), static_cast<std::uint8_t>(bits >> 8)};
    hash = core::fnv1a64(bytes, sizeof bytes, hash);
  }
  return hash;
}

}  // namespace kamata::audio
