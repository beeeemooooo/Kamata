#pragma once
// Made-up reverb modes for the tests that need a mixer with a reverb (not the driver's: no disc in these tests). A mode is an echo: the left input comes back once, 4 * delay ticks later, on
// the left; the right the same, laid out so that no write of one tap lands on the data of another. The left's data is written at `delay` units and read at 0; the right's is written at
// `2 * delay + 1` and read at `delay + 1` (a read has to be later in its tick than no write of the other's data: the writes of a tick come first); every other write the formula makes is put at
// `2 * delay + 2` and beyond, past the data it could land on.
#include <array>
#include <cstddef>
#include <cstdint>

#include "assets/sound/reverb_modes.h"

namespace kamata::test {

// An echo of `delay` units (4 * delay ticks, 8 * delay frames at the mixer's rate) in a work area of `2 * delay + 10` units. `wall` feeds the left's echo back into itself (0: no feedback).
inline assets::ReverbMode echoMode(std::uint32_t delay, std::int16_t wall = 0) {
  namespace f = assets::reverb_field;
  assets::ReverbMode mode;
  mode.workUnits = 2 * delay + 10;
  auto& v = mode.fields;
  const auto units = [](std::uint32_t n) { return static_cast<std::int16_t>(n); };
  v[f::vIir] = 0x7FFF;
  v[f::vComb1] = 0x7FFF;
  v[f::vWall] = wall;
  v[f::vLIn] = 0x7FFF;
  v[f::vRIn] = 0x7FFF;
  v[f::mLSame] = units(delay);
  v[f::mLComb1] = 0;
  v[f::dLSame] = 0;   // the feedback reads the left's own echo
  v[f::mRSame] = units(2 * delay + 1);
  v[f::mRComb1] = units(delay + 1);
  v[f::dRSame] = units(delay + 1);
  v[f::mLDiff] = units(2 * delay + 2);
  v[f::mRDiff] = units(2 * delay + 3);
  v[f::mLApf1] = units(2 * delay + 4);
  v[f::mRApf1] = units(2 * delay + 5);
  v[f::mLApf2] = units(2 * delay + 6);
  v[f::mRApf2] = units(2 * delay + 7);
  // The remaining combs read where the first does, with no volume; the all-passes have no size and no gain, so they pass the sum through.
  v[f::mLComb2] = v[f::mLComb3] = v[f::mLComb4] = 0;
  v[f::mRComb2] = v[f::mRComb3] = v[f::mRComb4] = units(delay + 1);
  v[f::dLDiff] = v[f::dRDiff] = units(2 * delay + 8);
  return mode;
}

// Ten modes as the driver has, each an echo of its own length: mode m is `50 + 25 * m` units (mode 2: 800 frames, mode 3: 1,000).
inline assets::ReverbModes echoModes() {
  assets::ReverbModes modes;
  for (std::uint32_t m = 0; m < assets::kReverbModeCount; ++m) modes.modes.push_back(echoMode(50 + 25 * m));
  return modes;
}

}  // namespace kamata::test
