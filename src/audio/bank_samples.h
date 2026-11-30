#pragma once
// A sample source over decoded banks: the samples of each bank entry (`assets::readSoundBankEntry`) kept by the entry's number. It reads no disc; whoever has decoded a bank
// adds it. Used by the host and by `kamatatool sound-render`.
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "audio/sample_source.h"

namespace kamata::audio {

class BankSamples final : public SampleSource {
 public:
  const assets::SoundSample* find(core::SampleRef ref) const override {
    const auto bank = banks_.find(ref.bank);
    if (bank == banks_.end() || ref.sample >= bank->second.size()) return nullptr;
    return &bank->second[ref.sample];
  }

  // Adds a bank's samples (in the order of the bank's sample index), in place of any the entry had.
  void add(std::uint32_t entry, std::vector<assets::SoundSample> samples) { banks_[entry] = std::move(samples); }

 private:
  std::map<std::uint32_t, std::vector<assets::SoundSample>> banks_;
};

}  // namespace kamata::audio
