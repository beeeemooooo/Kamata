#pragma once
// A stream of the disc (docs/formats/SOUND_STREAM.md): several channels of the sample blocks (sample_block.h) interleaved in runs of 0x100 bytes, with no end flag. The
// game plays a stream as it reads it, so it is decoded the same way: a decoder over the entry's bytes hands out the next blocks of every channel and keeps each channel's
// predictor history between calls. How many channels an entry has is the caller's to say (the game's rule is K4's piece Q4); the reader checks only that the size fits.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/sound/sample_block.h"
#include "core/outcome.h"

namespace kamata::assets {

constexpr std::size_t kStreamInterleaveBytes = 0x100;  // one channel's run in a row of the interleave
constexpr std::size_t kStreamBlocksPerRun = kStreamInterleaveBytes / kSampleBlockBytes;

// What a decoder hands out: for each channel, its PCM frames and the flags byte of each of its blocks (the bytes as the disc has them; what the marks 4, 2 and 6 say is not
// read here). `flags[c].size() * kSampleBlockFrames == frames[c].size()`, and every channel has the same number.
struct StreamPcm {
  std::vector<std::vector<std::int16_t>> frames;
  std::vector<std::vector<std::uint8_t>> flags;
};

// A run of bytes of the entry, [first, end).
struct StreamByteRange {
  std::uint64_t first = 0, end = 0;
};

class SoundStreamDecoder {
 public:
  // Starts at the stream's first block. `bytes` must outlive the decoder. Fails for no channel, an empty stream and a size that is not a whole number of rows (one run of
  // every channel).
  static core::Outcome<SoundStreamDecoder> open(std::span<const std::uint8_t> bytes, std::uint32_t channels);

  // The same for a stream the caller does not hold whole (read from the disc as it is used): only its size is given, and every `decodeNext` is handed the bytes of `nextRange`.
  static core::Outcome<SoundStreamDecoder> openSized(std::uint64_t totalBytes, std::uint32_t channels);

  std::uint32_t channels() const { return static_cast<std::uint32_t>(decoders_.size()); }
  std::size_t blocksPerChannel() const { return blocksPerChannel_; }
  std::size_t blocksLeft() const { return blocksPerChannel_ - next_; }

  // The bytes of the entry that the next `blocks` blocks (or what is left, when it is less) are in: whole rows, from the row of the next block to the row of the last. Empty at the end.
  StreamByteRange nextRange(std::size_t blocks) const;

  // The next `blocks` blocks of every channel, or what is left of the stream when it is less. Fails, saying the channel and block, for a block the decoder refuses; the
  // decoder then fails every call.
  core::Outcome<StreamPcm> decodeNext(std::size_t blocks);

  // The same over `window`, the entry's bytes from `windowStart` on, which must hold `nextRange(blocks)`. (`decodeNext(blocks)` is this over the bytes `open` was given.)
  core::Outcome<StreamPcm> decodeNext(std::size_t blocks, std::span<const std::uint8_t> window, std::uint64_t windowStart);

 private:
  static core::Outcome<SoundStreamDecoder> make(std::uint64_t totalBytes, std::uint32_t channels);

  std::span<const std::uint8_t> bytes_;
  std::vector<SampleBlockDecoder> decoders_;  // one per channel
  std::size_t blocksPerChannel_ = 0;
  std::size_t next_ = 0;  // the next block of each channel
  bool failed_ = false;   // a block was refused: the channels are no longer in step
};

// The whole stream at once: for tests, the survey and whatever does not need to stream.
core::Outcome<StreamPcm> decodeWholeStream(std::span<const std::uint8_t> bytes, std::uint32_t channels);

}  // namespace kamata::assets
