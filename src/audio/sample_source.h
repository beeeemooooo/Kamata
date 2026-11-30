#pragma once
// Where the mixer gets a sample from. The mixer never reads the disc: the host gives it a source over the banks it decoded at load (`BankSamples`, bank_samples.h), a test gives
// it a few made-up samples.
#include "assets/sound/sound_sample.h"
#include "core/sample_ref.h"

namespace kamata::audio {

class SampleSource {
 public:
  virtual ~SampleSource() = default;

  // The sample, or null when the source has none by that name. The sample must stay where it is, unchanged, for as long as the mixer is used: a voice plays it in place.
  virtual const assets::SoundSample* find(core::SampleRef ref) const = 0;
};

}  // namespace kamata::audio
