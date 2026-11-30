// The fingerprint must notice flushed denormals: with flush-to-zero and
// denormals-are-zero set it has to differ from the stored value. Without this
// the subnormal probes could be dead and the header would claim more than it
// checks. x86 only, like the rest of this PC's tests.
#include <cstdint>
#include <cstdio>
#include <pmmintrin.h>

#include "core/maths_fingerprint.h"

constexpr std::uint64_t kStored = 0x70e6aca049432165ull;  // keep equal to maths_fingerprint_test.cpp

int main() {
  const std::uint64_t before = kamata::core::mathsFingerprint();
  _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
  _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
  const std::uint64_t flushed = kamata::core::mathsFingerprint();
  std::printf("normal %016llx, flushed %016llx\n", static_cast<unsigned long long>(before),
              static_cast<unsigned long long>(flushed));
  return before == kStored && flushed != kStored ? 0 : 1;
}
