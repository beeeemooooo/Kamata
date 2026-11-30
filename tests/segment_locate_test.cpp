// The nearest-segment kernels in src/sim (segment_locate.h): hand-worked on a straight course whose segments are 10 long and whose end
// lines run across it from z = -5 to z = 5, so that a point is in segment i when i * 10 <= x <= i * 10 + 10. The comparison with the
// game's own code is the V0 test (tests/v1/v0_ports.cpp, cases in v0_cases/v0_case_vector.cpp) and the lockstep.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/segment_locate.h"

using namespace kamata::sim;

namespace {

SearchNode straightNode(std::int32_t index) {
  SearchNode node{};
  node.point = {10.0f * static_cast<float>(index), 0.0f, 0.0f, 0.0f};
  node.edgeFirst = {0, 0, -5};
  node.edgeSecond = {0, 0, 5};
  return node;
}

constexpr LocateConstants kConstants{1.0f, 0.0f};
constexpr float kLargest = 3.4028235e38f;

void testWalk() {
  // x = 15 is in segment 1: from segment 0 it is one move on; from segment 2 (the ring of 3 closes on node 0) the walk goes on to
  // node 0 and then two back to node 1
  CHECK(walkToSegment(15.0f, 0.0f, 0, 30, 3, kConstants, straightNode) == 1);
  CHECK(walkToSegment(15.0f, 0.0f, 2, 30, 3, kConstants, straightNode) == 1);
  CHECK(walkToSegment(5.0f, 0.0f, 0, 30, 3, kConstants, straightNode) == 0);  // already in the first one
  CHECK(walkToSegment(10.0f, 0.0f, 0, 30, 3, kConstants, straightNode) == 0);  // on the end line: the threshold is reached
  // the give-up compares the moves with the limit: with none allowed the first miss ends it, with one the second node is looked at
  CHECK(walkToSegment(15.0f, 0.0f, 0, 0, 3, kConstants, straightNode) == 0);
  CHECK(walkToSegment(15.0f, 0.0f, 0, 1, 3, kConstants, straightNode) == 1);
  // a point in no segment: after the allowed moves the walk gives back where it started
  CHECK(walkToSegment(100.0f, 0.0f, 2, 4, 3, kConstants, straightNode) == 2);
  // a threshold above every cross product is never reached, and one below all of them is reached at once
  CHECK(walkToSegment(15.0f, 0.0f, 0, 30, 3, {1.0f, 1.0e9f}, straightNode) == 0);
  CHECK(walkToSegment(15.0f, 0.0f, 2, 30, 3, {1.0f, -1.0e9f}, straightNode) == 2);
}

void testLocate() {
  constexpr std::int32_t kNodes = 200;
  // the coarse samples are nodes 1, 4, 7, ... (every third from the second): 124 is nearest to x = 1234; the halving then finds 123
  // and the walk takes segment 123
  CHECK(locateSegment(1234.0f, 0.0f, kNodes, kLargest, kConstants, straightNode) == 123);
  CHECK(locateSegment(5.0f, 0.0f, kNodes, kLargest, kConstants, straightNode) == 0);
  // the last coarse sample is node 190; from the node beside it the walk (one on, two back, ...) reaches segment 198 in 13 moves
  CHECK(locateSegment(1985.0f, 1.0f, kNodes, kLargest, kConstants, straightNode) == 198);
  // a ring of 3 has a step of 0: every sample is node 0, and the walk does the rest
  CHECK(locateSegment(15.0f, 0.0f, 3, kLargest, kConstants, straightNode) == 1);
  // nothing beats a ceiling of 0: the best sample stays node 0, the halving ends at node 1, and the walk of 30 moves does not reach segment
  // 123, so it gives back node 1
  CHECK(locateSegment(1234.0f, 0.0f, kNodes, 0.0f, kConstants, straightNode) == 1);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runSegmentLocateUnit() {
  testWalk();
  testLocate();
  std::printf(g_failures ? "%d check(s) failed\n" : "segment locate tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
