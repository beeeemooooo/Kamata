#pragma once
// Which sample of which sound bank a sound plays (K4_PLAN decision 3): the game's tables name a sample by where it lay in the sound processor's memory, and the program has no
// such memory. `bank` is the archive entry of the sound bank (what `assets::readSoundBankEntry` is given) and `sample` the sample's index in that bank, counted from 0 as assets
// numbers it. Plain values, so that a record that holds one can be copied, compared and hashed bytewise.
#include <compare>
#include <cstdint>

namespace kamata::core {

struct SampleRef {
  std::uint16_t bank;
  std::uint16_t sample;
  friend constexpr auto operator<=>(const SampleRef&, const SampleRef&) = default;
};

}  // namespace kamata::core
