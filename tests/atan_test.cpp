// The game's single-precision arctangent (src/core/atan.h): hand-worked values, the branches of atan2f (the axes, the infinities, the origin and the NaN),
// and the symmetries. The comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp).
#include <cmath>
#include <cstdio>

#include "check.h"
#include "core/atan.h"
#include "core/float_bits.h"

namespace {

using kamata::core::arctangent;
using kamata::core::bitsToFloat;
using kamata::core::floatToBits;
using kamata::core::MathLibraryMode;

// atan2f as the game's data sets it up: the library's mode word holds 1.
float atan2Xopen(float y, float x) { return kamata::core::arctangent2(y, x, MathLibraryMode::Xopen).value; }

constexpr float kPi = 3.14159274f;
constexpr float kHalfPi = 1.57079637f;

bool near(float a, float b, float tolerance = 1e-6f) { return std::fabs(a - b) <= tolerance; }

void arctangentOfKnownValues() {
  CHECK(arctangent(0.0f) == 0.0f);
  CHECK(floatToBits(arctangent(-0.0f)) == 0x80000000u);  // |x| < 2^-29: x itself
  CHECK(near(arctangent(1.0f), kPi / 4));
  CHECK(near(arctangent(-1.0f), -kPi / 4));
  CHECK(near(arctangent(0.5f), 0.4636476f));
  CHECK(near(arctangent(2.0f), 1.1071487f));
  CHECK(near(arctangent(100.0f), 1.5607966f));
  CHECK(near(arctangent(1.0e20f), kHalfPi));
  CHECK(near(arctangent(-1.0e20f), -kHalfPi));
  CHECK(std::isnan(arctangent(bitsToFloat(0x7FC00000u))));
}

void arctangent2QuadrantsAndAxes() {
  CHECK(near(atan2Xopen(1.0f, 1.0f), kPi / 4));
  CHECK(near(atan2Xopen(1.0f, -1.0f), 3 * kPi / 4));
  CHECK(near(atan2Xopen(-1.0f, -1.0f), -3 * kPi / 4));
  CHECK(near(atan2Xopen(-1.0f, 1.0f), -kPi / 4));
  CHECK(near(atan2Xopen(1.0f, 0.0f), kHalfPi));
  CHECK(near(atan2Xopen(-1.0f, 0.0f), -kHalfPi));
  CHECK(atan2Xopen(0.0f, 1.0f) == 0.0f);
  CHECK(near(atan2Xopen(0.0f, -1.0f), kPi));
  CHECK(near(atan2Xopen(-0.0f, -1.0f), -kPi));
  CHECK(floatToBits(atan2Xopen(-0.0f, 2.0f)) == 0x80000000u);
}

void arctangent2InfinitiesAndNan() {
  const float inf = bitsToFloat(0x7F800000u);
  CHECK(near(atan2Xopen(inf, inf), kPi / 4));
  CHECK(near(atan2Xopen(inf, -inf), 3 * kPi / 4));
  CHECK(near(atan2Xopen(-inf, inf), -kPi / 4));
  CHECK(atan2Xopen(1.0f, inf) == 0.0f);
  CHECK(near(atan2Xopen(1.0f, -inf), kPi));
  CHECK(near(atan2Xopen(inf, 1.0f), kHalfPi));
  CHECK(std::isnan(atan2Xopen(bitsToFloat(0x7FC00000u), 1.0f)));
  CHECK(std::isnan(atan2Xopen(1.0f, bitsToFloat(0x7FC00000u))));
}

// The origin is a domain error in the game's library in every mode but the IEEE one: the result is +0 for all four zeros and the error code is the
// domain error; in the IEEE mode the core's value stands (zero with the sign of y, or plus or minus pi) and no error is reported.
void theOriginIsADomainErrorExceptInTheIeeeMode() {
  for (const float y : {0.0f, -0.0f})
    for (const float x : {0.0f, -0.0f})
      for (const MathLibraryMode mode : {MathLibraryMode::Svid, MathLibraryMode::Xopen, MathLibraryMode::Posix}) {
        const auto angle = kamata::core::arctangent2(y, x, mode);
        CHECK(floatToBits(angle.value) == 0u);
        CHECK(angle.errorCode == kamata::core::kDomainError);
      }
  const auto ieee = kamata::core::arctangent2(0.0f, -0.0f, MathLibraryMode::Ieee);
  CHECK(near(ieee.value, kPi) && ieee.errorCode == 0);
  CHECK(floatToBits(kamata::core::arctangent2(-0.0f, 0.0f, MathLibraryMode::Ieee).value) == 0x80000000u);
  CHECK(kamata::core::arctangent2(1.0f, 1.0f, MathLibraryMode::Posix).errorCode == 0);
}

// The odd symmetry of the arctangent and the tiny ratio, which the original cuts short.
void symmetryAndExtremeRatios() {
  for (const float x : {0.1f, 0.4f, 0.6f, 1.1f, 1.3f, 2.4f, 7.0f, 1.0e5f}) CHECK(arctangent(-x) == -arctangent(x));
  CHECK(near(atan2Xopen(1.0e-30f, 1.0f), 0.0f, 1e-20f));
  CHECK(near(atan2Xopen(1.0f, 1.0e30f), 0.0f, 1e-20f));
  CHECK(near(atan2Xopen(1.0e30f, 1.0f), kHalfPi));
  CHECK(near(atan2Xopen(1.0f, -1.0e30f), kPi));
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runAtanUnit() {
  arctangentOfKnownValues();
  arctangent2QuadrantsAndAxes();
  arctangent2InfinitiesAndNan();
  theOriginIsADomainErrorExceptInTheIeeeMode();
  symmetryAndExtremeRatios();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("atan tests passed\n");
  return 0;
}
