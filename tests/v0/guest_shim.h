// Stand-in guest context and runtime for the V0 harness self-test (bring-up
// only, never linked into kamata; plan 7.2). Kamata's own: it models no
// machine. Memory is a flat block the harness owns, and any access outside
// plain main RAM is counted and reported as a violation.
#pragma once

#include <cstdint>

#include <immintrin.h>

namespace kamata::v0 {

constexpr std::uint32_t kGuestRamMask = 32u * 1024u * 1024u - 1u;

struct GuestContext {
  __m128i r[32] = {};
  float f[32] = {};
};

struct V0Violations {
  unsigned special_accesses = 0;
  std::uint32_t first_special_address = 0;
};

class GuestRuntime {
 public:
  // Main RAM (user segment below 256 MiB, or through the two mirrors) is the
  // only thing a V0 function may touch; anything else is a violation.
  static bool is_special_address(std::uint32_t addr) {
    const std::uint32_t top = addr >> 28;
    return !(top == 0x0u || top == 0x8u || top == 0xAu);
  }
  std::uint32_t load32(std::uint32_t addr) {
    note(addr);
    return 0;
  }
  V0Violations violations;

 private:
  void note(std::uint32_t a) {
    if (violations.special_accesses++ == 0) violations.first_special_address = a;
  }
};

}  // namespace kamata::v0
