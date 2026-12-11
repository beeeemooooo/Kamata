// The fingerprint must notice flushed denormals: with flush-to-zero set (and, on
// x86, denormals-are-zero) it has to differ from the stored value. Without this
// the subnormal probes could be dead and the header would claim more than it
// checks. x64: MXCSR's FTZ and DAZ; arm64 (the Mac, K13): FPCR.FZ, which flushes
// both the inputs and the results.
#include <cstdint>
#include <cstdio>
#if !defined(__aarch64__) && !defined(_M_ARM64)
#include <pmmintrin.h>
#endif

#include "core/maths_fingerprint.h"

constexpr std::uint64_t kStored = 0x70e6aca049432165ull;  // keep equal to maths_fingerprint_test.cpp

namespace {

void setFlushToZero() {
#if defined(__aarch64__)
  std::uint64_t fpcr = 0;
  asm volatile("mrs %0, fpcr" : "=r"(fpcr));
  fpcr |= std::uint64_t{1} << 24;   // FZ
  asm volatile("msr fpcr, %0" : : "r"(fpcr));
#elif defined(_M_ARM64)
#error "maths_fingerprint_ftz_test: no FPCR access written for MSVC on arm64"
#else
  _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
  _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
#endif
}

}  // namespace

int main() {
  const std::uint64_t before = kamata::core::mathsFingerprint();
  setFlushToZero();
  const std::uint64_t flushed = kamata::core::mathsFingerprint();
  std::printf("normal %016llx, flushed %016llx\n", static_cast<unsigned long long>(before),
              static_cast<unsigned long long>(flushed));
  return before == kStored && flushed != kStored ? 0 : 1;
}
