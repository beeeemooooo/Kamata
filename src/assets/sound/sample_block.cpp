#include "assets/sound/sample_block.h"

#include <algorithm>
#include <string>

namespace kamata::assets {
namespace {

constexpr std::uint32_t kLargestPredictor = 4, kLargestScale = 12;

// The five predictors (docs/formats/SOUND_SAMPLE.md 2): what a frame takes of the frame before it and of the one before that, in 64ths.
constexpr std::array<std::array<std::int32_t, 2>, 5> kPredictors{{{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}}};

constexpr std::uint8_t kEndFlag = 1, kRepeatFlag = 2, kLoopStartFlag = 4;

// A four-bit difference as a signed number at the top of 16 bits.
constexpr std::int32_t differenceOf(std::uint32_t nibble) { return static_cast<std::int16_t>(static_cast<std::uint16_t>(nibble << 12)); }

}  // namespace

core::Outcome<SampleBlockFlags> SampleBlockDecoder::decode(std::span<const std::uint8_t, kSampleBlockBytes> block, std::span<std::int16_t, kSampleBlockFrames> out) {
  using Result = core::Outcome<SampleBlockFlags>;
  const std::uint32_t scale = block[0] & 0xF, predictor = block[0] >> 4;
  if (predictor > kLargestPredictor) return Result::failure("the predictor " + std::to_string(predictor));
  if (scale > kLargestScale) return Result::failure("the scale " + std::to_string(scale));
  const auto& weights = kPredictors[predictor];
  for (std::size_t i = 0; i < kSampleBlockFrames; ++i) {
    const std::uint8_t byte = block[2 + i / 2];
    const std::uint32_t nibble = (i % 2 == 0) ? (byte & 0xFu) : (byte >> 4);
    const std::int32_t predicted = (previous_ * weights[0] + beforePrevious_ * weights[1] + 32) >> 6;
    const std::int32_t frame = std::clamp((differenceOf(nibble) >> scale) + predicted, -32768, 32767);
    beforePrevious_ = previous_;
    previous_ = frame;
    out[i] = static_cast<std::int16_t>(frame);
  }
  const std::uint8_t flags = block[1];
  return Result::success({.end = (flags & kEndFlag) != 0, .repeat = (flags & kRepeatFlag) != 0, .loopStart = (flags & kLoopStartFlag) != 0, .raw = flags});
}

}  // namespace kamata::assets
