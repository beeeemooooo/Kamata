#include "audio/reverb.h"

#include <algorithm>
#include <limits>

namespace kamata::audio {
namespace {

std::int16_t clamp16(std::int32_t value) {
  return static_cast<std::int16_t>(std::clamp<std::int32_t>(value, std::numeric_limits<std::int16_t>::min(), std::numeric_limits<std::int16_t>::max()));
}

}  // namespace

bool Reverb::setMode(const assets::ReverbMode& mode) {
  if (!core_.setMode(mode)) return false;
  decimateLeft_.clear();
  decimateRight_.clear();
  interpolateLeft_.clear();
  interpolateRight_.clear();
  sampledLeft_ = 0;
  odd_ = false;
  return true;
}

void Reverb::process(std::int32_t inLeft, std::int32_t inRight, std::int32_t& outLeft, std::int32_t& outRight) {
  decimateLeft_.push(clamp16(inLeft));
  decimateRight_.push(clamp16(inRight));
  if (!odd_) {
    sampledLeft_ = decimateLeft_.take();
  } else {
    std::int16_t left = 0, right = 0;
    core_.tick(sampledLeft_, decimateRight_.take(), left, right);
    interpolateLeft_.push(left);
    interpolateRight_.push(right);
  }
  // The left has a tick's output on the even frames and the sample between two on the odd ones, the right the other way round, one frame after the left (alternate samples of the mixer's rate).
  // The tick runs on the odd frame, after the left's input and with the right's: on an odd frame the newest output is that of the tick just run, on an even one that of the tick before. Both
  // sides come out as late as each other: 10 ticks and the frames from the sampling to the output.
  constexpr std::uint32_t kLag = 10;
  outLeft = odd_ ? interpolateLeft_.between(kLag + 1) : interpolateLeft_.aligned(kLag);
  outRight = odd_ ? interpolateRight_.aligned(kLag + 1) : interpolateRight_.between(kLag + 1);
  odd_ = !odd_;
}

}  // namespace kamata::audio
