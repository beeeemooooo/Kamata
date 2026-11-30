#pragma once
// The hash of what the mixer made (docs/K4_PLAN.md 1, "mixer output hash stable"): FNV-1a 64 over the samples as little-endian 16-bit bytes, so that the value does not depend on
// the machine's byte order. Passing the previous value as `seed` chains ticks into one hash of the whole run.
#include <cstdint>
#include <span>

#include "core/hash.h"

namespace kamata::audio {

std::uint64_t hashOutput(std::span<const std::int16_t> samples, std::uint64_t seed = core::kFnvOffset);

// The hash of a run: each tick's block hashed with the one before as its seed. The host's engine and `kamatatool sound-render` use this one, so that they print one number for one run.
class OutputHashChain {
 public:
  void add(std::span<const std::int16_t> block) { value_ = hashOutput(block, value_); }
  std::uint64_t value() const { return value_; }

 private:
  std::uint64_t value_ = core::kFnvOffset;
};

}  // namespace kamata::audio
