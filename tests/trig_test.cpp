// src/core/trig.h and rotation.h: the game's own sine and cosine and rotation matrices. They are checked against the host's
// maths only for sanity (a tolerance, in a test; the simulation never calls the host libm); the exact comparison with the
// game's code is the V0 test (tests/v1/v0_ports.cpp) and the lockstep.
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/convert.h"
#include "core/rotation.h"
#include "core/trig.h"

using namespace kamata::core;

namespace {

bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

void testSineAndCosine() {
  for (float x = -100.0f; x <= 100.0f; x += 0.37f) {
    CHECK(near(gameSin(x), std::sin(x), 2e-6f));
    CHECK(near(gameCos(x), std::cos(x), 2e-6f));
  }
  CHECK(gameSin(0.0f) == 0.0f && gameCos(0.0f) == 1.0f);
  CHECK(std::bit_cast<std::uint32_t>(gameSin(-0.0f)) == 0x80000000u);  // a tiny argument returns itself
  CHECK(gameSin(1e-30f) == 1e-30f);
}

void testNonFiniteAndHuge() {
  const float inf = std::bit_cast<float>(0x7F800000u);
  CHECK(std::isnan(gameSin(inf)) && std::isnan(gameCos(-inf)));
  CHECK(std::isnan(gameSin(std::bit_cast<float>(0x7FC00000u))));
}

// Above 201 radians the long reduction is used. Values from exact arithmetic (900 bits of pi, computed outside): the quadrant modulo 8 and the
// remainder of the argument after the nearest multiple of pi/2, then the sine and cosine they give.
void testLongArguments() {
  struct Case {
    std::uint32_t bits;
    std::int32_t quadrant;
    double remainder;
  };
  static const Case cases[] = {
      {0x43498000u, 0, 0.43807017025323275},    // 201.5, the first above the limit
      {0x447A0000u, 5, -0.5972601683491464},    // 1000
      {0x4640E6B6u, 4, -0.7813942328874272},    // 12345.678
      {0x49742400u, 4, -0.357564167085735},    // 1e6
      {0x4797E8E3u, 3, -0.20668374930610123},  // 77777.77
      {0x7F61B1E6u, 1, 0.5055569384061985},    // 3e38, the largest exponents
  };
  for (const Case& c : cases) {
    const float x = std::bit_cast<float>(c.bits);
    const RemPio2 r = remPio2(x);
    CHECK(r.quadrant == c.quadrant);
    CHECK(std::fabs(static_cast<double>(r.y[0]) + static_cast<double>(r.y[1]) - c.remainder) < 1e-11);
    CHECK(near(gameSin(x), static_cast<float>(std::sin(static_cast<double>(x))), 2e-6f));
    CHECK(near(gameCos(x), static_cast<float>(std::cos(static_cast<double>(x))), 2e-6f));
    // a negative argument is the same reduction negated, and the sine and cosine follow
    const RemPio2 n = remPio2(-x);
    CHECK(n.quadrant == -r.quadrant && n.y[0] == -r.y[0] && n.y[1] == -r.y[1]);
    CHECK(near(gameSin(-x), -gameSin(x), 1e-7f) && near(gameCos(-x), gameCos(x), 1e-7f));
  }
  CHECK(std::isfinite(gameSin(1e30f)) && std::fabs(gameSin(1e30f)) <= 1.0f && std::fabs(gameCos(-3.0e38f)) <= 1.0f);
}

void testSoftFloatConversion() {
  CHECK(softFloatToInt32(1.9f) == 1 && softFloatToInt32(-1.9f) == -1);
  CHECK(softFloatToInt32(std::bit_cast<float>(0x7F800000u)) == INT32_MAX);  // Inf saturates
  CHECK(softFloatToInt32(std::bit_cast<float>(0xFF800000u)) == INT32_MIN);
  CHECK(softFloatToInt32(std::bit_cast<float>(0xFFC00000u)) == 0);  // a NaN gives 0, where the hardware conversion saturates (atan_table_test.cpp checks truncateToInt32 of it)
}

void testReduction() {
  for (float x = -200.0f; x <= 200.0f; x += 0.73f) {
    const RemPio2 r = remPio2(x);
    // x = n * pi/2 + y0 + y1 and |y0| is at most about pi/4
    CHECK(std::fabs(r.y[0]) <= 0.7854f);
    CHECK(near(static_cast<float>(r.quadrant) * kHalfPi + r.y[0] + r.y[1], x, 1e-4f * (1.0f + std::fabs(x))));
  }
}

void testRotations() {
  for (float angle = -3.14f; angle <= 3.14f; angle += 0.131f) {
    const SinCos a = sinCosOfAngle(angle);
    CHECK(near(a.sine, std::sin(angle), 3e-4f) && near(a.cosine, std::cos(angle), 3e-4f));
  }
  const float quarter = kHalfPi;
  const Mat4 z = rotationZ(quarter);
  CHECK(near(z.row[0].x, 0.0f, 1e-4f) && near(z.row[0].y, 1.0f, 1e-4f) && near(z.row[1].x, -1.0f, 1e-4f));
  const Mat4 x = rotationX(quarter);
  CHECK(x.row[0].x == 1.0f && near(x.row[1].z, 1.0f, 1e-4f) && near(x.row[2].y, -1.0f, 1e-4f));
  const Mat4 y = rotationY(quarter);
  CHECK(y.row[1].y == 1.0f && near(y.row[0].z, -1.0f, 1e-4f) && near(y.row[2].x, 1.0f, 1e-4f));
  CHECK(z.row[3].w == 1.0f && z.row[2].z == 1.0f);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runTrigUnit() {
  testSineAndCosine();
  testNonFiniteAndHuge();
  testLongArguments();
  testSoftFloatConversion();
  testReduction();
  testRotations();
  std::printf(g_failures ? "%d check(s) failed\n" : "trig tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
