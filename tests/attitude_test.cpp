// The attitude, snapshot and node-flag kernels of src/sim: hand-worked values. They protect the signs and axes of the compositions (the
// tolerances are those of the game's polynomial sine), not the arithmetic: that is the V0 test (tests/v1/v0_ports.cpp, bit for bit) and
// the lockstep; these run without the game.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/attitude.h"
#include "sim/car_snapshot.h"
#include "sim/course.h"
#include "sim/orientation_step.h"

using namespace kamata;
using namespace kamata::sim;

int g_failures = 0;

namespace {

float arctangentTable(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

bool near(float a, float b, float tolerance = 2e-3f) { return std::fabs(a - b) <= tolerance; }

void testLookAt() {
  const LookAt straight = lookAtMatrix({0.0f, 0.0f, 1.0f, 0.0f}, {1.0f, 2.0f, 3.0f, 0.0f}, arctangentTable);
  CHECK(straight.horizontal == 1.0f);
  // looking along z: no turn; the matrix is the translation by minus the position (and w set to 1)
  CHECK(near(straight.matrix.row[0].x, 1.0f) && near(straight.matrix.row[1].y, 1.0f) && near(straight.matrix.row[2].z, 1.0f));
  CHECK(near(straight.matrix.row[3].x, -1.0f) && near(straight.matrix.row[3].y, -2.0f) && near(straight.matrix.row[3].z, -3.0f));
  // looking along x: the horizontal length is 1 and the matrix turns a quarter
  // looking up at 45 degrees: the pitch turns the rows, and its sign decides which of the two off-diagonal entries is negative
  const LookAt up = lookAtMatrix({0.0f, 1.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, arctangentTable);
  CHECK(near(up.matrix.row[1].y, 0.70710678f) && near(up.matrix.row[1].z, 0.70710678f, 5e-3f) && near(up.matrix.row[2].y, -0.70710678f, 5e-3f));
  const LookAt sideways = lookAtMatrix({1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, arctangentTable);
  CHECK(sideways.horizontal == 1.0f && near(sideways.matrix.row[0].z, 1.0f, 5e-3f));
}

void testAim() {
  const AimAngles a = aimAngles({0.0f, 0.0f, 2.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 0.0f}, arctangentTable);
  CHECK(near(a.first.z, 1.0f) && near(a.second.x, 1.0f) && a.first.w == 0.0f);
  CHECK(near(a.pitch, 0.0f) && near(a.yaw, 0.0f));  // aimed along z: no pitch, no yaw
  // the second direction (along x) seen from there is still along x: a quarter turn of roll, with the sign of the original (negated atan2)
  CHECK(near(a.roll, -1.5707964f, 5e-3f));
  // aimed upwards: a quarter of pitch and a unit direction
  const AimAngles up = aimAngles({0.0f, 1.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, arctangentTable);
  CHECK(near(up.first.y, 0.70710678f) && near(up.pitch, 0.7853982f, 5e-3f));
}

void testCarAttitude() {
  CarAttitudeInputs in{};
  for (std::size_t i = 0; i < 4; ++i) in.wheelPoints[i] = {0.0f, -1.0f, 1.0f, 0.0f};
  in.frame = core::identity();
  in.firstAxis = {1.0f, 0.0f, 0.0f, 0.0f};
  in.secondAxis = {0.0f, 0.0f, 1.0f, 0.0f};
  const CarAttitude a = carAttitude(in, arctangentTable);
  // four equal points: the sum normalises to their direction, a diagonal in y and z, and the frame leaves it
  CHECK(near(a.up.y, -0.70710678f) && near(a.up.z, 0.70710678f));
  CHECK(near(a.pitch, -0.7853982f, 5e-3f) && std::fabs(a.angleAboutZ) < 2e-3f);
  // the first matrix undoes the pitch: the z axis goes to the diagonal, the x axis stays
  CHECK(near(a.turnedFirst.x, 1.0f, 5e-3f) && near(a.turnedSecond.y, -0.70710678f, 5e-3f) && near(a.turnedSecond.z, 0.70710678f, 5e-3f));
  // the two matrices are inverses of each other (to the polynomial's accuracy)
  const core::Vec4 v = {0.3f, 0.5f, 0.8f, 0.0f};
  const core::Vec4 back = core::transform(a.toCar, core::transform(a.fromCar, v));
  CHECK(near(back.x, v.x, 5e-3f) && near(back.y, v.y, 5e-3f) && near(back.z, v.z, 5e-3f));
}

void testSnapshot() {
  CarSnapshotInputs in{};
  in.level = 0.75f;
  in.levelThreshold = 0.5f;
  in.scalar = 70000.5f;
  in.first = {1.0f, 2.0f, 3.0f, 4.0f};
  in.speed = 12.0f;
  in.node = 7;
  in.other = 9;
  CarSnapshot s = makeCarSnapshot(in);
  CHECK(s.aboveThreshold && s.level == 0.75f && s.scalar == static_cast<std::uint16_t>(70000) && s.first.w == 4.0f && s.speed == 12.0f);
  CHECK(s.node == 7 && s.other == 9);
  in.level = 0.5f;  // not over: equal is not over
  in.scalar = -5.0f;
  s = makeCarSnapshot(in);
  CHECK(!s.aboveThreshold && s.scalar == 0);
}

void testFlaggedNode() {
  std::uint32_t flags[10] = {};
  flags[3] = 1u << 12;
  flags[8] = 1u << 13;
  const auto at = [&](std::int32_t node) { return flags[node]; };
  CHECK(firstFlaggedNode(5, 2, 10, 12, at) == 3);                        // from 2 forwards to 5: node 3
  CHECK(firstFlaggedNode(2, 5, 10, 12, at) == 3);                        // the nodes are put in order first
  CHECK(firstFlaggedNode(9, 2, 10, 12, at) == -1);                       // 9 is more than half the ring ahead of 2: swapped, 9 round to 2 holds none
  CHECK(firstFlaggedNode(3, 3, 10, 12, at) == 3 && firstFlaggedNode(4, 4, 10, 12, at) == -1);
  CHECK(firstFlaggedNode(9, 7, 10, 13, at) == 8);                        // bit 13 is another flag
  CHECK(firstFlaggedNode(1, 8, 10, 12, at) == -1);                       // 8, 9, 0, 1: none flagged with bit 12
  CHECK(firstFlaggedNode(3, 8, 10, 12, at) == 3);                        // a distance of exactly half is not swapped: 8, 9, 0, 1, 2, 3
}

void testOrientationStep() {
  const core::Vec4 none{0.0f, 0.0f, 0.0f, 0.0f};
  OrientationInputs in{.angles = {0.1f, -0.2f, 0.3f, 1.0f}, .change = none, .limitFirst = 0.5f, .limitSecond = 0.5f};
  core::Vec4 angles = orientationStep(in, arctangentTable);
  // a change below the limits leaves the angles alone (the sign of a zero change does not matter: vabs clears it)
  CHECK(angles.x == 0.1f && angles.y == -0.2f && angles.z == 0.3f && angles.w == 1.0f);
  in.change = {-0.0f, -0.0f, -0.0f, 0.0f};
  angles = orientationStep(in, arctangentTable);
  CHECK(angles.x == 0.1f && angles.y == -0.2f && angles.z == 0.3f && angles.w == 1.0f);
  // a change in x at the first limit aims the turned direction: from level angles, a change of 0.5 about x raises the pitch by 0.5
  in.angles = {0.0f, 0.0f, 0.0f, 1.0f};
  in.change = {0.5f, 0.0f, 0.0f, 0.0f};
  angles = orientationStep(in, arctangentTable);
  CHECK(near(angles.x, 0.5f, 5e-3f) && near(angles.y, 0.0f) && angles.w == 1.0f);
  // a change in z at the second limit is added to the third angle; a change in y turns the aim about y
  in.change = {0.0f, 0.0f, 0.75f, 0.0f};
  CHECK(near(orientationStep(in, arctangentTable).z, 0.75f));
  in.change = {0.0f, 0.5f, 0.0f, 0.0f};
  angles = orientationStep(in, arctangentTable);
  CHECK(near(std::fabs(angles.y), 0.5f, 5e-3f));
}

}  // namespace

int main() {
  testOrientationStep();
  testLookAt();
  testAim();
  testCarAttitude();
  testSnapshot();
  testFlaggedNode();
  std::printf(g_failures ? "%d check(s) failed\n" : "attitude tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
