// The kernels of src/sim (spring_damper, force_limit, bucket_table, input_ramp): hand-worked values and the branches. The comparison with the game's own code is the V0
// test (tests/v1/v0_ports.cpp) and the lockstep; these run without the game.
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/vec4.h"
#include "sim/brake_force.h"
#include "sim/bucket_table.h"
#include "sim/force_limit.h"
#include "sim/input_ramp.h"
#include "sim/spring_damper.h"
#include "sim/course.h"
#include "sim/wheel_travel.h"

using namespace kamata::sim;

static std::uint32_t bits(float f) { return std::bit_cast<std::uint32_t>(f); }

namespace {

void testSpringDamper() {
  // spring = -(2 * (3 - 1)) = -4; rising damper 0.5 * 10 = 5; total 1
  SpringDamperForces f = springDamper(3.0f, 1.0f, 2.0f, 10.0f, 0.5f, 0.25f, 0);
  CHECK(f.spring == -4.0f && f.damper == 5.0f && f.total == 1.0f);
  // a falling rate takes the other coefficient; a zero rate counts as falling (0 < 0 is false)
  f = springDamper(3.0f, 1.0f, 2.0f, -10.0f, 0.5f, 0.25f, 0);
  CHECK(f.damper == -2.5f && f.total == -6.5f);
  f = springDamper(3.0f, 1.0f, 2.0f, 0.0f, 0.5f, 0.25f, 7);
  CHECK(f.damper == 0.0f && f.total == -4.0f && f.publishTotal);  // any non-zero flag publishes
  CHECK(!springDamper(0, 0, 0, 0, 0, 0, 0).publishTotal);
}

void testLimitedForceRatio() {
  // demand = ((-(-6) * 2) * 3) / 12 = 3; limit = ((2 * 0.5) * 1) * 4 = 4: 3 / 4
  CHECK(limitedForceRatio(-6.0f, 2.0f, 3.0f, 12.0f, 1.0f, 4.0f) == 0.75f);
  // over the limit: clipped to it, ratio 1; and with a negative demand, -1
  CHECK(limitedForceRatio(-6.0f, 2.0f, 3.0f, 12.0f, 1.0f, 1.0f) == 1.0f);
  CHECK(limitedForceRatio(6.0f, 2.0f, 3.0f, 12.0f, 1.0f, 1.0f) == -1.0f);
}

std::array<float, 21> ramp() {
  std::array<float, 21> t{};
  for (std::size_t i = 0; i < t.size(); ++i) t[i] = static_cast<float>(i) * 10.0f;  // 0, 10, 20, ...
  return t;
}

void testInterpolateBuckets() {
  const auto table = ramp();
  // x <= 500: bucket 0, upper 500, below 0: at = 0, result = 0 + ((0 - 0) * ...) / 500 = 0
  CHECK(interpolateBuckets500(100.0f, table, 0.0f) == 0.0f);
  // x = 700: bucket 1 (upper 1000), below = 0, at = table[1] = 10: 10 + ((0 - 10) * (1000 - 0)) / 500 = -10
  CHECK(interpolateBuckets500(700.0f, table, 0.0f) == -10.0f);
  // x = 1200: bucket 2 (upper 1500), below = table[1] = 10, at = table[2] = 20: 20 + ((10 - 20) * (1500 - 0)) / 500 = -10
  CHECK(interpolateBuckets500(1200.0f, table, 0.0f) == -10.0f);
  CHECK(interpolateBuckets500(1200.0f, table, 500.0f) == 0.0f);          // offset moves the evaluation point
  // beyond 20 buckets: bucket 20, upper 10000 (the last upper bound computed), at = table[20] = 200
  CHECK(interpolateBuckets500(1e9f, table, 0.0f) == 200.0f + ((190.0f - 200.0f) * 10000.0f) / 500.0f);
}

void testInputRamp() {
  InputRampResult r = updateInputRamp({0.5f, 0}, 0x0700, 0, 1.0f, 4.0f, 8.0f);  // pressed at level 7: target 1
  CHECK(r.target == 1.0f && r.state.ramp == 0.75f && r.state.output == 0.75f * 0.75f);
  r = updateInputRamp({0.9f, 0}, 0x0700, 0, 1.0f, 2.0f, 8.0f);  // held at the target
  CHECK(r.state.ramp == 1.0f && r.state.output == 1.0f);
  r = updateInputRamp({0.0f, 0}, 0x0100, 0, 100.0f, 1.0f, 1.0f);  // level 1: the target 1 / 7 caps the ramp
  CHECK(r.target == 1.0f / 7.0f && r.state.ramp == r.target);
  r = updateInputRamp({0.0f, 0.5f}, 0x0700, 1, 1.0f, 2.0f, 8.0f);  // mode 1 pressed: the output is forced to zero
  CHECK(r.state.ramp == 0.5f && r.state.output == 0.0f);
  r = updateInputRamp({0.4f, 0.5f}, 0x0000, 2, 1.0f, 2.0f, 4.0f);  // released in mode 2: the output rises, the ramp stays
  CHECK(r.state.ramp == 0.4f && r.state.output == 0.75f * 0.75f && r.target == 0.0f);
  r = updateInputRamp({0.4f, 0.9f}, 0x0000, 2, 1.0f, 2.0f, 4.0f);  // at most 1
  CHECK(r.state.output == 1.0f);
  r = updateInputRamp({0.4f, 0.9f}, 0x0000, 0, 1.0f, 2.0f, 4.0f);  // released in another mode: both clear
  CHECK(r.state.ramp == 0.0f && r.state.output == 0.0f);
}

void testBrakeForce() {
  const BrakeForceConstants p{4.0f, 0.1f, 0.5f};  // rise divisor, threshold, scale
  const float dt = 1.0f;
  BrakeForceInputs in{0x3800, true, -0.5f, 8.0f, 0.0f};   // level 7: target 1; |signal| 0.5
  BrakeForceResult r = updateBrakeForce({0.5f, 10.0f}, dt, p, in);
  CHECK(r.target == 1.0f && r.state.ramp == 0.75f && r.active);
  CHECK(r.force == ((8.0f * 0.5f) * 0.5f) * 0.75f && r.state.total == 10.0f + r.force);
  in.reverse = 1.0f;                                       // above zero: the force changes sign
  CHECK(updateBrakeForce({0.5f, 10.0f}, dt, p, in).force == -r.force);
  in.signal = 3.0f;                                        // limited to 1
  CHECK(updateBrakeForce({0.5f, 10.0f}, dt, p, in).force == -(((8.0f * 0.5f) * 1.0f) * 0.75f));
  in.signal = 0.05f;                                       // below the threshold: 0, with the sign the product gives
  CHECK(bits(updateBrakeForce({0.5f, 10.0f}, dt, p, in).force) == bits(-0.0f));
  in.pad = 0x0000;                                         // released: the ramp clears
  CHECK(updateBrakeForce({0.5f, 10.0f}, dt, p, in).state.ramp == 0.0f);
  in.active = false;                                       // no flag: no force, the total unchanged
  r = updateBrakeForce({0.5f, 10.0f}, dt, p, in);
  CHECK(!r.active && r.state.total == 10.0f);
}
void testNextNode() {
  CHECK(nextNodeIndex(0, 5) == 1 && nextNodeIndex(4, 5) == 0 && nextNodeIndex(0, 1) == 0);
}

kamata::core::Mat4 identityMatrix() { return kamata::core::identity(); }

WheelTravelInputs wheelInputs() {
  WheelTravelInputs in{};
  in.springForce = 10.0f; in.leverRatio = 2.0f; in.travelMax = 1.0f; in.travelLimit = 0.9f; in.raiseValue = 0.0f; in.dt = 0.5f;
  in.mount = {1, 2, 3, 4};
  in.carMatrix = identityMatrix();
  return in;
}

void testWheelTravel() {
  // force = -(10 * 2) = -20; velocity = 0 + -20 * 0.5 = -10; travel = 0.5 + -10 * 0.5 = -4.5: clamped to the floor, 0
  WheelTravelResult r = updateWheelTravel({0.5f, 0.0f, 0.0f}, wheelInputs());
  CHECK(r.force == -20.0f && r.state.travel == 0.0f && r.state.velocity == -10.0f && !r.atLimit && !r.floorHitAtLimit);
  // (the first clamp leaves the velocity alone; the second one clears it only when the travel is still below 0 after the limit)
  WheelTravelInputs in = wheelInputs();
  in.springForce = -10.0f;  // force +20: velocity 10, travel 0.5 + 5 = 5.5: clamped to the maximum 1, then above the limit 0.9
  r = updateWheelTravel({0.5f, 0.0f, 0.0f}, in);
  CHECK(r.state.travel == 0.9f && r.atLimit && r.state.velocity == 0.0f && !r.floorHitAtLimit);
  // the previous travel is raised to the new one when it rose and the raise value is not negative; and not otherwise
  CHECK(r.previousTravel == 0.9f);
  in.raiseValue = -1.0f;
  CHECK(updateWheelTravel({0.5f, 0.0f, 0.0f}, in).previousTravel == 0.5f);
  // a negative limit: the travel (clamped to 0) is above it, so it is held at the limit, then the floor clamp counts a floor hit
  in = wheelInputs();
  in.travelLimit = -1.0f;
  r = updateWheelTravel({0.5f, 0.0f, 0.0f}, in);
  CHECK(r.atLimit && r.state.travel == 0.0f && r.state.velocity == 0.0f && r.floorHitAtLimit);
  // a negative maximum below the travel after the floor clamp, with a limit below that: the limit holds it, then the floor
  // clamp wins and the floor hit is counted
  in = wheelInputs();
  in.travelMax = -2.0f;
  in.travelLimit = -5.0f;
  r = updateWheelTravel({0.5f, 0.0f, 0.0f}, in);
  CHECK(r.state.travel == 0.0f && r.atLimit && r.floorHitAtLimit);
  // the anchor has the travel added to its y and w = 1; with the identity matrix the world points are the points
  in = wheelInputs();
  in.springForce = 0.0f;
  r = updateWheelTravel({0.25f, 0.0f, 0.0f}, in);
  CHECK(r.anchor.y == 2.0f + r.state.travel && r.anchor.w == 1.0f && r.anchorWorld.y == r.anchor.y);
  CHECK(r.mountWorld.x == 1.0f && r.mountWorld.w == 4.0f);
}
}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runKernelsUnit() {
  testSpringDamper();
  testLimitedForceRatio();
  testInterpolateBuckets();
  testInputRamp();
  testBrakeForce();
  testNextNode();
  testWheelTravel();
  std::printf(g_failures ? "%d check(s) failed\n" : "kernel tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
