#pragma once
// The mixer's output high-pass (docs/behaviour/audio-mixer.md 5.1): a first-order DC blocker, one for each channel, between the master level and the 16-bit clamp. Ours, tuned by
// measurement of the oracle's mix (V6, docs/behaviour/audio-compare.md; BASELINES "K4 M3"). Integer arithmetic only, with the coefficient a literal worked out offline, so that the
// output is the same on every compiler. The state lives across blocks: two renders of 400 frames equal one of 800.
#include <cstdint>

namespace kamata::audio {

class HighPass {
 public:
  // The next output for the next input: y[n] = x[n] - x[n-1] + R y[n-1], with R = 16,693,096 / 2^24 = 0.994986 (the -3 dB point at 38.4 Hz at 48 kHz). The input is held to
  // plus and minus 2^22 (beyond any sum the bus can reach short of a fault, and far beyond the clamp), the state keeps 12 fractional bits and the output is rounded.
  std::int32_t process(std::int32_t input) {
    constexpr std::int64_t kLimit = std::int64_t{1} << 22;
    constexpr std::int64_t kCoefficient = 16693096;  // R in 2^-24
    constexpr std::uint32_t kStateBits = 12, kCoefficientBits = 24;
    const std::int64_t x = input > kLimit ? kLimit : (input < -kLimit ? -kLimit : input);
    state_ = ((x - previous_) << kStateBits) + ((kCoefficient * state_ + (std::int64_t{1} << (kCoefficientBits - 1))) >> kCoefficientBits);
    previous_ = x;
    return static_cast<std::int32_t>((state_ + (std::int64_t{1} << (kStateBits - 1))) >> kStateBits);
  }

 private:
  std::int64_t previous_ = 0;  // the last input
  std::int64_t state_ = 0;     // the last output, in 2^-12
};

}  // namespace kamata::audio
