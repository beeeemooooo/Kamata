#pragma once
// The mixer's output treble droop (docs/behaviour/audio-mixer.md 5.3): a three-tap smoother, one for each channel, between the master level and the high-pass. Ours, tuned by
// measurement of the oracle's mix (V6, docs/behaviour/audio-compare.md; BASELINES "K4 V6 gate, round 1"). Integer arithmetic only, the taps literals worked out offline, so that
// the output is the same on every compiler. The history lives across blocks: two renders of 400 frames equal one of 800.
#include <cstdint>

namespace kamata::audio {

class TrebleDroop {
 public:
  // y[n] = a x[n] + (1 - 2a) x[n-1] + a x[n-2], with a = 3,047 / 2^15 = 0.0930: 0 dB at 0 Hz, -0.2 dB at 4 kHz, -0.85 dB at 8 kHz, -1.8 dB at 12 kHz, -4.0 dB at 24 kHz. The history
  // before the first input is that input (a constant stays itself from the first frame), and the sum is rounded to nearest.
  std::int32_t process(std::int32_t input) {
    constexpr std::int64_t kSide = 3047, kCentre = (std::int64_t{1} << 15) - 2 * kSide;
    constexpr std::uint32_t kBits = 15;
    if (!primed_) {
      older_ = newer_ = input;
      primed_ = true;
    }
    const std::int64_t sum = kSide * (input + older_) + kCentre * newer_;
    older_ = newer_;
    newer_ = input;
    return static_cast<std::int32_t>((sum + (std::int64_t{1} << (kBits - 1))) >> kBits);
  }

 private:
  bool primed_ = false;
  std::int64_t newer_ = 0;  // the last input
  std::int64_t older_ = 0;  // the input before it
};

}  // namespace kamata::audio
