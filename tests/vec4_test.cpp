// The vector and angle helpers of src/core (ports of the game's vector library): hand-worked values, the expression order
// where it changes the bits, and the zero-length guard of docs/behaviour/arithmetic.md 6.4. The comparison with the
// game's own code is the V0 test (tests/v1/v0_ports.cpp); these run without the game.
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

#include "check.h"
#include "core/angle.h"
#include "core/rotation.h"
#include "core/vec4.h"

using namespace kamata::core;

namespace {

std::uint32_t bits(float f) { return std::bit_cast<std::uint32_t>(f); }
bool same(const Vec4& a, const Vec4& b) {
  return bits(a.x) == bits(b.x) && bits(a.y) == bits(b.y) && bits(a.z) == bits(b.z) && bits(a.w) == bits(b.w);
}

void testLaneOperations() {
  const Vec4 a{1, 2, 3, 4}, b{10, 20, 30, 40};
  CHECK(same(add(a, b), {11, 22, 33, 44}));
  CHECK(same(subtract(b, a), {9, 18, 27, 36}));
  CHECK(same(multiply(a, b), {10, 40, 90, 160}));
  CHECK(same(scale(a, 0.5f), {0.5f, 1, 1.5f, 2}));
}

void testCrossProduct() {
  CHECK(same(crossProduct({1, 0, 0, 7}, {0, 1, 0, 9}), {0, 0, 1, 0}));  // x cross y is z; w is zero whatever w was
  CHECK(same(crossProduct({0, 1, 0, 0}, {0, 0, 1, 0}), {1, 0, 0, 0}));
  CHECK(same(crossProduct({2, 3, 4, 0}, {5, 6, 7, 0}), {-3, 6, -3, 0}));
}

void testTransform() {
  const Mat4 m{{{1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 15, 16}}};
  // x * row0 + y * row1 + z * row2 + w * row3
  CHECK(same(transform(m, {1, 0, 0, 0}), m.row[0]));
  CHECK(same(transform(m, {0, 0, 0, 1}), m.row[3]));
  CHECK(same(transform(m, {1, 1, 1, 1}), {28, 32, 36, 40}));
  CHECK(same(transform(identity(), {3, 4, 5, 6}), {3, 4, 5, 6}));
}

// The order of the sum matters: (r0 x + r1 y) + r2 z + r3 w differs in the last bit from a sum in the other order.
void testTransformKeepsTheGamesOrder() {
  const Mat4 m{{{16777216.0f, 0, 0, 0}, {1.0f, 0, 0, 0}, {1.0f, 0, 0, 0}, {0, 0, 0, 0}}};
  const Vec4 v{1, 1, 1, 0};
  CHECK(bits(transform(m, v).x) == bits(16777216.0f));  // 2^24 + 1 rounds to 2^24, twice; (1 + 1) first would reach 2^24 + 2
}

void testTranslatedAndIdentity() {
  const Mat4 m{{{1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 15, 16}}};
  const Mat4 t = translated(m, {100, 200, 300, 999});
  CHECK(same(t.row[0], m.row[0]) && same(t.row[2], m.row[2]));
  CHECK(same(t.row[3], {113, 214, 315, 16}));  // the w lane of the translation is not used
  CHECK(same(identity().row[0], {1, 0, 0, 0}) && same(identity().row[3], {0, 0, 0, 1}));
}

void testNormalize() {
  CHECK(same(normalize({3, 0, 4, 99}), {0.6f, 0, 0.8f, 0}));
  CHECK(same(normalize({0, 2, 0, 1}), {0, 1, 0, 0}));
  // The guard: a zero vector stays zero (plain float would give NaN), and keeps its zeros' signs.
  const Vec4 zero = normalize({0, -0.0f, 0, 5});
  CHECK(bits(zero.x) == bits(0.0f) && bits(zero.y) == bits(-0.0f) && bits(zero.z) == bits(0.0f) && zero.w == 0.0f);
  // A vector whose squares underflow to zero has length zero: it is scaled by the largest float, as the original does.
  volatile float tiny = 1e-23f;  // not a constant expression: the check below must run
  CHECK(tiny * tiny == 0.0f);
  CHECK(bits(normalize({tiny, 0, 0, 0}).x) == bits(tiny * FLT_MAX));
  CHECK(std::isfinite(normalize({0, 0, 0, 0}).x));
}

void testAngleDifference() {
  CHECK(angleDifference(1.0f, 0.5f) == 0.5f);
  CHECK(angleDifference(3.0f, -3.0f) < 0.0f);   // 6 is above pi: one turn is taken off
  CHECK(bits(angleDifference(3.0f, -3.0f)) == bits((3.0f - -3.0f) - kTwoPi));
  CHECK(bits(angleDifference(-3.0f, 3.0f)) == bits((-3.0f - 3.0f) + kTwoPi));
  CHECK(angleDifference(kPi, 0.0f) == kPi);     // exactly pi is not above pi
  CHECK(angleDifference(-kPi, 0.0f) == -kPi);
  CHECK(bits(kPi) == 0x40490FDBu && bits(kTwoPi) == 0x40C90FDBu);
  CHECK(angleDifference(100.0f, 0.0f) == 100.0f - kTwoPi);  // one correction only
}

void testInterpolateAngle() {
  CHECK(interpolateAngle(1.0f, 2.0f, 0.5f) == angleDifference(2.0f, 1.0f) * 0.5f + 1.0f);
  CHECK(interpolateAngle(1.0f, 2.0f, 0.0f) == 1.0f && interpolateAngle(1.0f, 2.0f, 1.0f) == 2.0f);
  // across the seam: from 3 to -3 is 0.28 radians forward through pi, so three quarters of the way lands past pi and wraps
  const float across = interpolateAngle(3.0f, -3.0f, 0.75f);
  CHECK(across < 0.0f && across > -kPi && bits(across) == bits((angleDifference(-3.0f, 3.0f) * 0.75f + 3.0f) - kTwoPi));
  CHECK(bits(interpolateAngle(-3.0f, 3.0f, 0.75f)) == bits((angleDifference(3.0f, -3.0f) * 0.75f + -3.0f) + kTwoPi));
}

void testToIntegers() {
  const auto cut = toIntegers({1.9f, -1.9f, 0.0f, 3.0e9f});
  CHECK(cut[0] == 1 && cut[1] == -1 && cut[2] == 0 && cut[3] == INT32_MAX);  // towards zero, held at the ends of the range
  const auto ends = toIntegers({-3.0e9f, 2147483520.0f, -2147483648.0f, 0.5f});
  CHECK(ends[0] == INT32_MIN && ends[1] == 2147483520 && ends[2] == INT32_MIN && ends[3] == 0);
  CHECK(toIntegers({std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 0.0f})[0] == INT32_MAX);  // a NaN saturates by its sign bit, as truncateToInt32 does
  const Vec4 back = fromIntegers(cut[0], cut[1], cut[2], 7);
  CHECK(back.x == 1.0f && back.y == -1.0f && back.w == 7.0f);
}

void testFramesOfAngles() {
  const Vec4 angles{0.3f, -0.4f, 0.2f, 0.0f};
  const Mat4 to = frameOfAngles(angles), from = inverseFrameOfAngles(angles);
  // a direction through one frame and back through the other returns (the game's sine is a polynomial: close, not exact)
  const Vec4 there = transform(from, transform(to, {1.0f, 2.0f, 3.0f, 0.0f}));
  CHECK(std::fabs(there.x - 1.0f) < 2e-3f && std::fabs(there.y - 2.0f) < 2e-3f && std::fabs(there.z - 3.0f) < 2e-3f);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runVec4Unit() {
  testToIntegers();
  testFramesOfAngles();
  testLaneOperations();
  testCrossProduct();
  testTransform();
  testTransformKeepsTheGamesOrder();
  testTranslatedAndIdentity();
  testNormalize();
  testAngleDifference();
  testInterpolateAngle();
  std::printf(g_failures ? "%d check(s) failed\n" : "vec4 and angle tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
