#include "assets/sound/sound_sample.h"

#include <string>
#include <utility>

#include "assets/sound/sample_block.h"

namespace kamata::assets {

core::Outcome<SoundSample> decodeEndedSample(std::span<const std::uint8_t> blocks) {
  using Result = core::Outcome<SoundSample>;
  if (blocks.size() % kSampleBlockBytes != 0) return Result::failure("a sample of " + std::to_string(blocks.size()) + " bytes is not whole blocks");
  const std::size_t count = blocks.size() / kSampleBlockBytes;
  SoundSample sample;
  sample.frames.reserve(count * kSampleBlockFrames);
  SampleBlockDecoder decoder;
  std::optional<std::uint32_t> loopStart;
  for (std::size_t index = 0; index < count; ++index) {
    const std::size_t at = sample.frames.size();
    sample.frames.resize(at + kSampleBlockFrames);
    const auto flags = decoder.decode(blocks.subspan(index * kSampleBlockBytes).first<kSampleBlockBytes>(), std::span(sample.frames).subspan(at).first<kSampleBlockFrames>());
    if (!flags.ok()) return Result::failure("block " + std::to_string(index) + ": " + flags.error);
    if (flags.value.loopStart) loopStart = static_cast<std::uint32_t>(at);
    if (!flags.value.end) continue;
    if (flags.value.repeat) {
      if (!loopStart) return Result::failure("block " + std::to_string(index) + ": the sample repeats and no block starts its loop");
      sample.loopStart = loopStart;
    }
    return Result::success(std::move(sample));
  }
  return Result::failure("no block ends the sample");
}

}  // namespace kamata::assets
