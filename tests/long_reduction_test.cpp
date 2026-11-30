// The game's float helpers (core/math_library.h: sign copy, scaling by a power of two, round down) and the long reduction by pi/2
// (core/long_reduction.h). The helpers are checked on hand-worked values and the branches of the originals; the reduction through `remPio2` in
// trig_test.cpp (against exact arithmetic), here only its precisions. The comparison with the game's own code is the V0 test of each function.
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

#include "check.h"
#include "core/float_bits.h"
#include "core/long_reduction.h"
#include "core/math_library.h"

using namespace kamata::core;

namespace {

float fromBits(std::uint32_t bits) { return bitsToFloat(bits); }
std::uint32_t bitsOf(float value) { return floatToBits(value); }

void testCopySign() {
  CHECK(copySign(3.0f, -1.0f) == -3.0f && copySign(-3.0f, 2.0f) == 3.0f && copySign(0.0f, -1.0f) == 0.0f);
  CHECK(bitsOf(copySign(0.0f, -1.0f)) == 0x80000000u && bitsOf(copySign(-0.0f, 1.0f)) == 0u);
  CHECK(bitsOf(copySign(fromBits(0x7FC12345u), -1.0f)) == 0xFFC12345u);  // a NaN keeps its payload
}

void testScale() {
  CHECK(scaleByPowerOfTwo(3.0f, 4) == 48.0f && scaleByPowerOfTwo(-3.0f, -2) == -0.75f && scaleByPowerOfTwo(5.0f, 0) == 5.0f);
  CHECK(bitsOf(scaleByPowerOfTwo(-0.0f, 100)) == 0x80000000u);  // a zero comes back as it is
  // a subnormal argument is scaled up first: 2^-149 * 2^149 = 1
  CHECK(scaleByPowerOfTwo(fromBits(1u), 149) == 1.0f);
  CHECK(scaleByPowerOfTwo(fromBits(1u), -60000) == 0.0f);  // far below the range: tiny times tiny
  // a result in the subnormal range is made by the final multiplication by 2^-25: 2^-126 * 2^-3 = 2^-129
  CHECK(scaleByPowerOfTwo(1.17549435e-38f, -3) == fromBits(0x00100000u));
  CHECK(scaleByPowerOfTwo(1.0f, -149) == fromBits(1u) && scaleByPowerOfTwo(1.0f, -150) == 0.0f);  // the last exponent that is kept, and the first that is not
  CHECK(scaleByPowerOfTwo(1.0f, 127) == 1.70141183e38f);
  CHECK(std::isinf(scaleByPowerOfTwo(1.0f, 128)) && std::isinf(scaleByPowerOfTwo(-1.0f, 200)) && scaleByPowerOfTwo(-1.0f, 200) < 0.0f);
  CHECK(std::isinf(scaleByPowerOfTwo(1.0f, 0x7FFFFFF0)));  // the sum of the exponents wraps below zero: the shift tells it is an overflow
  CHECK(scaleByPowerOfTwo(1.0f, -0x7FFFFFF0) == 0.0f);
  CHECK(std::isinf(scaleByPowerOfTwo(std::numeric_limits<float>::infinity(), -5)) && std::isnan(scaleByPowerOfTwo(fromBits(0x7FC00000u), 3)));
}

void testFloor() {
  CHECK(floorFloat(2.5f) == 2.0f && floorFloat(-2.5f) == -3.0f && floorFloat(0.5f) == 0.0f && floorFloat(-0.5f) == -1.0f);
  CHECK(floorFloat(3.0f) == 3.0f && floorFloat(-3.0f) == -3.0f && floorFloat(8388608.0f) == 8388608.0f && floorFloat(1.0e20f) == 1.0e20f);
  CHECK(bitsOf(floorFloat(0.25f)) == 0u && bitsOf(floorFloat(-0.0f)) == 0x80000000u && bitsOf(floorFloat(0.0f)) == 0u);
  CHECK(floorFloat(-1.0e-20f) == -1.0f && floorFloat(1.0e-20f) == 0.0f);
  CHECK(floorFloat(8388607.5f) == 8388607.0f && floorFloat(-8388607.5f) == -8388608.0f);  // the last half numbers below 2^23
  CHECK(floorFloat(1.99999988f) == 1.0f && floorFloat(-1.00000012f) == -2.0f);
  CHECK(std::isinf(floorFloat(std::numeric_limits<float>::infinity())) && std::isnan(floorFloat(fromBits(0x7FC00000u))));
}

void testLongReduction() {
  // precision 0 gives one float and the same quadrant
  std::array<float, 3> pieces = {250.0f, 0.0f, 0.0f};
  const LongReduction two = longReduction(std::span<const float>(pieces.data(), 1), 20, 2, kTwoOverPi);
  const LongReduction one = longReduction(std::span<const float>(pieces.data(), 1), 20, 0, kTwoOverPi);
  CHECK(one.quadrant == two.quadrant && std::fabs(one.remainder[0] - two.remainder[0]) < 1e-6f && one.remainder[1] == 0.0f);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runLongReductionUnit() {
  testCopySign();
  testScale();
  testFloor();
  testLongReduction();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("math library and long reduction tests passed\n");
  return 0;
}
