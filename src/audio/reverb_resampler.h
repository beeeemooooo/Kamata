#pragma once
// The reverb's two resamplers (docs/behaviour/audio-mixer.md 8.4): the tick runs at half the mixer's rate, so the send is brought down to it and the wet output up from it through the console's
// 39-tap half-band filter (centre 0x4000, odd offsets of 1 to 19 as `kReverbFilter`, even offsets 0). Both are causal: the filter's centre is taken that many samples behind the newest, so
// what comes out is late by the fixed amounts the comments of each say.
#include <array>
#include <cstdint>

namespace kamata::audio {

// The filter's odd-offset taps (offsets 1, 3 ... 19 on each side of the centre) in 15-bit fractions; the centre tap is 0x4000. The whole filter sums to 0x7FFE: a gain of 1 at DC.
inline constexpr std::array<std::int32_t, 10> kReverbFilter = {0x2806, -0x0B90, 0x0534, -0x0268, 0x010A, -0x0067, 0x0023, -0x000A, 0x0002, -0x0001};
inline constexpr std::int32_t kReverbFilterCentre = 0x4000;

// Mixer rate to tick rate: every sample goes in; `take` gives the filtered sample at the position that is 19 samples behind the newest (the filter's centre), for the call to make on every
// second sample. Gain 1 at DC; late by 19 samples.
class ReverbDecimator {
 public:
  void push(std::int16_t sample) { history_[++newest_ & kMask] = sample; }
  std::int16_t take() const;
  void clear() { *this = ReverbDecimator{}; }

 private:
  static constexpr std::uint32_t kMask = 63;   // the 39 samples of the filter, in a power of two
  std::array<std::int16_t, kMask + 1> history_{};
  std::uint32_t newest_ = 0;
};

// Tick rate to mixer rate: the outputs of the ticks go in, two samples come out for each. The samples of the mixer's rate are the ticks' outputs with a sample of silence between each
// (zero-stuffed) through the filter at twice its gain, so that a sample on a tick's position is that tick's output as it is, and the one between two is the filter's sum over the ticks
// round it. `aligned(lag)` is the output on the position of the tick that is `lag` behind the newest (10 or more: the filter reaches 10 ticks ahead); `between(lag)` the sample after the
// position of the tick `lag` behind the newest (10 or 11). Late by the lag, 10 ticks (20 samples) at the least.
class ReverbInterpolator {
 public:
  void push(std::int16_t output) { history_[++newest_ & kMask] = output; }
  std::int16_t aligned(std::uint32_t lag) const { return at(lag); }
  std::int16_t between(std::uint32_t lag) const;
  void clear() { *this = ReverbInterpolator{}; }

 private:
  static constexpr std::uint32_t kMask = 31;
  std::int16_t at(std::uint32_t lag) const { return history_[(newest_ - lag) & kMask]; }
  std::array<std::int16_t, kMask + 1> history_{};
  std::uint32_t newest_ = 0;
};

}  // namespace kamata::audio
