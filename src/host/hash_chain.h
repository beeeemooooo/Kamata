#pragma once
// A hash chained over values in order, from the FNV offset: the way a run's hashes are made (the replay hash of the K1 free run, the facts and stream hashes of K3). One
// definition, so the headless run and the windowed one give the same number for the same run.
#include <cstdint>

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::host {

class HashChain {
 public:
  void add(std::uint64_t value) { value_ = core::mixValue(value_, value); }
  std::uint64_t value() const { return value_; }

 private:
  std::uint64_t value_ = core::kFnvOffset;
};

}  // namespace kamata::host
