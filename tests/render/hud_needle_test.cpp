// The tachometer pointer's angle (src/render/hud/needle_angle.h) over the owner's kind-0 needle file's numbers: the two thresholds 1000 and 8000 and the slopes the
// file holds (the file itself is the user's: these are the numbers the oracle's RAM showed at tick 4,884 of the owner's race, which turned 6,153 revs into 2.700171947479248
// radians). No byte of the game is in it. The check against the generated function is V0 (`v0_hud_needle`).
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/float_bits.h"
#include "render/hud/needle_angle.h"

using namespace kamata;
using kamata::render::hud::needleAngle;

namespace {

assets::HudNeedleRule kindZero() {
  assets::HudNeedleRule file;
  file.low = 1000;
  file.high = 8000;
  file.slopeAbove = 0.000524f;
  file.slopeMiddle = 0.000524f;
  file.slopeBelow = 0.000434f;
  return file;
}

// The values of the original's expression in single precision (computed once in IEEE single: the test would otherwise repeat the function).
void testKindZero() {
  const assets::HudNeedleRule file = kindZero();
  CHECK(core::floatToBits(needleAngle(file, 6153)) == core::floatToBits(2.700171947479248f));  // the oracle's value at tick 4,884
  CHECK(needleAngle(file, 1000) == 0.0f);                                                       // the pointer as the file draws it
  CHECK(needleAngle(file, 0) == -0.4339999854564667f);                                          // below `low` the other slope
  CHECK(needleAngle(file, 999) == -0.00043399998685345054f);
  CHECK(needleAngle(file, 6990) == 3.1387598514556885f);   // just under pi: no turn taken off
  CHECK(needleAngle(file, 7000) == -3.139185667037964f);   // pi and over: a full turn off (the pointer is past the bottom of the dial)
  CHECK(needleAngle(file, 8000) == -2.6151857376098633f);  // the upper threshold itself takes the middle slope
  CHECK(needleAngle(file, 9000) == -2.0911855697631836f);  // above it the third slope (equal to the middle one here)
  CHECK(needleAngle(file, 12000) == -0.5191855430603027f);
}

// A file whose three slopes differ: each range uses its own slope, and the sum is continuous at the thresholds (the original does not blend them).
void testSlopes() {
  assets::HudNeedleRule file;
  file.low = 100;
  file.high = 200;
  file.slopeBelow = 0.001f;
  file.slopeMiddle = 0.002f;
  file.slopeAbove = 0.004f;
  CHECK(needleAngle(file, 50) == -0.05f);
  CHECK(needleAngle(file, 150) == 0.1f);
  CHECK(needleAngle(file, 200) == 0.2f);
  CHECK(needleAngle(file, 250) == 0.4f);
  // Negative revs (a reverse spin of the shown value) go on below `low`.
  CHECK(needleAngle(file, -100) == -0.2f);
}

// The differences wrap like the original's 32-bit subtraction: no overflow at the ends of the int range (a sanitiser stops on a signed overflow).
void testEnds() {
  const assets::HudNeedleRule file = kindZero();
  CHECK(std::isfinite(needleAngle(file, INT32_MIN)));
  CHECK(std::isfinite(needleAngle(file, INT32_MAX)));
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runHudNeedleUnit() {
  testKindZero();
  testSlopes();
  testEnds();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
