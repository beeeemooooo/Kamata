// `sim::placeOnSegment` (segment.h, 0x20DFE8): the fraction along and the distance across over the width of a place, not held to the segment, and the refusals. Hand-worked values; no game needed.
#include <cmath>
#include <cstdio>

#include "check.h"
#include "sim/segment.h"

using namespace kamata::sim;
using kamata::core::Vec4;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

void testPlace() {
  const Vec4 start{10.0f, 0.0f, 20.0f, 0.0f};
  // angle 0: the place less the start; x over 600 * 0.01 = 6; z over the right width 2.5 when z is 0 or more, over the left width 4 otherwise
  auto p = placeOnSegment(start, 0.0f, 600, 4.0f, 2.5f, {13.0f, 0.0f, 25.0f, 0.0f});
  CHECK(p && near(p->along, 0.5f) && near(p->across, 2.0f));
  p = placeOnSegment(start, 0.0f, 600, 4.0f, 2.5f, {13.0f, 0.0f, 18.0f, 0.0f});
  CHECK(p && near(p->along, 0.5f) && near(p->across, -0.5f));
  // not held to [0, 1]: behind the start it is negative, past the end above 1
  p = placeOnSegment(start, 0.0f, 600, 4.0f, 2.5f, {7.0f, 0.0f, 20.0f, 0.0f});
  CHECK(p && near(p->along, -0.5f) && near(p->across, 0.0f));
  p = placeOnSegment(start, 0.0f, 600, 4.0f, 2.5f, {22.0f, 0.0f, 20.0f, 0.0f});
  CHECK(p && near(p->along, 2.0f));
}

void testRefusals() {
  const Vec4 start{}, point{1.0f, 0.0f, 1.0f, 0.0f};
  CHECK(!placeOnSegment(start, 0.0f, 0, 4.0f, 2.5f, point));
  CHECK(!placeOnSegment(start, 0.0f, 600, 0.0f, 2.5f, point));
  CHECK(!placeOnSegment(start, 0.0f, 600, 4.0f, 0.0f, point));
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runSegmentPlaceUnit() {
  testPlace();
  testRefusals();
  std::printf(g_failures ? "%d check(s) failed\n" : "segment place tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
