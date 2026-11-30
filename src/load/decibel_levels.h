#pragma once
// The table of 16 levels of one sound ramp from its base level (0x29BB88, K4 Q4c; docs/behaviour/fields-sound.md 3): step 12 holds the base, each step on either side is one decibel (20 log10) from the
// next, down to step 1 (step 0 is 0) and up to step 15 (cut at 0xFFFF), every step cut to a whole number. The game chains soft-double log10 and pow without cutting between steps, so step 12 - k is
// floor(base * 10^(-k/20)) and step 12 + k is floor(base * 10^(k/20)). Made here with no libm: the whole number is the largest n with n^20 * 10^k <= base^20 (down) or n^20 <= base^20 * 10^k (up),
// found by a binary search over exact unsigned integers. A value so near a whole number that the game's double rounding could decide the other way (within a relative 2^-30) is refused.
#include <array>
#include <cstdint>

#include "core/outcome.h"
#include "sim/sound_ramp_levels.h"

namespace kamata::load {

core::Outcome<std::array<std::uint16_t, sim::kLevelSteps>> decibelLevels(std::int32_t base);

}  // namespace kamata::load
