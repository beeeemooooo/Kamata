// The autopilot kernels of src/sim: the steering byte of 0x211388, the decisions of 0x211778 and the aim at a node of 0x211060
// (sim/course_aim.h aimAtNode, which shares its end with aimAhead), and the autopilot built on it. Hand-worked values and the branches; the comparison with the game's
// own code is the V0 test and the lockstep.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

#include "check.h"
#include "sim/autopilot_steer.h"
#include "sim/course_aim.h"
#include "sim/player_step.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

float arctangentTable(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

bool near(float a, float b, float tolerance = 1e-5f) { return std::fabs(a - b) <= tolerance; }

std::int8_t byteFor(float angle, std::int8_t current) { return autopilotSteeringByte(angle, current); }

void testSteeringByte() {
  // the angle is held to a quarter turn either way, a NaN is left as it is
  CHECK(limitedAutopilotAngle(0.3f) == 0.25f && limitedAutopilotAngle(-0.3f) == -0.25f && limitedAutopilotAngle(0.2f) == 0.2f);
  CHECK(std::isnan(limitedAutopilotAngle(std::numeric_limits<float>::quiet_NaN())));
  // a positive angle steers to the negative side: 0.1 * -127 * 4 = -50.8, truncated
  CHECK(byteFor(0.1f, 0) == -50 && byteFor(0.1f, -5) == -50);
  CHECK(byteFor(0.1f, 5) == 0);  // the byte is on the other side: set to zero first
  CHECK(byteFor(1.0f, 0) == -127);  // held to a quarter: 0.25 * 127 * 4
  // a negative or zero angle steers to the positive side
  CHECK(byteFor(-0.1f, 3) == 50 && byteFor(-0.1f, 0) == 50 && byteFor(-1.0f, 0) == 127);
  CHECK(byteFor(-0.1f, -3) == 0);
  CHECK(byteFor(0.0f, 7) == 0 && byteFor(0.0f, -1) == 0);
  CHECK(byteFor(std::numeric_limits<float>::quiet_NaN(), 4) == 0);
  CHECK(clearAutopilotPadFlags(0xFFFF) == 0xC7FF && clearAutopilotPadFlags(0x1234) == (0x1234 & 0xC7FF));
}

void testPlayerStep() {
  CHECK(!autopilotSteers(4) && autopilotSteers(5) && autopilotSteers(9));
  CHECK(clearsPadWord(0) && clearsPadWord(-1) && !clearsPadWord(1));
  CHECK(runsPadFeedback(false, 9) && runsPadFeedback(true, 3) && !runsPadFeedback(true, 4) && runsPadFeedback(false, 4));
  CHECK(withClutchTorque(1.5f, 0.25f) == 1.75f);
}

void testAutopilotSteering() {
  // the node 18 ahead is looked at with the sideways value scaled; the angle taken from the car's gives the byte
  NodeAimInputs in{};
  in.span.fromPoint = {0.0f, 0.0f, 0.0f, 0.0f};
  in.span.toPoint = {10.0f, 0.0f, 0.0f, 0.0f};
  in.span.fraction = 0.5f;
  in.width = 8.0f;
  in.car.matrix = kamata::core::identity();
  kamata::core::Vec4 probed{};
  const auto ground = [&probed](const kamata::core::Vec4& point) {
    probed = point;
    return 0.0f;
  };
  CHECK(kAutopilotLookAhead == 18);
  // scaled by a quarter the width is 2: the point is (5, 0, 2), seen at atan2(2, 5) = 0.38, which with the car's angle 0.3 is 0.08
  const std::int8_t s = autopilotSteering(in, 0.25f, 0.3f, 0, arctangentTable, ground);
  CHECK(near(probed.z, 2.0f) && s == autopilotSteeringByte(static_cast<float>(std::atan2(2.0f, 5.0f)) - 0.3f, 0));
  CHECK(s < 0 && s > -50);
}

void testAimAtNode() {
  NodeAimInputs in{};
  in.span.fromPoint = {0.0f, 0.0f, 0.0f, 0.0f};
  in.span.toPoint = {10.0f, 0.0f, 0.0f, 0.0f};
  in.span.fraction = 0.5f;
  in.width = 2.0f;
  in.car.matrix = kamata::core::identity();
  kamata::core::Vec4 probed{};
  const auto ground = [&probed](const kamata::core::Vec4& point) {
    probed = point;
    return 3.0f;
  };
  // the point is 5 along x, moved by the width along the cosine of angle 0 in z; the ground gives its height, and the probe has y zero
  AimAhead a = aimAtNode(in, arctangentTable, ground);
  CHECK(near(probed.x, 5.0f) && near(probed.y, 0.0f) && near(probed.z, 2.0f));
  CHECK(near(a.angle, std::atan2(2.0f, 5.0f), 5e-3f));
  // the ground's height reaches the angle through a matrix that turns y into z: seen z = 3 + 2
  kamata::core::Mat4 tilted = kamata::core::identity();
  tilted.row[1] = {0.0f, 0.0f, 1.0f, 0.0f};
  in.car.matrix = tilted;
  a = aimAtNode(in, arctangentTable, ground);
  CHECK(near(a.angle, std::atan2(5.0f, 5.0f), 5e-3f));
  in.car.matrix = kamata::core::identity();
  // a car away from the point sees it relative to its position
  in.car.position = {1.0f, 1.0f, 1.0f, 0.0f};
  a = aimAtNode(in, arctangentTable, ground);
  CHECK(near(a.angle, std::atan2(1.0f, 4.0f), 5e-3f));
  // a course angle beyond 201 radians is reduced by the long reduction like any other
  in.span.fromAngle = in.span.toAngle = 1000.0f;
  a = aimAtNode(in, arctangentTable, ground);
  CHECK(std::isfinite(a.angle));
}

}  // namespace

int main() {
  testSteeringByte();
  testPlayerStep();
  testAimAtNode();
  testAutopilotSteering();
  std::printf(g_failures ? "%d check(s) failed\n" : "autopilot kernel tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
