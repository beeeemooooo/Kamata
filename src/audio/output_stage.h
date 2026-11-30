#pragma once
// The mixer's output stage of the game's sound (docs/behaviour/audio-mixer.md 5.1 and 5.3): the treble droop and then the high-pass, each on both channels, between the master level and
// the 16-bit clamp. Ours, tuned by measurement of the oracle's mix (V6). Integer arithmetic only; the state lives across blocks (two renders of 400 frames equal one of 800).
#include <cstdint>

#include "audio/high_pass.h"
#include "audio/treble_droop.h"

namespace kamata::audio {

class OutputStage {
 public:
  // One frame in place: `left` and `right` are the master-scaled bus.
  void process(std::int32_t& left, std::int32_t& right) {
    left = highPassLeft_.process(droopLeft_.process(left));
    right = highPassRight_.process(droopRight_.process(right));
  }

 private:
  TrebleDroop droopLeft_, droopRight_;
  HighPass highPassLeft_, highPassRight_;
};

}  // namespace kamata::audio
