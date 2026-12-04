#pragma once
// A WAV file in memory, for the tool's sound commands: read as 16-bit PCM or 32-bit float (the oracle's mixed output). The writer (16-bit PCM) is `core::wavBytes` (core/wav_bytes.h), shared with the deterministic run.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/outcome.h"

namespace kamata::tool {

// What a WAV holds, as floats: 16-bit samples divided by 32,768 so that full scale is 1.0 for both forms, interleaved.
struct WavData {
  std::uint32_t channels = 0;
  std::uint32_t sampleRate = 0;
  std::vector<float> samples;
  std::size_t frames() const { return channels == 0 ? 0 : samples.size() / channels; }
};

// Reads a RIFF/WAVE file: PCM 16-bit (format 1) or float 32-bit (format 3), with the chunks in any order and unknown ones skipped. A data chunk that runs past the end of the file (the
// oracle's writer patches its header at exit) is cut at the end. Fails, saying why, for anything else.
inline core::Outcome<WavData> parseWav(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<WavData>;
  const auto get16 = [&bytes](std::size_t at) { return static_cast<std::uint32_t>(bytes[at]) | (static_cast<std::uint32_t>(bytes[at + 1]) << 8); };
  const auto get32 = [&get16](std::size_t at) { return get16(at) | (get16(at + 2) << 16); };
  if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) return Result::failure("not a RIFF WAVE file");
  std::uint32_t format = 0, bits = 0;
  WavData out;
  bool haveFormat = false;
  std::size_t at = 12;
  while (at + 8 <= bytes.size()) {
    const std::size_t size = get32(at + 4);
    const std::size_t body = at + 8;
    if (std::memcmp(bytes.data() + at, "fmt ", 4) == 0) {
      if (size < 16 || body + 16 > bytes.size()) return Result::failure("a fmt chunk that is too short");
      format = get16(body);
      out.channels = get16(body + 2);
      out.sampleRate = get32(body + 4);
      bits = get16(body + 14);
      haveFormat = true;
    } else if (std::memcmp(bytes.data() + at, "data", 4) == 0) {
      if (!haveFormat) return Result::failure("a data chunk before the fmt chunk");
      if (out.channels == 0) return Result::failure("no channels");
      const bool pcm16 = format == 1 && bits == 16;
      const bool float32 = format == 3 && bits == 32;
      if (!pcm16 && !float32) return Result::failure("only 16-bit PCM and 32-bit float are read (format " + std::to_string(format) + ", " + std::to_string(bits) + " bits)");
      const std::size_t width = pcm16 ? 2 : 4;
      std::size_t available = bytes.size() - body;
      if (size < available) available = size;
      const std::size_t count = available / width / out.channels * out.channels;
      out.samples.resize(count);
      for (std::size_t i = 0; i < count; ++i) {
        const std::size_t p = body + i * width;
        if (pcm16) {
          out.samples[i] = static_cast<float>(static_cast<std::int16_t>(get16(p))) / 32768.0f;
        } else {
          const std::uint32_t word = get32(p);
          std::memcpy(&out.samples[i], &word, 4);
        }
      }
      return Result::success(std::move(out));
    }
    at = body + size + (size & 1);
  }
  return Result::failure("no data chunk");
}

}  // namespace kamata::tool
