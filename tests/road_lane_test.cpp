// The road lane kernels in src/sim (road_lane.h): the lane search, the lane's normal and its blend, the height of the plane, the quad in the
// world. Hand-worked on a road whose near node is at the origin and whose far node is ten along y, with six lane points at x = -5, -3, -1,
// 1, 3, 5 (all three high); the car's view matrix is a translation (the lanes are looked at in the x and y plane). The comparison with the
// game's own code is the V0 test (tests/v1/v0_ports.cpp, cases in v0_cases/v0_case_vector.cpp) and the lockstep. These run without the game.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/road_cell.h"
#include "sim/road_lane.h"

using namespace kamata::sim;
using kamata::core::Mat4;
using kamata::core::Vec4;

int g_failures = 0;

namespace {

bool close(float a, float b) { return std::fabs(a - b) < 1e-5f; }

// A node at `y` along the road; the lane point `flagged` (if it is below six) has the flags `flags`.
RoadNode road(float y, std::size_t flagged = kLanePoints, std::int32_t flags = 0) {
  RoadNode node{};
  node.point = {0.0f, y, 0.0f, 0.0f};
  const std::int32_t xs[kLanePoints] = {-5, -3, -1, 1, 3, 5};
  for (std::size_t k = 0; k < kLanePoints; ++k) node.lanePoints[k] = {{xs[k], 0, 3}, k == flagged ? flags : 0};
  return node;
}

Mat4 translation(float x) { return {{Vec4{1, 0, 0, 0}, Vec4{0, 1, 0, 0}, Vec4{0, 0, 1, 0}, Vec4{x, 0, 0, 1}}}; }

constexpr std::int32_t kMarkedKind7 = -32768 + 7;  // the edge flag and a surface kind of 7

void testFindLane() {
  const RoadNode nearNode = road(0.0f), farNode = road(10.0f);
  // the car in the middle: between the lane points at x = -1 and 1, which is lane 2
  const LaneSearch s = findLane(translation(0.0f), nearNode, farNode, 1.0f, 0.0f);
  CHECK(s.lane == 2);
  CHECK(s.start.x == -1.0f && s.end.x == 1.0f && s.farStart.y == 10.0f && s.start.w == 1.0f);
  CHECK(s.seenStart.x == -1.0f && s.seenFarEnd.x == 1.0f && s.seenFarEnd.y == 10.0f);
  CHECK(close(s.startSide.z, 10.0f) && close(s.endSide.z, 10.0f));
  // a car two to the right (the view moves the other way): the lane between x = 1 and 3
  CHECK(findLane(translation(-2.0f), nearNode, farNode, 1.0f, 0.0f).lane == 3);
  // a car left of the road: no lane is reached; with an edge flag on the lane's start point at either node the search ends at lane 0,
  // without it at the last lane
  const Mat4 left = translation(7.0f);
  CHECK(findLane(left, nearNode, farNode, 1.0f, 1.0e9f).lane == 4);
  CHECK(findLane(left, road(0.0f, 0, kMarkedKind7), farNode, 1.0f, 1.0e9f).lane == 0);
  CHECK(findLane(left, nearNode, road(10.0f, 0, kMarkedKind7), 1.0f, 1.0e9f).lane == 0);
  // a car right of its lane's end side line, with the flag on the end point (lane 2's end point is point 3): the third lane ends it
  CHECK(findLane(translation(-2.0f), road(0.0f, 3, kMarkedKind7), farNode, 1.0f, 1.0e9f).lane == 2);
  CHECK(findLane(translation(-2.0f), nearNode, farNode, 1.0f, 1.0e9f).lane == 4);
  // exhausted: the last lane's points were copied down, as the original does before it looks at the next lane
  const LaneSearch last = findLane(left, nearNode, farNode, 1.0f, 1.0e9f);
  CHECK(last.start.x == 5.0f && last.end.x == 5.0f && last.farStart.x == 5.0f);
}

void testRoadUnder() {
  RoadNode nearNode = road(0.0f), farNode = road(10.0f);
  nearNode.lanePoints[2].flags = 0x1235;
  int asked = 0;
  const auto room = [&asked](float across) {
    return [&asked, across]() {
      ++asked;
      return across;
    };
  };
  // the third lane asks how far across the road the car is; a positive answer blends with the triangle at the lane's end point: its
  // normal is (0, 0, 20), weighted by 0.25, against the quad's (0, 0, 40) by 0.75
  RoadUnder r = roadUnder(translation(0.0f), nearNode, farNode, 1.0f, 0.0f, room(0.25f));
  CHECK(asked == 1 && r.lane.lane == 2);
  CHECK(r.cornerNormal && close(r.cornerNormal->z, 5.0f) && close(r.laneNormal.z, 1.0f) && r.laneNormal.x == 0.0f);
  CHECK(r.surface == 5);
  // the plane through the lane's start (three high) with a vertical normal is three high
  CHECK(close(r.height, 3.0f));
  // the lane's quad in the world: its edges and the unit normal
  CHECK(r.world.firstEdge.x == -2.0f && r.world.firstEdge.y == 10.0f && r.world.secondEdge.x == 2.0f && close(r.world.normal.z, -1.0f));
  // a negative answer blends with the triangle at the start point, weighted by its size
  r = roadUnder(translation(0.0f), nearNode, farNode, 1.0f, 0.0f, room(-0.5f));
  CHECK(close(r.cornerNormal->z, 10.0f) && close(r.laneNormal.z, 1.0f));
  // another lane does not ask, does not blend, and keeps the quad's own normal (not normalised)
  asked = 0;
  r = roadUnder(translation(-2.0f), nearNode, farNode, 1.0f, 0.0f, room(0.0f));
  CHECK(asked == 0 && r.lane.lane == 3 && !r.cornerNormal && close(r.laneNormal.z, 40.0f) && r.surface == 0);
  // an edge-on plane has no height
  CHECK(planeHeight({1.0f, 0.0f, 0.0f, 0.0f}, r.lane.seenStart) == kNoHeight);
  CHECK(close(planeHeight({0.0f, 1.0f, 2.0f, 0.0f}, {1.0f, 2.0f, 3.0f, 0.0f}), (2.0f + 6.0f) / 2.0f));
}

void testBlendCorners() {
  // the two triangles differ on a road that is not flat: raise the far end of the lane's end side
  RoadNode nearNode = road(0.0f), farNode = road(10.0f);
  farNode.lanePoints[3].offset[2] = 8;  // the lane 2's far end point, five higher than the others
  const LaneSearch s = findLane(translation(0.0f), nearNode, farNode, 1.0f, 0.0f);
  CHECK(s.lane == 2);
  const Vec4 quad = {0.0f, 0.0f, 40.0f, 0.0f};
  const BlendedNormal start = blendLaneNormal(s, quad, -1.0f);  // all the triangle at the start point: flat, its normal is up
  const BlendedNormal end = blendLaneNormal(s, quad, 1.0f);     // all the triangle at the end point: it climbs, so its normal tilts
  CHECK(close(start.normal.x, 0.0f) && close(start.normal.z, 1.0f));
  CHECK(std::fabs(end.normal.x) > 0.1f || std::fabs(end.normal.y) > 0.1f);
}

Mat4 translationXY(float x, float y) { return {{Vec4{1, 0, 0, 0}, Vec4{0, 1, 0, 0}, Vec4{0, 0, 1, 0}, Vec4{x, y, 0, 1}}}; }

// A ring of four nodes ten apart along y (the last one's cell would run back to the first: no car is in it).
RoadNode ring(std::int32_t index) { return road(10.0f * static_cast<float>(index)); }

void testSearchCell() {
  // the car at y = 15, in the cell of node 1: tried from node 0 (the car is past its far node), then node 1 (one after)
  CellSearch s = searchCell(0, 4, translationXY(0.0f, -15.0f), 1.0f, 0.0f, ring);
  CHECK(s.found && s.candidate == 1 && s.tried == 1 && s.triedNext == 2);
  CHECK(s.corners.world[0].x == -5.0f && s.corners.world[1].x == 5.0f && s.corners.world[2].y == 20.0f && s.corners.world[3].w == 1.0f);
  CHECK(s.corners.seen[0].y == -5.0f && s.corners.seen[3].y == 5.0f);  // through the view
  // from node 3 (whose cell is the broken one): node 0, then two before it (node 2), then three after (node 1)
  s = searchCell(3, 4, translationXY(0.0f, -15.0f), 1.0f, 0.0f, ring);
  CHECK(s.found && s.candidate == 1);
  // a car far past the ring: seven nodes are tried, the candidate moves on once more after the last, and the last one tried is kept
  s = searchCell(0, 4, translationXY(0.0f, -100.0f), 1.0f, 0.0f, ring);
  CHECK(!s.found && s.tried == 1 && s.triedNext == 2 && s.candidate == 0);
  // the threshold: a car just short of the far node is in the cell only for a threshold of at most its side (50)
  CHECK(searchCell(0, 4, translationXY(0.0f, -5.0f), 1.0f, 50.0f, ring).found && !searchCell(0, 4, translationXY(0.0f, -5.0f), 1.0f, 51.0f, ring).found);
}

void testCellPlane() {
  const RoadNode nearNode = road(0.0f), farNode = road(10.0f);
  CellPlane p = cellPlane(translation(0.0f), nearNode, farNode, 1.0f);
  CHECK(p.lane.lane == 2 && close(p.height, 3.0f) && close(p.worldNormal.z, -1.0f) && p.worldNormal.w == 0.0f);
  // a car beside the road reaches no lane: the last is kept, and its quad's own points (not findLane's copies) give the normal
  p = cellPlane(translation(7.0f), nearNode, farNode, 1.0f);
  CHECK(p.lane.lane == 4 && close(p.worldNormal.z, -1.0f));
  // a near node nine high and a far one three high: the lane's normal is (0, 24, 40) and the plane through its start point is nine high at the origin
  RoadNode raised = road(0.0f);
  for (LanePointData& point : raised.lanePoints) point.offset[2] = 9;
  CHECK(close(cellPlane(translation(0.0f), raised, farNode, 1.0f).height, 9.0f));
}

}  // namespace

int main() {
  testSearchCell();
  testCellPlane();
  testFindLane();
  testRoadUnder();
  testBlendCorners();
  std::printf(g_failures ? "%d check(s) failed\n" : "road lane tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
