#pragma once
// The selector of the attract loop's demos (docs/behaviour/demo-selector.md; D810): which course group, which sub and which sound ramp word the next demo takes. A plain state over the game's own arithmetic:
// `0x218E58` (the boot's start: the sub 0, the list used up), `0x218D80` (the refill: the list 0 to 6 shuffled by 7 swaps of two draws of the generator `0x211AA0`) and `0x218E68` (the pick). No hardware is
// modelled: the game seeds the generator from a hardware timer, which Kamata has not; the seed is a parameter, and the program gives it the oracle's measured value (D810, **ours**).
#include <array>
#include <cstdint>

namespace kamata::sim {

inline constexpr std::uint32_t kDemoListSize = 7;      // the demos a refill orders
inline constexpr std::uint32_t kDemoRampGroups = 8;    // the table of `0x2F28D0`: 8 groups of 3 words
inline constexpr std::uint32_t kDemoSubs = 3;

struct DemoPick {
  std::int32_t group = 0;
  std::int32_t sub = 0;   // hub +0x1C
  std::int32_t ramp = 0;  // the word of the table at (group, sub): the sound ramp, written to `0x1DC0040`
};

class DemoSelector {
 public:
  // `rampTable` is the executable's table at `0x2F28D0` (read at load); `timerSeed` is the generator's seed at every refill (ours: the game reads a hardware timer there).
  DemoSelector(const std::array<std::int32_t, kDemoRampGroups * kDemoSubs>& rampTable, std::uint32_t timerSeed) : ramps_(rampTable), timerSeed_(timerSeed) {}

  DemoPick next();

 private:
  void refill();

  std::array<std::int32_t, kDemoRampGroups * kDemoSubs> ramps_;
  std::uint32_t timerSeed_;
  std::array<std::int32_t, kDemoListSize> list_{};
  std::uint32_t index_ = kDemoListSize;   // `iGpffffa420`: 7 at the start, so that the first pick refills
  std::int32_t sub_ = 0;                  // `iGpffffa41c`
};

}  // namespace kamata::sim
