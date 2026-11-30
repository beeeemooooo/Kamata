#pragma once
// A sound sample of the disc as the mixer plays it (docs/formats/SOUND_SAMPLE.md 3): the disc's blocks decoded to 16-bit PCM once, at load, with where a looped sample goes
// back to. What a layer above `assets` gets of a sample is this.
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

// Mono PCM at the rate its tone's pitch gives it, and where a looped sample returns to when it reaches its last frame.
struct SoundSample {
  std::vector<std::int16_t> frames;
  std::optional<std::uint32_t> loopStart;  // a frame index; none for a sample that plays once
};

// Decodes a sample that marks its own end (a bank's sample): the blocks up to and including the first one flagged as the end. What follows that block (the bank's
// terminator block) is not part of the sample and is not looked at. A looped sample is one whose end block has the repeat flag; its loop starts at the last block
// flagged as the loop's start.
// Fails, saying what is wrong, for: a length that is not a whole number of blocks, no end block, a block the decoder refuses, and a repeat with no loop start before it.
core::Outcome<SoundSample> decodeEndedSample(std::span<const std::uint8_t> blocks);

}  // namespace kamata::assets
