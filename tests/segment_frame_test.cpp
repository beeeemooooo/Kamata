// The segment frame kernels in src/sim (segment_frame.h): the ring step, the walk over the marked corners and the frame of the quad,
// forwards and backwards. Hand-worked values; the comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp, cases in
// v0_cases/v0_case_vector.cpp) and the lockstep. These run without the game.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/course.h"
#include "sim/segment_frame.h"

using namespace kamata::sim;
using kamata::core::Vec4;

namespace {

float arctangentTable(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }
bool sameVector(const Vec4& v, float x, float y, float z, float w) { return v.x == x && v.y == y && v.z == z && v.w == w; }

// A quad frame of the given points with the normal (0, 1, 0), as 0x20B270 would have made it (the edges are not used).
QuadFrame withNormal(const std::array<Vec4, 4>& points) {
  QuadFrame frame{};
  frame.points = points;
  frame.normal = {0.0f, 1.0f, 0.0f, 0.0f};
  return frame;
}

void testSegmentAfter() {
  CHECK(segmentAfter(3, 8) == 4 && segmentAfter(7, 8) == 0 && segmentAfter(0, 1) == 0);
  // the compare and subtract differs from the remainder only far past the ring: the original's form stays a lap behind
  CHECK(segmentAfter(8, 8) == 1 && nextNodeIndex(8, 8) == 1 && segmentAfter(15, 8) == 8 && nextNodeIndex(15, 8) == 0);
}

void testMarkedCorners() {
  constexpr std::uint16_t kM = kCornerMarked;
  // forwards: corners 0, 1, 2 in order, the last marked one wins; an end point with no mark keeps its index
  CornerIndices forward = markedCorners(true, {0, kM, kM}, {0, 0x7FFF, 0}, {5, 6});
  CHECK(forward.first == 2 && forward.second == 6);
  forward = markedCorners(true, {kM, 0, 0}, {0, kM, 0}, {5, 6});
  CHECK(forward.first == 0 && forward.second == 1);
  // backwards: corners 5, 4, 3 in that order, so the lowest marked one wins, and one is taken off both at the end
  CornerIndices backward = markedCorners(false, {kM, 0, kM}, {0, 0, 0}, {4, 6});
  CHECK(backward.first == 2 && backward.second == 5);  // marked 5 then 3, so 3 less 1; the second kept 6 less 1
  backward = markedCorners(false, {0, kM, 0}, {kM, kM, kM}, {4, 6});
  CHECK(backward.first == 3 && backward.second == 2);  // 4 less 1; marked 5, 4, 3: the last is 3, less 1
}

void testSegmentFrame() {
  const Vec4 position{1.0f, 2.0f, 3.0f, 0.0f};
  // forwards: the second and fourth points move up by ten along the normal (0, 1, 0)
  const std::array<Vec4, 4> quad = {Vec4{0, 0, 0, 0}, Vec4{7, 7, 7, 7}, Vec4{4, 0, 0, 0}, Vec4{9, 9, 9, 9}};
  SegmentFrame f = segmentFrame(true, withNormal(quad), position, arctangentTable);
  CHECK(sameVector(f.widening, 0, 10, 0, 0));
  CHECK(sameVector(f.points[1], 0, 10, 0, 0) && sameVector(f.points[3], 4, 10, 0, 0));
  CHECK(sameVector(f.points[0], 0, 0, 0, 1) && sameVector(f.points[2], 4, 0, 0, 0));  // the first point gets w 1
  CHECK(sameVector(f.firstEdge, 4, -10, 0, 0) && sameVector(f.secondEdge, 4, 10, 0, 0));
  CHECK(near(f.normal.x, 0) && near(f.normal.y, 0) && near(f.normal.z, 1) && near(f.normal.w, 1));  // w is the horizontal length
  CHECK(near(f.anchor.x, -1) && near(f.anchor.y, -2) && near(f.anchor.z, -3) && near(f.anchor.w, 1));  // looking along z: the translation
  // backwards: the first and third points move, from the second and fourth
  const std::array<Vec4, 4> back = {Vec4{9, 9, 9, 9}, Vec4{0, 0, 0, 0}, Vec4{7, 7, 7, 7}, Vec4{4, 0, 0, 0}};
  f = segmentFrame(false, withNormal(back), position, arctangentTable);
  CHECK(sameVector(f.points[2], 4, 10, 0, 0) && sameVector(f.points[0], 0, 10, 0, 1));
  CHECK(sameVector(f.firstEdge, 4, 10, 0, 0) && sameVector(f.secondEdge, 4, -10, 0, 0));
  CHECK(near(f.normal.x, 0) && near(f.normal.y, 0) && near(f.normal.z, -1) && near(f.normal.w, 1));
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runSegmentFrameUnit() {
  testSegmentAfter();
  testMarkedCorners();
  testSegmentFrame();
  std::printf(g_failures ? "%d check(s) failed\n" : "segment frame tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
