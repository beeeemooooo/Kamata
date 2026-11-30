#pragma once
// The block the disc stores recorded sound in (docs/formats/SOUND_SAMPLE.md 1 and 2): 16 bytes, 28 frames of one channel as four-bit differences, with its predictor, its
// scale and three flags. This is the readers' own tool: the sample reader (sound_sample.h) the readers of the clips and the streams (sound_stream.h, sound_clip.h) decode with it. No layer
// above `assets` is meant to include it; they get PCM.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/outcome.h"

namespace kamata::assets {

constexpr std::size_t kSampleBlockBytes = 16;
constexpr std::size_t kSampleBlockFrames = 28;

// The three flags of a block (its second byte).
struct SampleBlockFlags {
  bool end = false;        // the sample ends with this block
  bool repeat = false;     // at the end, go back to the loop's start (without it the sample stops)
  bool loopStart = false;  // the loop starts with this block
  std::uint8_t raw = 0;    // the flags byte as the disc has it, for a reader that keeps the marks as data
};

// Decodes blocks one after another: a block's frames are predicted from the two before them, so the decoder carries those two from block to block. One decoder per run
// of blocks (a bank's sample, a channel of a stream).
class SampleBlockDecoder {
 public:
  // The 28 frames of `block` and its flags. Fails for a predictor above 4 or a scale above 12 (the format has neither; the disc has neither inside a sample).
  core::Outcome<SampleBlockFlags> decode(std::span<const std::uint8_t, kSampleBlockBytes> block, std::span<std::int16_t, kSampleBlockFrames> out);

 private:
  std::int32_t previous_ = 0;
  std::int32_t beforePrevious_ = 0;
};

}  // namespace kamata::assets
