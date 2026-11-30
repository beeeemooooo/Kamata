// The kernels of the forces on a car's body (src/sim: slipstream.h, car_resistance.h, landing_state.h, body_torque.h): hand-worked values
// and the branches. The comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp, the case of 0x202708) and the lockstep;
// these run without the game.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/body_forces.h"
#include "sim/body_torque.h"
#include "sim/car_resistance.h"
#include "sim/landing_state.h"
#include "sim/slipstream.h"

using namespace kamata::sim;
using kamata::core::Vec4;

int g_failures = 0;

namespace {

// A synthetic table (only the entry at 0 is reached here: the other cars are straight ahead).
float arctangentTable(std::int32_t index) { return static_cast<float>(index) * 1.0e-4f; }

void testSlipstream() {
  const SlipstreamConstants constants{0.0f, 6.2831855f, -3.14159274f, 1.0f};
  const float strength = 2.0f;
  // another car four behind, going 8, heading the same way as the bearing to it: weight one, share 1 - (4 / 8)^2
  float t = slipstreamTerm({4.0f, 0.0f, 0.0f, 0.0f}, 8.0f, 0.0f, constants, strength, arctangentTable);
  CHECK(t == (((8.0f / 83.0f) * 2.0f) * 0.75f) * 1.0f);
  // a heading two off the bearing is past the reach of one: no weight, no term
  t = slipstreamTerm({4.0f, 0.0f, 0.0f, 0.0f}, 8.0f, 2.0f, constants, strength, arctangentTable);
  CHECK(t == 0.0f);
  // a speed above 83 counts as 83 (its scaled speed is 2); the distance past the other's speed counts as the speed, so the share is zero and so is the term
  t = slipstreamTerm({200.0f, 0.0f, 0.0f, 0.0f}, 100.0f, 0.0f, constants, strength, arctangentTable);
  CHECK(t == 0.0f);
  // the gap behind: player 0 when the gap is negative, player 1 when it is positive, nobody else
  CHECK(playerGapBehind(0, -5) == 5 && !playerGapBehind(0, 5) && playerGapBehind(1, 5) == 5 && !playerGapBehind(1, -5) && !playerGapBehind(2, 5) && !playerGapBehind(0, 0));
  const CatchUpConstants catchUp{2.0f, 100.0f};
  CHECK(catchUpBoost(500, 1, 1, 1, catchUp) == (500.0f * 2.0f) / 100.0f);
  CHECK(catchUpBoost(4000, 1, 1, 1, catchUp) == (3000.0f * 2.0f) / 100.0f);  // kept to 3000
  CHECK(!catchUpBoost(500, 1, 2, 1, catchUp) && !catchUpBoost(500, 1, 1, 2, catchUp));
}

void testResistance() {
  const DragConstants drag{2.0f, 0.1f, 0.5f};
  CHECK(dragForce(0.5f, 10.0f, drag) == ((((2.0f - 0.5f) * 0.1f) * 10.0f) * 10.0f) * 0.5f);
  const Vec4 slowed = dragDeceleration({1.0f, 0.0f, 0.0f, 0.0f}, 6.0f, 2.0f);
  CHECK(slowed.x == -3.0f);
  const RollingConstants constants{0.5f, 2.0f, 0.25f};
  const auto table = [](std::int32_t index) { return static_cast<float>(index + 1); };
  const std::array<std::int32_t, 4> kinds{1, 0, 2, -1};
  // fast: a base times the speed share (one), the terms of the wheels on kinds 1 and 2 (the kind 0 and the negative one are skipped)
  // (a sign word of zero scales the force by (2 less zero) times 10)
  float force = rollingResistance(12.0f, kinds, table, 2, 240, 0.0f, constants);
  CHECK(force == (((0.5f + (1.0f * 2.0f) * 1.0f) + (2.0f * 2.0f) * 1.0f) * (((-0.0f) + 2.0f) * 10.0f)));
  // the later modes add the count over 120 times the constant; the sign word above zero turns the force round
  force = rollingResistance(12.0f, kinds, table, 5, 240, 1.0f, constants);
  CHECK(force == -(((0.5f + 2.0f) + 4.0f) + (240.0f / 120.0f) * 0.25f));
  // far below zero: times 50; slow: no wheel terms and the share is the speed
  CHECK(rollingResistance(12.0f, kinds, table, 2, 0, -10.0f, constants) == (((0.5f + 2.0f) + 4.0f)) * 50.0f);
  force = rollingResistance(0.5f, kinds, table, 2, 0, 1.0f, constants);
  CHECK(force == -(0.5f * 0.5f));
}

void testLanding() {
  LandingStep s = landingStep(0, 0, 1);  // state 0: lifts, the wheels add
  CHECK(s.lifts && s.state == 0 && s.wheelsAdd && s.pad == 0);
  s = landingStep(1, 0, 1);  // 1 goes to 2 with 30 and counts one down in the same tick
  CHECK(!s.lifts && s.state == 2 && s.counter == 29 && !s.wheelsAdd && s.pad == 0);
  s = landingStep(2, 5, 0);  // 2 in mode zero goes to 3; no pad byte in mode zero
  CHECK(s.state == 3 && s.counter == 5 && s.wheelsAdd && s.pad == 0);
  s = landingStep(3, 0, 2);  // 3 in another mode sets the pad byte to one
  CHECK(s.state == 3 && s.pad == 1 && s.wheelsAdd);
  s = landingStep(2, 0, 1);  // an empty counter returns to 0
  CHECK(s.state == 0 && s.counter == 0 && !s.lifts && s.wheelsAdd);
  s = landingStep(1, 7, kEndsLandingWheels);  // mode 4 leaves states under 2 alone, adds nothing
  CHECK(s.state == 1 && s.counter == 7 && !s.wheelsAdd && s.pad == 0 && !s.lifts);
  s = landingStep(3, 7, kEndsLandingWheels);  // and sends 2 or more to 0 with the byte 2
  CHECK(s.state == 0 && s.pad == 2 && !s.wheelsAdd);
}

void testTorque() {
  std::array<WheelLever, 4> wheels{};
  wheels[0] = {{1.0f, 2.0f, 3.0f, 0.0f}, {4.0f, 5.0f, 6.0f, 0.0f}};
  const Vec4 torque = wheelTorque(wheels);  // x = 5 * 3 - 6 * 2, z = -(5 * 1) + 4 * 2
  CHECK(torque.x == 3.0f && torque.y == 0.0f && torque.z == 3.0f);
  const SteeringLimits limits{1.0f, 2.0f};
  SteeringForce f = steeringForce(10.0f, 1.0f, 0, limits);  // 10 is held to 4 * 1 and a quarter of it kept; 4 is held to 2
  CHECK(f.side == 1.0f && f.along == 2.0f);
  f = steeringForce(10.0f, -1.0f, kMirroredKind, limits);  // mirrored: -10 held to -4, a quarter of it; -4 held to -2
  CHECK(f.side == -1.0f && f.along == -2.0f);
  f = steeringForce(1.0f, 0.25f, 0, limits);  // inside the limits
  CHECK(f.side == 0.25f && f.along == 1.0f);
  const Vec4 steered = withSteering(torque, {1.0f, 2.0f}, 0.5f);  // x loses along * lever, z gains side * lever
  CHECK(steered.x == 2.0f && steered.z == 3.5f);
}

void testBodyForces() {
  using kamata::core::Mat4;
  const Mat4 identity = kamata::core::identity();
  Mat4 shifted = identity;
  shifted.row[3].x = 1.0f;
  // no steer angle: the velocity through the frame and the first frame across, nothing turned
  VelocityAcross a = velocityAcross({1.0f, 2.0f, 3.0f, 0.0f}, 0.0f, {identity, shifted, identity, identity});
  CHECK(a.local.x == 1.0f && a.across.x == 1.0f && !a.turned);
  // a steer angle turns it about y between the second frame across and the car's own
  a = velocityAcross({0.0f, 0.0f, 1.0f, 0.0f}, 0.5f, {identity, identity, identity, identity});
  CHECK(a.turned && std::fabs(a.turned->x) > 0.1f && std::fabs(a.turned->z - 0.8776f) < 5e-3f);
  // the gathered acceleration: the pull (a quarter over the mass, times the mode), the wheels' sum over the mass, the direction with its x
  // left out in a mode that is not zero, and the side force over the mass through the frame
  GatherInputs in{};
  in.pull = {4.0f, 0.0f, 0.0f, 0.0f};
  in.mass = 2.0f;
  in.wheelsDown = 2;
  in.wheelForces = {Vec4{2.0f, 0.0f, 0.0f, 0.0f}, Vec4{2.0f, 0.0f, 0.0f, 0.0f}, Vec4{}, Vec4{}};
  in.direction = {10.0f, 1.0f, 0.0f, 0.0f};
  in.sideForce = {0.0f, 0.0f, 6.0f, 0.0f};
  in.acrossSecond = identity;
  Vec4 g = gatheredAcceleration(in);  // pull 4 * (0.25 / 2) * 2 = 1, wheels 4 / 2 = 2, direction (0, 1), side 3
  CHECK(g.x == 3.0f && g.y == 1.0f && g.z == 3.0f && g.w == 0.0f);
  in.withoutPull = true;
  in.wheelsDown = 0;  // no pull; mode zero keeps the direction's x and leaves the side force out; the start is (0, 0, 0, 1)
  g = gatheredAcceleration(in);
  CHECK(g.x == 12.0f && g.z == 0.0f && g.w == 1.0f);
  const Integrated i = integratedVelocity({1.0f, 0.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f, 0.0f}, 0.5f, shifted);
  CHECK(i.velocity.x == 2.0f && i.local.x == 2.0f);
}

void testTurningStep() {
  const kamata::core::Mat4 identity = kamata::core::identity();
  // the demand: the position moved 1 in x over a time step of 0.5 is a speed of 2; with no velocity before the change is 2, the force
  // 2 * mass 3 / 0.5 = 12; its x is kept only in the mode 4
  SteeringDemand d = steeringDemand({1.0f, 0.0f, 0.0f, 0.0f}, {}, {}, identity, 3.0f, 0.5f, kKeepsSideDemandWheels);
  CHECK(d.moved.x == 2.0f && d.localChange.x == 2.0f && d.force.x == 12.0f);
  d = steeringDemand({1.0f, 0.0f, 0.0f, 0.0f}, {}, {}, identity, 3.0f, 0.5f, 1);
  CHECK(d.force.x == 0.0f && d.moved.x == 2.0f);
  // the angular step: acceleration = torque * inertia, a step of it times the time step, added to the rate; held: the rate goes to zero
  // first; damped below the mode: x and z times their factors
  const Vec4 rate{2.0f, 3.0f, 4.0f, 0.0f}, torque{1.0f, 1.0f, 1.0f, 0.0f}, inertia{2.0f, 2.0f, 2.0f, 0.0f};
  AngularStep s = angularStep(rate, torque, inertia, false, 4, {0.5f, 0.25f}, 0.5f);
  CHECK(s.acceleration.x == 2.0f && s.rate.x == 3.0f && s.rate.y == 4.0f && s.rate.z == 5.0f);
  s = angularStep(rate, torque, inertia, false, 2, {0.5f, 0.25f}, 0.5f);  // damped
  CHECK(s.rate.x == 1.0f + 1.0f && s.rate.y == 4.0f && s.rate.z == 1.0f + 1.0f);
  s = angularStep(rate, torque, inertia, true, 4, {0.5f, 0.25f}, 0.5f);  // held
  CHECK(s.rate.x == 1.0f && s.rate.y == 1.0f && s.rate.z == 1.0f);
}

}  // namespace

int main() {
  testSlipstream();
  testResistance();
  testLanding();
  testTorque();
  testBodyForces();
  testTurningStep();
  std::printf(g_failures ? "%d check(s) failed\n" : "car forces tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
