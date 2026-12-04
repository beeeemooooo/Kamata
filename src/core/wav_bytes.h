#pragma once
// The bytes of a WAV file of 16-bit PCM samples: the one writer, for the tools (`kamatatool sound-render`, `sound-race-render`) and for the deterministic run's `--sound-out`. No file is touched here.
#include <cstdint>
#include <vector>

namespace kamata::core {

// The bytes of a WAV of interleaved 16-bit samples of `channels` channels at `sampleRate`: a 44-byte RIFF header (PCM format 1) and the samples, little endian.
inline std::vector<std::uint8_t> wavBytes(const std::vector<std::int16_t>& samples, std::uint32_t channels, std::uint32_t sampleRate) {
  const auto put16 = [](std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
  };
  const auto put32 = [&put16](std::vector<std::uint8_t>& out, std::uint32_t value) {
    put16(out, value & 0xFFFF);
    put16(out, value >> 16);
  };
  const auto putTag = [](std::vector<std::uint8_t>& out, const char* tag) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(tag[i]));
  };
  const std::uint32_t dataBytes = static_cast<std::uint32_t>(samples.size() * 2);
  std::vector<std::uint8_t> out;
  out.reserve(44 + dataBytes);
  putTag(out, "RIFF");
  put32(out, 36 + dataBytes);
  putTag(out, "WAVE");
  putTag(out, "fmt ");
  put32(out, 16);
  put16(out, 1);  // PCM
  put16(out, channels);
  put32(out, sampleRate);
  put32(out, sampleRate * channels * 2);  // bytes a second
  put16(out, channels * 2);               // bytes a frame
  put16(out, 16);                         // bits a sample
  putTag(out, "data");
  put32(out, dataBytes);
  for (const std::int16_t sample : samples) put16(out, static_cast<std::uint16_t>(sample));
  return out;
}

}  // namespace kamata::core
