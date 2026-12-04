#include "assets/sound/sound_stream.h"

#include <algorithm>
#include <string>
#include <utility>

namespace kamata::assets {

core::Outcome<SoundStreamDecoder> SoundStreamDecoder::make(std::uint64_t totalBytes, std::uint32_t channels) {
  using Result = core::Outcome<SoundStreamDecoder>;
  if (channels == 0) return Result::failure("a stream of no channel");
  const std::uint64_t row = kStreamInterleaveBytes * channels;
  if (totalBytes == 0) return Result::failure("an empty stream");
  if (totalBytes % row != 0) {
    return Result::failure("a stream of " + std::to_string(totalBytes) + " bytes is not whole rows of " + std::to_string(channels) + " channels of 0x100 bytes");
  }
  SoundStreamDecoder decoder;
  decoder.decoders_.resize(channels);
  decoder.blocksPerChannel_ = static_cast<std::size_t>(totalBytes / row * kStreamBlocksPerRun);
  return Result::success(std::move(decoder));
}

core::Outcome<SoundStreamDecoder> SoundStreamDecoder::open(std::span<const std::uint8_t> bytes, std::uint32_t channels) {
  auto decoder = make(bytes.size(), channels);
  if (decoder.ok()) decoder.value.bytes_ = bytes;
  return decoder;
}

core::Outcome<SoundStreamDecoder> SoundStreamDecoder::openSized(std::uint64_t totalBytes, std::uint32_t channels) { return make(totalBytes, channels); }

StreamByteRange SoundStreamDecoder::nextRange(std::size_t blocks) const {
  const std::size_t count = std::min(blocks, blocksLeft());
  if (count == 0) return {};
  const std::uint64_t row = kStreamInterleaveBytes * decoders_.size();
  const std::size_t firstRun = next_ / kStreamBlocksPerRun, lastRun = (next_ + count - 1) / kStreamBlocksPerRun;
  return {firstRun * row, (lastRun + 1) * row};
}

core::Outcome<StreamPcm> SoundStreamDecoder::decodeNext(std::size_t blocks) { return decodeNext(blocks, bytes_, 0); }

core::Outcome<StreamPcm> SoundStreamDecoder::decodeNext(std::size_t blocks, std::span<const std::uint8_t> window, std::uint64_t windowStart) {
  using Result = core::Outcome<StreamPcm>;
  if (failed_) return Result::failure("an earlier block of the stream was refused");
  const std::size_t count = std::min(blocks, blocksLeft());
  const StreamByteRange needed = nextRange(count);
  if (needed.end > needed.first && (needed.first < windowStart || needed.end > windowStart + window.size())) {
    return Result::failure("the bytes " + std::to_string(needed.first) + " to " + std::to_string(needed.end) + " of the stream are not in the window given (" + std::to_string(windowStart) + " to " +
                           std::to_string(windowStart + window.size()) + ")");
  }
  StreamPcm out;
  out.frames.resize(decoders_.size());
  out.flags.resize(decoders_.size());
  for (std::size_t c = 0; c < decoders_.size(); ++c) {
    out.frames[c].resize(count * kSampleBlockFrames);
    out.flags[c].resize(count);
    for (std::size_t i = 0; i < count; ++i) {
      const std::size_t block = next_ + i;
      const std::size_t run = block / kStreamBlocksPerRun, inRun = block % kStreamBlocksPerRun;
      const std::uint64_t at = (run * decoders_.size() + c) * kStreamInterleaveBytes + inRun * kSampleBlockBytes;
      const std::span<const std::uint8_t, kSampleBlockBytes> source(window.data() + (at - windowStart), kSampleBlockBytes);
      const std::span<std::int16_t, kSampleBlockFrames> frames(out.frames[c].data() + i * kSampleBlockFrames, kSampleBlockFrames);
      const auto decoded = decoders_[c].decode(source, frames);
      if (!decoded.ok()) {
        failed_ = true;
        return Result::failure("channel " + std::to_string(c) + ", block " + std::to_string(block) + ": " + decoded.error);
      }
      out.flags[c][i] = decoded.value.raw;
    }
  }
  next_ += count;
  return Result::success(std::move(out));
}

core::Outcome<StreamPcm> decodeWholeStream(std::span<const std::uint8_t> bytes, std::uint32_t channels) {
  auto decoder = SoundStreamDecoder::open(bytes, channels);
  if (!decoder.ok()) return core::Outcome<StreamPcm>::failure(decoder.error);
  return decoder.value.decodeNext(decoder.value.blocksPerChannel());
}

}  // namespace kamata::assets
