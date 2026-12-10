#pragma once
// The reverb of one half of the voices (docs/behaviour/audio-mixer.md 8.3 and 8.4): the console's reverb, in integers. It takes the half's send at the mixer's rate, one frame at a time,
// brings it down to the tick rate (reverb_resampler.h), runs the tick (reverb_core.h) on every second frame and brings the wet output back up. The mode's values are the game driver's
// (assets/sound/reverb_modes.h); the rate and the phasing of the resamplers are assumptions, listed in the document.
#include <cstdint>

#include "assets/sound/reverb_modes.h"
#include "audio/reverb_core.h"
#include "audio/reverb_resampler.h"

namespace kamata::audio {

class Reverb {
 public:
  // Takes a mode and empties everything it holds (the work area, the resamplers) with a depth of 0; false and unchanged for a mode `ReverbCore::setMode` refuses. Never allocates.
  bool setMode(const assets::ReverbMode& mode);

  // The depth of each side (the console's EVOL registers: 0x7FFF is nearly full, 0x8000 inverts).
  void setDepth(std::int16_t left, std::int16_t right) { core_.setDepth(left, right); }

  // One frame of the send in, a wet frame out, after the depth. The send is clamped to 16 bits. The left side is sampled on even frames and the right on odd ones, and the tick runs on the
  // odd one, with both.
  void process(std::int32_t inLeft, std::int32_t inRight, std::int32_t& outLeft, std::int32_t& outRight);

 private:
  ReverbCore core_;
  ReverbDecimator decimateLeft_, decimateRight_;
  ReverbInterpolator interpolateLeft_, interpolateRight_;
  std::int16_t sampledLeft_ = 0;
  bool odd_ = false;   // the next frame is an odd one
};

}  // namespace kamata::audio
