// The footprint overlap kernel in src/sim (quad_overlap.h), on axis-aligned squares and bars in the plane (x and z) moved by translations:
// which of the four answers each arrangement gives. The comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp, cases in
// v0_cases/v0_case_vector.cpp) and the lockstep. These run without the game.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/quad_overlap.h"

using namespace kamata::sim;
using kamata::core::Mat4;
using kamata::core::Vec4;

int g_failures = 0;

namespace {

// The four points of a rectangle of half sizes (x, z) in the order and the winding the test expects (the first pair along x at the high z,
// the second pair at the low z: with the other winding every cross product has the other sign and no point is ever inside).
Footprint rectangle(float halfX, float halfZ) {
  return {Vec4{-halfX, 0, halfZ, 1}, Vec4{halfX, 0, halfZ, 1}, Vec4{-halfX, 0, -halfZ, 1}, Vec4{halfX, 0, -halfZ, 1}};
}

Mat4 translation(float x, float z) {
  return {{Vec4{1, 0, 0, 0}, Vec4{0, 1, 0, 0}, Vec4{0, 0, 1, 0}, Vec4{x, 0, z, 1}}};
}

constexpr OverlapThresholds kThresholds{0.0001f, 0.0001f, -0.0f};

Overlap kindOf(const Footprint& a, float ax, const Footprint& b, float bx) {
  return quadOverlap(translation(ax, 0.0f), a, translation(bx, 0.0f), b, kThresholds);
}

void testKinds() {
  const Footprint big = rectangle(2.0f, 2.0f);
  const Footprint small = rectangle(1.0f, 1.0f);
  // a small square poking into the side of a big one: its corners are inside the big one, the big one's are not inside it
  CHECK(kindOf(big, 0.0f, small, 2.5f) == Overlap::CornerOfSecond);
  CHECK(kindOf(small, 2.5f, big, 0.0f) == Overlap::CornerOfFirst);
  // far apart
  CHECK(kindOf(big, 0.0f, small, 10.0f) == Overlap::None);
  // the thresholds belong to the car whose point is tested: with no point of the second ever inside, the small square is only found by
  // its edges crossing the big one's
  CHECK(quadOverlap(translation(0.0f, 0.0f), big, translation(2.5f, 0.0f), small, {0.0001f, 1.0e9f, -0.0f}) == Overlap::EdgesCross);
  CHECK(quadOverlap(translation(0.0f, 0.0f), big, translation(2.5f, 0.0f), small, {1.0e9f, 0.0001f, -0.0f}) == Overlap::CornerOfSecond);
  // a bar that has a point of the other square in line with it but does not reach it: both ends of an edge on one side is not a crossing
  CHECK(kindOf(rectangle(3.0f, 0.5f), 0.0f, rectangle(1.0f, 1.0f), 10.0f) == Overlap::None);
  // a wide bar and a tall bar cross with no corner of either inside the other
  CHECK(kindOf(rectangle(3.0f, 0.5f), 0.0f, rectangle(0.5f, 3.0f), 0.0f) == Overlap::EdgesCross);
}


}  // namespace

int main() {
  testKinds();
  std::printf(g_failures ? "%d check(s) failed\n" : "quad overlap tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
