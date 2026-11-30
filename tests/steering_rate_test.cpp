// The steering rate kernels in src/sim (steering_rate.h): the two modes the steering response hands on to (0x20FFA8's entries 0x210860
// and 0x210958). Hand-worked where the arithmetic is simple and qualitative where it is not; the comparison with the game's code is the V0
// test (tests/v1/v0_ports.cpp, cases in v0_cases/v0_case_car.cpp) and the lockstep. These run without the game.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/steering_rate_stage.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

RateFollowInputs follow() {
  RateFollowInputs in{};
  in.touching = true;
  in.steering = 0.5f;
  in.angleRate = 0.0f;
  in.targetRate = 8.0f;
  in.step = 0.5f;
  in.timeConstant = 2.0f;
  in.targetDivisor = 4.0f;
  return in;
}

void testFollowRates() {
  RateFollowInputs in = follow();
  RateFollowOutputs out = followRates(in);
  CHECK(out.angleRate == 0.125f);    // the angle between 0.5 and 0 times the step over the time constant: 0.5 * 0.5 / 2
  CHECK(out.targetRate == 1.0f);     // 8 * 0.5 / 4
  CHECK(out.angleProduct == 0.25f && out.targetProduct == 4.0f);  // the products formed on the way
}

void testFollowStep() {
  RateFollowInputs in = follow();
  in.step = 4.0f;  // the step reaches the time constant: the whole angle
  CHECK(followRates(in).angleRate == 0.5f);
  in.touching = false;
  CHECK(followRates(in).angleRate == 0.0f);
}

void testFollowLatch() {
  RateFollowInputs in = follow();
  in.mode = 0;
  in.speed = 10.0f;
  in.switchSpeed = 5.0f;
  // no large flag: the latch is cleared and the mode stays
  in.latch = 1;
  RateFollowOutputs out = followRates(in);
  CHECK(out.latch == 0 && out.mode == 0);
  // the large flag with a clear latch and a speed over the limit: mode 1
  in.largeFlag = 1;
  in.latch = 0;
  out = followRates(in);
  CHECK(out.mode == 1 && out.latch == 0);
  // the latch set: the mode stays; under the limit: it stays
  in.latch = 1;
  CHECK(followRates(in).mode == 0);
  in.latch = 0;
  in.speed = 1.0f;
  CHECK(followRates(in).mode == 0);
  // against the course edge: the latch is set whatever else
  in.againstEdge = true;
  CHECK(followRates(in).latch == 1);
  in.largeFlag = 0;
  CHECK(followRates(in).latch == 1);
}

void testPull() {
  AnglePull in{};
  in.step = 0.5f;
  in.timeConstant = 2.0f;
  in.steeringResponse = 3.0f;
  in.steeringRight = {10.0f, 100.0f};
  in.steeringLeft = {20.0f, 200.0f};
  // a negative lateral value and a positive steering value: the right scales; the step is under the constant: the ramped one
  in.lateral = -1.0f;
  in.steering = 4.0f;
  CHECK(pullAngleRate(1.0f, in) == 1.0f + (4.0f * 0.5f / 2.0f) * 10.0f);
  in.step = 3.0f;  // at or over the constant: the direct one
  CHECK(pullAngleRate(1.0f, in) == 1.0f + 4.0f * 100.0f);
  // a positive lateral value and a negative steering value: the left scales
  in.step = 0.5f;
  in.lateral = 1.0f;
  in.steering = -4.0f;
  CHECK(pullAngleRate(1.0f, in) == 1.0f + (-4.0f * 0.5f / 2.0f) * 20.0f);
  // the other combinations take the steering value's response
  in.lateral = -1.0f;
  CHECK(pullAngleRate(1.0f, in) == 1.0f + (-4.0f * 3.0f * 0.5f) / 2.0f);
}

void testLoad() {
  AngleLoad in{};
  in.step = 0.5f;
  in.pushResponse = 2.0f;
  in.load = 3.0f;
  in.pushing = {1.0f, 1.0f};
  in.idle = {10.0f, 10.0f};
  // a positive rate and a negative lateral value inside the first window (the response is over zero): it gains rate * step * response * load
  in.lateral = -0.5f;
  CHECK(loadAngleRate(2.0f, in) == 2.0f + 2.0f * 0.5f * 2.0f * 3.0f);
  // outside the window: nothing
  in.lateral = -1.5f;
  CHECK(loadAngleRate(2.0f, in) == 2.0f);
  // a negative rate needs a positive lateral value
  in.lateral = 0.5f;
  CHECK(loadAngleRate(-2.0f, in) == -2.0f + -2.0f * 0.5f * 2.0f * 3.0f);
  CHECK(loadAngleRate(2.0f, in) == 2.0f);
  // the response not over zero: the second window
  in.pushResponse = -1.0f;
  in.lateral = 5.0f;
  CHECK(loadAngleRate(-2.0f, in) == -2.0f + -2.0f * 0.5f * -1.0f * 3.0f);
}

void testSnap() {
  const SnapScales scales{2.0f, 5.0f, 7.0f};
  // beyond step * limit = 1: positive gives step * up, negative minus step * down
  CHECK(snapAngleRate(1.5f, 0.5f, scales) == 2.5f && snapAngleRate(-1.5f, 0.5f, scales) == -3.5f);
  CHECK(snapAngleRate(0.5f, 0.5f, scales) == 0.5f && snapAngleRate(-0.5f, 0.5f, scales) == -0.5f);
}

void testAimedRates() {
  AimedRates in{};
  in.lateral = 1.0f;
  in.step = 0.5f;
  in.tracked = 0.5f;
  in.aim = 1.5f;
  in.wheelsDown = 4;
  in.pushResponse = 1.0f;
  in.blend = 2.0f;
  in.mix = 0.25f;
  in.ratio = 0.5f;
  in.lateralCap = 0.5f;
  in.lateralScale = 2.0f;
  in.centre = 0.125f;
  // the angle between aim and tracked is 1: heading = 1 * 0.5 * 2 = 1; the lateral value is cut to the cap 0.5: a fraction 0.25;
  // the target rate is 1 * ((1 - 0.25) + 0.25 * 0.25) = 0.8125 and the progress (0.5 - 0.25) + 0.125 = 0.375
  AimedRatesResult out = aimedRates(in);
  CHECK(out.targetRate == 0.8125f && out.progress && *out.progress == 0.375f);
  // the response not over zero: the ratio's share, and the progress is 1: 1 * ((1 - 0.25) + 0.75 * 0.25) = 0.9375
  in.pushResponse = 0.0f;
  out = aimedRates(in);
  CHECK(out.targetRate == 0.9375f && out.progress && *out.progress == 1.0f);
  // no wheel down: no target rate and no progress
  in.wheelsDown = 0;
  out = aimedRates(in);
  CHECK(out.targetRate == 0.0f && !out.progress);
}

void testSettled() {
  Settle in{};
  in.angleRate = 5.0f;
  in.lateral = 5.0f;
  in.speed = 5.0f;
  in.magnitude = 2.0f;
  in.scale = 0.5f;
  in.speedFloor = 1.0f;
  CHECK(!settled(in));
  in.angleRate = 0.5f;  // under the share 1
  CHECK(settled(in));
  in.angleRate = -0.5f;
  CHECK(settled(in));
  in.angleRate = 5.0f;
  in.lateral = -1.5f;  // under the magnitude
  CHECK(settled(in));
  in.lateral = 5.0f;
  in.speed = 0.5f;  // under the floor
  CHECK(settled(in));
  in.largeFlag = 1;  // the large flag holds all of it
  CHECK(!settled(in));
}

SteeringRateConstants constants() {
  SteeringRateConstants k{};
  k.targetDivisor = 4.0f;
  k.switchSpeed = 10.0f;
  k.snap = {1000.0f, 1.0f, 1.0f};
  k.lateralCap = 100.0f;
  k.lateralScale = 10.0f;
  k.settleScale = 2.0f;
  k.settleSpeedFloor = 1.0f;
  return k;
}

// The stage of mode 0 puts the kernel's results into the car, reads the handling's time constant only for a car that touches the ground, and leaves the products
// to its caller.
void testFollowStage() {
  Car car{};
  car.motor = 1;
  car.steeringValue = 0.5f;
  car.steerAngle = 8.0f;
  int asked = 0;
  RateFollowOutputs out = stepCarFollowRates(car, 0.5f, constants(), [&] { ++asked; return 2.0f; });
  CHECK(car.rateBias == 0.125f && car.steerAngle == 1.0f && asked == 1);
  CHECK(out.angleProduct == 0.25f && out.targetProduct == 4.0f);
  car = Car{};
  car.steerAngle = 8.0f;  // no wheel on the ground: the constant is not asked for and the angle rate stays
  car.rateBias = 3.0f;
  stepCarFollowRates(car, 0.5f, constants(), [&] { ++asked; return 2.0f; });
  CHECK(asked == 1 && car.rateBias == 3.0f && car.steerAngle == 1.0f);
  car = Car{};
  car.largePush = 1;  // the large flag with no latch and a speed over the switch speed: mode 1; against the edge the latch is set
  car.speed = 11.0f;
  car.againstEdge = 1;
  stepCarFollowRates(car, 0.5f, constants(), [&] { return 2.0f; });
  CHECK(car.pulseMode == 1 && car.pulseLengthWord == 1);
}

// Mode 1: nothing on the ground asks for neither record, the aim is asked for 2 nodes ahead after the angle rate is stored, and a settled car goes back to mode 0.
void testDriveStage() {
  Car car{};
  car.pulseMode = 1;
  car.rateBias = 0.0f;
  car.speed = 0.5f;  // under the floor: settled
  int constantsAsked = 0, tuningAsked = 0, aimAsked = 0;
  std::int32_t nodes = 0;
  stepCarDriveRates(
      car, 0.5f, constants(), [&] { ++constantsAsked; return 2.0f; }, [&] { ++tuningAsked; return SteeringRateTuning{}; },
      [&](std::int32_t n) {
        ++aimAsked;
        nodes = n;
        return 0.25f;
      });
  CHECK(constantsAsked == 0 && tuningAsked == 0 && aimAsked == 1 && nodes == kSteeringAimNodes);
  CHECK(car.steerAngle == 0.0f && car.pulseMode == 0 && car.progressBoost == 1.0f);
  car = Car{};
  car.pulseMode = 1;
  car.largePush = 1;  // the large flag: not settled, and a wheel on the ground gives the aimed rate and the progress
  car.wheelCounts.wheelsDown = 1;
  car.speed = 5.0f;
  car.travelAngle = 0.0f;
  stepCarDriveRates(
      car, 0.5f, constants(), [&] { return 2.0f; }, [&] { return SteeringRateTuning{0.0f, 0.5f, 0.0f, 0.0f}; }, [&](std::int32_t) { return 0.5f; });
  CHECK(car.pulseMode == 1 && car.steerAngle != 0.0f);
}

}  // namespace

int main() {
  testFollowStage();
  testDriveStage();
  testFollowRates();
  testFollowStep();
  testFollowLatch();
  testPull();
  testLoad();
  testSnap();
  testAimedRates();
  testSettled();
  std::printf(g_failures ? "%d check(s) failed\n" : "steering rate tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
