#pragma once
// Counts the denormal floats the ported functions write, and the intermediate products a thunk reports that the original flushes (test-only,
// tests/v1/thunk.h). The original flushes a denormal result to
// zero (behaviour/arithmetic.md 3.7); plain float keeps it, and generated code that reads it afterwards can then differ from the
// oracle by more bytes than the all-plain bound (BASELINES, "K1 batch 5"). The lockstep gives such a call its own allowance.
#include <bit>
#include <cstdint>

namespace kamata::v1 {

inline std::uint64_t g_denormalOutputs = 0;

inline void countDenormal(float value) {
  const std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
  if ((bits & 0x7F800000u) == 0 && (bits & 0x007FFFFFu) != 0) ++g_denormalOutputs;
}

}  // namespace kamata::v1
