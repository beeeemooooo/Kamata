#include "audio/reverb_core.h"

#include <algorithm>
#include <limits>

namespace kamata::audio {
namespace {
namespace f = assets::reverb_field;

constexpr std::array<std::size_t, 4> kCombVolumes = {f::vComb1, f::vComb2, f::vComb3, f::vComb4};
constexpr std::array<std::size_t, 4> kLeftCombs = {f::mLComb1, f::mLComb2, f::mLComb3, f::mLComb4};
constexpr std::array<std::size_t, 4> kRightCombs = {f::mRComb1, f::mRComb2, f::mRComb3, f::mRComb4};

}  // namespace

ReverbCore::ReverbCore() : work_(std::size_t{kMaxUnits} * 4, 0) {}

std::int16_t ReverbCore::saturate(std::int32_t value) {
  return static_cast<std::int16_t>(std::clamp<std::int32_t>(value, std::numeric_limits<std::int16_t>::min(), std::numeric_limits<std::int16_t>::max()));
}

// An address is the buffer address plus the offset, wrapped inside the work area; a negative offset (a tap behind the address) wraps from the end.
std::uint32_t ReverbCore::index(std::int32_t offset) const {
  const std::int64_t n = samples_;
  return static_cast<std::uint32_t>(((static_cast<std::int64_t>(at_) + offset) % n + n) % n);
}

bool ReverbCore::setMode(const assets::ReverbMode& mode) {
  if (mode.workUnits == 0 || mode.workUnits > kMaxUnits) return false;
  fields_ = mode.fields;
  samples_ = mode.workUnits * 4;
  at_ = 0;
  std::fill(work_.begin(), work_.end(), std::int16_t{0});
  depthLeft_ = 0;
  depthRight_ = 0;
  return true;
}

void ReverbCore::reflect(std::size_t into, std::size_t from, std::int32_t input) {
  const std::int32_t previous = read(into, -1);
  const std::int32_t mixed = input + product(read(from), volume(f::vWall)) - previous;
  write(into, product(mixed, volume(f::vIir)) + previous);
}

std::int32_t ReverbCore::allPass(std::int32_t value, std::size_t into, std::size_t delay, std::size_t volumeField) {
  const std::int32_t gain = volume(volumeField);
  const std::int32_t back = -address(delay);
  value = saturate(value - product(gain, read(into, back)));
  write(into, value);
  return saturate(product(value, gain) + read(into, back));
}

std::int32_t ReverbCore::output(const std::array<std::size_t, 4>& combs, std::size_t apf1, std::size_t apf2) {
  std::int32_t wet = 0;
  for (std::size_t c = 0; c < combs.size(); ++c) wet += product(volume(kCombVolumes[c]), read(combs[c]));
  wet = saturate(wet);
  wet = allPass(wet, apf1, f::dApf1, f::vApf1);
  return allPass(wet, apf2, f::dApf2, f::vApf2);
}

void ReverbCore::tick(std::int16_t inLeft, std::int16_t inRight, std::int16_t& outLeft, std::int16_t& outRight) {
  const std::int32_t left = saturate(product(volume(f::vLIn), inLeft));
  const std::int32_t right = saturate(product(volume(f::vRIn), inRight));
  reflect(f::mLSame, f::dLSame, left);
  reflect(f::mRSame, f::dRSame, right);
  reflect(f::mLDiff, f::dRDiff, left);
  reflect(f::mRDiff, f::dLDiff, right);
  const std::int32_t wetLeft = output(kLeftCombs, f::mLApf1, f::mLApf2);
  const std::int32_t wetRight = output(kRightCombs, f::mRApf1, f::mRApf2);
  outLeft = saturate(product(wetLeft, depthLeft_));
  outRight = saturate(product(wetRight, depthRight_));
  at_ = (at_ + 1) % samples_;
}

}  // namespace kamata::audio
