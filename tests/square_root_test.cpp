// The game's square root (src/core/square_root.h): fdlibm's integer algorithm against the host's correctly rounded root, the special
// values, and the `sqrtf` wrapper's error convention. The comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp).
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/square_root.h"

using namespace kamata::core;

namespace {

float fromBits(std::uint32_t bits) { return std::bit_cast<float>(bits); }
std::uint32_t bitsOf(float value) { return std::bit_cast<std::uint32_t>(value); }

void testRoots() {
  CHECK(squareRoot(4.0f) == 2.0f && squareRoot(1.0f) == 1.0f && squareRoot(0.25f) == 0.5f && squareRoot(2.0f) == 1.41421354f);
  CHECK(bitsOf(squareRoot(0.0f)) == 0u && bitsOf(squareRoot(-0.0f)) == 0x80000000u);
  // the algorithm rounds correctly: it agrees with the host's root on normals (a run of mantissas at each of 64 exponents) and on denormals
  std::uint32_t state = 12345u;
  int differ = 0;
  for (std::uint32_t exponent = 1; exponent < 255; exponent += 4)
    for (int i = 0; i < 400; ++i) {
      state = state * 1664525u + 1013904223u;
      const float x = fromBits((exponent << 23) | (state >> 9));
      differ += bitsOf(squareRoot(x)) != bitsOf(std::sqrt(x));
    }
  for (std::uint32_t mantissa = 1; mantissa < 0x800000u; mantissa += 4099u) {
    const float x = fromBits(mantissa);
    differ += bitsOf(squareRoot(x)) != bitsOf(std::sqrt(x));
  }
  CHECK(differ == 0);
}

void testSpecialValues() {
  CHECK(squareRoot(fromBits(0x7F800000u)) == fromBits(0x7F800000u));  // the root of infinity
  CHECK(isNan(squareRoot(fromBits(0x7FC00000u))));
  CHECK(isNan(squareRoot(-4.0f)));                                   // a negative number gives a NaN
  CHECK(isNan(fromBits(0x7FC00000u)) && isNan(fromBits(0xFFFFFFFFu)) && isNan(fromBits(0x7F800001u)));
  CHECK(bitsOf(absolute(-0.0f)) == 0u && bitsOf(absolute(fromBits(0xFFC00001u))) == 0x7FC00001u && absolute(-2.5f) == 2.5f);
  CHECK(!isNan(fromBits(0x7F800000u)) && !isNan(0.0f) && !isNan(-1.0f) && !isNan(fromBits(0xFF800000u)));
}

void testCheckedRoot() {
  const double nan = std::bit_cast<double>(0x7FF8000000000000ull);
  CheckedRoot r = checkedSquareRoot(9.0f, MathLibraryMode::Xopen, nan);
  CHECK(r.value == 3.0f && r.errorCode == 0);
  // a negative number is a domain error in every mode but the IEEE one: the library's error value and errno
  r = checkedSquareRoot(-9.0f, MathLibraryMode::Xopen, nan);
  CHECK(bitsOf(r.value) == 0x7FB00000u && r.errorCode == kDomainError);
  r = checkedSquareRoot(-9.0f, MathLibraryMode::Svid, nan);
  CHECK(r.value == 0.0f && r.errorCode == kDomainError);
  r = checkedSquareRoot(-9.0f, MathLibraryMode::Posix, 5.0);
  CHECK(r.value == 5.0f && r.errorCode == kDomainError);
  r = checkedSquareRoot(-9.0f, MathLibraryMode::Ieee, nan);
  CHECK(isNan(r.value) && r.errorCode == 0);
  // a NaN and a negative zero are not errors
  CHECK(checkedSquareRoot(fromBits(0xFFC00000u), MathLibraryMode::Xopen, nan).errorCode == 0);
  CHECK(checkedSquareRoot(-0.0f, MathLibraryMode::Xopen, nan).errorCode == 0);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runSquareRootUnit() {
  testRoots();
  testSpecialValues();
  testCheckedRoot();
  std::printf(g_failures ? "%d check(s) failed\n" : "square root tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
