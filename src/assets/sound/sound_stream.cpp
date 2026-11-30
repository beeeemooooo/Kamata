#include "assets/sound/sound_stream.h"

#include <algorithm>
#include <string>
#include <utility>

namespace kamata::assets {

core::Outcome<SoundStreamDecoder> SoundStreamDecoder::open(std::span<const std::uint8_t> bytes, std::uint32_t channels) {
  using Result = core::Outcome<SoundStreamDecoder>;
  if (channels == 0) return Result::failure("a stream of no channel");
  const std::size_t row = kStreamInterleaveBytes * channels;
  if (bytes.empty()) return Result::failure("an empty stream");
  if (bytes.size() % row != 0) {
    return Result::failure("a stream of " + std::to_string(bytes.size()) + " bytes is not whole rows of " + std::to_string(channels) + " channels of 0x100 bytes");
  }
  SoundStreamDecoder decoder;
  decoder.bytes_ = bytes;
  decoder.decoders_.resize(channels);
  decoder.blocksPerChannel_ = bytes.size() / row * kStreamBlocksPerRun;
  return Result::success(std::move(decoder));
}

core::Outcome<StreamPcm> SoundStreamDecoder::decodeNext(std::size_t blocks) {
  using Result = core::Outcome<StreamPcm>;
  if (failed_) return Result::failure("an earlier block of the stream was refused");
  const std::size_t count = std::min(blocks, blocksLeft());
  StreamPcm out;
  out.frames.resize(decoders_.size());
  out.flags.resize(decoders_.size());
  for (std::size_t c = 0; c < decoders_.size(); ++c) {
    out.frames[c].resize(count * kSampleBlockFrames);
    out.flags[c].resize(count);
    for (std::size_t i = 0; i < count; ++i) {
      const std::size_t block = next_ + i;
      const std::size_t run = block / kStreamBlocksPerRun, inRun = block % kStreamBlocksPerRun;
      const std::size_t at = (run * decoders_.size() + c) * kStreamInterleaveBytes + inRun * kSampleBlockBytes;
      const std::span<const std::uint8_t, kSampleBlockBytes> source(bytes_.data() + at, kSampleBlockBytes);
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
