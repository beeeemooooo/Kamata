// The maths fingerprint (src/core/maths_fingerprint.h) must have one value on
// every build that follows the simulation's float rules, whatever the
// compiler or the instruction set it targets. The stored value is the one
// recorded in docs/BASELINES.md. This file is built for AVX2 (which has a
// fused multiply-add) so that a build that contracts a * b + c fails here; the
// default x64 build's value is checked by maths_fingerprint_ftz_test.cpp.
#include <cstdint>
#include <cstdio>

#include "core/maths_fingerprint.h"

constexpr std::uint64_t kStored = 0x70e6aca049432165ull;

int main() {
  const std::uint64_t value = kamata::core::mathsFingerprint();
  std::printf("maths fingerprint %016llx (stored %016llx)\n", static_cast<unsigned long long>(value),
              static_cast<unsigned long long>(kStored));
  return value == kStored ? 0 : 1;
}
