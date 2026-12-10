#include "audio/reverb_resampler.h"

#include <algorithm>
#include <limits>

namespace kamata::audio {
namespace {

std::int16_t saturate(std::int32_t value) {
  return static_cast<std::int16_t>(std::clamp<std::int32_t>(value, std::numeric_limits<std::int16_t>::min(), std::numeric_limits<std::int16_t>::max()));
}

}  // namespace

std::int16_t ReverbDecimator::take() const {
  constexpr std::uint32_t kCentreBehind = 19;
  const auto at = [this](std::uint32_t behind) { return std::int32_t{history_[(newest_ - behind) & kMask]}; };
  std::int32_t sum = kReverbFilterCentre * at(kCentreBehind);
  for (std::uint32_t j = 0; j < kReverbFilter.size(); ++j) {
    const std::uint32_t offset = 2 * j + 1;
    sum += kReverbFilter[j] * (at(kCentreBehind - offset) + at(kCentreBehind + offset));
  }
  return saturate(sum >> 15);
}

// The sample after the tick `lag` behind the newest: the taps at 2j - 1 samples either side of it are the ticks j - 1 behind it and j ahead of it (j = 1 to 10). The sum is of 15-bit
// fractions at twice the gain, so it is shifted by 14.
std::int16_t ReverbInterpolator::between(std::uint32_t lag) const {
  std::int32_t sum = 0;
  for (std::uint32_t j = 1; j <= kReverbFilter.size(); ++j) sum += kReverbFilter[j - 1] * (at(lag + j - 1) + at(lag - j));
  return saturate(sum >> 14);
}

}  // namespace kamata::audio
