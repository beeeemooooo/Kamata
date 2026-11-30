// The stages of src/sim over the car record that glue the computer driver and the car's step: the drivetrain (drivetrain_stage.h), the frames
// (car_frame_stage.h), the cornering push (cornering_push_stage.h), the lane planning (lane_plan_stage.h) and the step of a car and its player
// (player_step_stage.h). Each stage must take every input from the field the table names, store every result in its field and run its callees in the
// original's order; the callees here are recorders. The kernels are tested elsewhere; the comparison with the game's own code is the V0 test and the
// lockstep.
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "sim/car_frame_stage.h"
#include "sim/cornering_push_stage.h"
#include "sim/drivetrain_stage.h"
#include "sim/lane_plan_stage.h"
#include "sim/player_step_stage.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

float arctangentTable(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

// A recorder of the calls a stage makes, in order.
struct Calls {
  std::vector<std::string> order;
};

// ---- the lane planning (0x205FE8)

struct PlanCallees {
  Car& car;
  Calls& calls;
  std::optional<float> gap;
  bool holdsAfterChase = false;
  std::uint32_t blockedAtSetUp = 99;  // the car as the set-up sees it
  float secondTargetAtSetUp = -1.0f;
  void avoidance() { calls.order.push_back("avoid"); }
  void approachingCars() {
    calls.order.push_back("approach");
    CHECK(car.carsInWay == 0 && car.inWayFirst == 77.0f && car.inWaySecond == 77.0f && car.pulsePlanned == 0);  // cleared before the planners
  }
  std::optional<float> gapPlanner() {
    calls.order.push_back("gap");
    return gap;
  }
  void setUpPulse(std::int32_t kind) {
    calls.order.push_back("setUp" + std::to_string(kind));
    blockedAtSetUp = car.pulseBlocked;
    secondTargetAtSetUp = car.pulseSecondTarget;
  }
  void chase() {
    calls.order.push_back("chase");
    if (holdsAfterChase) car.pulsePlanned = 1;
  }
  void catchUp() { calls.order.push_back("catchUp"); }
  void pulseTarget() { calls.order.push_back("target"); }
};

void testLanePlan() {
  const LanePlanGlobals globals{77.0f, 2.0f};
  const World world{.carDrawDivisor = 32768.0f};
  std::uint32_t blockedAtSetUp = 99;
  float secondTargetAtSetUp = -1.0f;
  const auto run = [&](Car& car, std::optional<float> gap, bool holds) {
    Calls calls;
    PlanCallees callees{car, calls, gap, holds};
    stepCarLanePlan(car, globals, world, callees);
    blockedAtSetUp = callees.blockedAtSetUp;
    secondTargetAtSetUp = callees.secondTargetAtSetUp;
    return calls.order;
  };
  // no gap, nothing holds the driver, the pulse mode is zero: two draws give a target (the first minus a half times the scale), the offset from where the
  // driver is across the course and the time to hold it
  Car car{};
  car.randomState = 12345;
  car.pulseValue = 0.25f;
  car.pulseMode = 0;
  car.pulseBlocked = 1;
  const PulseRestartTarget expected = pulseRestartFromDraws(12345, 32768.0f, 2.0f, 0.25f);
  std::vector<std::string> order = run(car, std::nullopt, false);
  CHECK((order == std::vector<std::string>{"avoid", "approach", "gap", "chase", "catchUp", "target"}));
  CHECK(car.pulseBlocked == 0 && car.randomState == expected.randomState && car.randomState != 12345);
  CHECK(car.pulseTarget == expected.target && car.pulseRate == expected.offset && car.pulseCooldown == expected.hold);
  CHECK(car.pulseRemaining == 1.0f && car.pulseLengthWord == std::bit_cast<std::uint32_t>(1.0f));
  // a gap: the second target and the blocked flag, and the set-up with 1 before the chase
  Car gapCar{};
  gapCar.pulseMode = 0;
  order = run(gapCar, 3.5f, false);
  CHECK((order == std::vector<std::string>{"avoid", "approach", "gap", "setUp1", "chase", "catchUp", "target"}));
  CHECK(gapCar.pulseSecondTarget == 3.5f);
  CHECK(blockedAtSetUp == 1 && secondTargetAtSetUp == 3.5f);  // both are stored before the set-up reads the car
  // with the pulse mode not zero the next target comes from the set-up with 0, and no draw is made
  Car setupCar{};
  setupCar.pulseMode = 1;
  setupCar.randomState = 99;
  setupCar.pulseBlocked = 1;
  order = run(setupCar, std::nullopt, false);
  CHECK((order == std::vector<std::string>{"avoid", "approach", "gap", "chase", "catchUp", "target", "setUp0"}));
  CHECK(setupCar.pulseBlocked == 0 && setupCar.randomState == 99);
  // a planner that holds the driver (the hold flag) ends it before the restart
  Car holdCar{};
  holdCar.randomState = 5;
  order = run(holdCar, std::nullopt, true);
  CHECK(holdCar.randomState == 5 && holdCar.pulseRemaining == 0.0f);
  // the starting values are stored
  CHECK(holdCar.inWayFirst == 77.0f && holdCar.inWaySecond == 77.0f && holdCar.carsInWay == 0);
}

// ---- the step of a car and its player (0x211778)

struct StepCallees {
  Car& car;
  Calls& calls;
  void autopilot(std::uint32_t player) { calls.order.push_back("autopilot" + std::to_string(player)); }
  void padSource(std::uint32_t player) { calls.order.push_back("source" + std::to_string(player)); }
  void clearPad(std::uint32_t player) { calls.order.push_back("clear" + std::to_string(player)); }
  void overRev() { calls.order.push_back("overRev"); }
  void engine() { calls.order.push_back("engine"); }
  void gearbox() { calls.order.push_back("gearbox"); }
  void throttle() { calls.order.push_back("throttle"); }
  void brakeForce() {
    calls.order.push_back("brake");
    car.sideForce.z = 10.0f;  // what the brake leaves as the total
  }
  void forceLimit() {
    calls.order.push_back("limit");
    joined = car.sideForce.z;
  }
  void steering() { calls.order.push_back("steering"); }
  void padFeedback(std::uint32_t player) { calls.order.push_back("feedback" + std::to_string(player)); }
  float joined = 0.0f;
};

void testPlayerStep() {
  const auto run = [](Car& car, std::int32_t mode, bool suppressed, float* joined = nullptr) {
    Calls calls;
    StepCallees callees{car, calls};
    stepCarAndPlayer(car, 2, {mode, suppressed}, callees);
    if (joined) *joined = callees.joined;
    return calls.order;
  };
  const std::vector<std::string> body{"overRev", "engine", "gearbox", "throttle", "brake", "limit", "steering"};
  const auto with = [&](std::vector<std::string> head, std::vector<std::string> tail) {
    head.insert(head.end(), body.begin(), body.end());
    head.insert(head.end(), tail.begin(), tail.end());
    return head;
  };
  Car car{};
  car.clutchTorque = 2.5f;
  CHECK(run(car, 5, false) == with({"autopilot2"}, {"feedback2"}));  // the autopilot from mode 5; no suppression: the feedback follows
  CHECK(run(car, 4, false) == with({"source2"}, {"feedback2"}));
  CHECK(run(car, 0, false) == with({"source2", "clear2"}, {"feedback2"}));  // a mode of zero or less clears the pad word
  CHECK(run(car, -1, true) == with({"source2", "clear2"}, {"feedback2"}));  // suppressed, but silent mode: it still follows
  CHECK(run(car, 5, true) == with({"autopilot2"}, {}));                    // suppressed in a loud mode: no feedback
  // the oracle's autodrive (test only): the autopilot with full throttle in the game modes 2 to 4, the pad source below 2 and the autopilot's own from 5
  const auto drive = [&](std::int32_t mode) {
    Calls calls;
    StepCallees callees{car, calls};
    car.pulsePlanned = 0x00000000u;
    stepCarAndPlayer(car, 2, {mode, false, true}, callees);
    return calls.order;
  };
  CHECK(drive(3) == with({"autopilot2"}, {"feedback2"}) && (car.pulsePlanned >> 16) == 0x700u);
  CHECK(drive(2) == with({"autopilot2"}, {"feedback2"}) && drive(4) == with({"autopilot2"}, {"feedback2"}));
  CHECK(drive(1) == with({"source2"}, {"feedback2"}) && (car.pulsePlanned >> 16) == 0u);
  CHECK(drive(0) == with({"source2", "clear2"}, {"feedback2"}));
  CHECK(drive(5) == with({"autopilot2"}, {"feedback2"}) && (car.pulsePlanned >> 16) == 0u);   // from 5 the autopilot alone steers, with no throttle added
  // the clutch's torque joins the brake's total only while the car is driven, before the force limit
  float joined = 0.0f;
  run(car, 5, false, &joined);
  CHECK(joined == 10.0f);
  car.driven = 1;
  run(car, 5, false, &joined);
  CHECK(joined == 12.5f && car.sideForce.z == 12.5f);
}

// ---- the cornering push (0x2023E0)

void testCorneringPush() {
  Car car{};
  car.velocity = {3.0f, 0.0f, 20.0f, 0.0f};
  car.frameRotation = kamata::core::identity();
  car.fromCar = kamata::core::identity();
  CarBody body{};
  body.mass = 1200.0f;
  car.speed = 30.0f;
  body.corneringTuning = 9;
  const CorneringConstants constants{3.0f, 6.0f, 1.0f, 0.5f, 0.25f, 0.1f, 0.2f};
  const CorneringTuning tuning{0.5f, 1.5f, 2.0f};
  CorneringInputs in{};
  in.velocity = car.velocity;
  in.toFrame = car.frameRotation;
  in.frame = car.fromCar;
  in.factor = 1200.0f;
  in.speed = 30.0f;
  in.limitTune = tuning.limit;
  in.pushTune = tuning.push;
  in.slideTune = tuning.slide;
  in.constants = constants;
  const CorneringPush expected = corneringPush(in, arctangentTable);
  stepCarCorneringPush(car, body, constants, [&](std::uint32_t ref) { return ref == 9 ? tuning : CorneringTuning{}; }, arctangentTable);
  CHECK(car.localVelocity.x == expected.inFrame.x && car.localVelocity.z == expected.inFrame.z);
  CHECK(car.velocityBearing == expected.angle && car.largePush == (expected.large ? 1u : 0u) && car.pull.x == expected.result.x &&
        car.pull.z == expected.result.z);
  CHECK(car.velocityBearing != 0.0f && car.pull.x != 0.0f);
}

// ---- the frames (0x2020B8)

void testFrames() {
  Car car{};
  car.slope = {0.5f, 1.0f, 2.0f, 0.0f};
  car.angles = {0.0f, 0.3f, 0.0f, 0.0f};
  car.carPosition = {5.0f, 1.0f, 6.0f, 0.0f};
  car.velocity = {1.0f, 2.0f, 3.0f, 0.0f};
  car.groundNormalInCar = {0.0f, 1.0f, 0.0f, 0.0f};
  car.node = 1;
  CarBody body{};
  body.spec = 7;
  car.wheels[0].atLimit = 1;
  car.wheels[3].atLimit = 1;
  for (auto& wheel : car.wheels) wheel.suspension.travelLimit = 0.25f;  // above the ground: no lift
  const SlopeAngles angles = slopeAngles(0.5f, 1.0f, 2.0f, arctangentTable);
  const kamata::core::XZFrames frames = slopeFrames(angles);
  const TrackConstants track{1.0f};
  const World world{.timeStep = 1.0f / 60.0f, .reverse = 1, .ring = 1000};
  const auto start = [](std::int32_t) { return kamata::core::Vec4{0.0f, 0.0f, 0.0f, 0.0f}; };
  const auto record = [](std::int32_t) { return SegmentRecord{0.0f, 20.0f, 0.0f, 3.0f, 3.0f, 4.0f, 4.0f}; };
  const auto modeOf = [](std::uint32_t ref) { return ref == 7 ? 3 : 0; };  // both pairs name themselves
  CHECK(stepCarFrames(car, body, track, world, arctangentTable, modeOf, start, record));
  CHECK(car.toSlope.row[0].x == frames.to.row[0].x && car.toSlope.row[1].y == frames.to.row[1].y && car.fromSlope.row[0].z == frames.from.row[0].z);
  CHECK(car.carPosition.y == 1.0f && car.velocity.z == 3.0f);               // no wheel under the ground
  CHECK(car.motor == 1 && car.excursionFlag == 1 && car.driven == 1);       // the first pair has wheel 0, the second wheel 3; the mode names both
  CHECK(car.carFraction != 0.0f || car.along != 0.0f);                      // the track step ran: the car's place along its segment
  // a wheel under the ground lifts the car along the up vector
  Car sunk = car;
  sunk.wheels[1].suspension.travelLimit = -0.5f;
  CHECK(stepCarFrames(sunk, body, track, world, arctangentTable, modeOf, start, record));
  CHECK(sunk.carPosition.y > car.carPosition.y);
  // the mode picks which pair drives
  Car second = car;
  second.wheels[0].atLimit = 0;
  second.wheels[1].atLimit = 0;
  CHECK(stepCarFrames(second, body, track, world, arctangentTable, [](std::uint32_t) { return 2; }, start, record));
  CHECK(second.driven == 0 && second.motor == 0 && second.excursionFlag == 1);  // bit 2 names the first pair, which does not touch
  // a ring of no keys ends it after the stores before it
  Car trapped = car;
  trapped.driven = 0;
  trapped.motor = 0;
  const World none{.timeStep = 1.0f / 60.0f, .reverse = 1, .ring = 0};
  CHECK(!stepCarFrames(trapped, body, track, none, arctangentTable, modeOf, start, record));
  CHECK(trapped.driven == 1 && trapped.motor == 1);
}

// ---- the drivetrain (0x206EC0)

void testDrivetrain() {
  EngineData data{};
  data.gearCount = 4;
  data.redline = 7000.0f;
  data.idle = 800.0f;
  data.driveScale = 1.0f;
  data.outputScale = 1.0f;
  data.inertia = 1.0f;
  data.drag = 1.0f;
  data.shiftRevs.fill(6000.0f);
  data.gearRatios.fill(2.0f);
  DrivetrainConstants constants{};
  constants.engine = {1.0f, 1.0f, 1.0f, -1000.0f, 1000.0f, 1.0f, 1.0f, 0.5f, 1.0f, 1.0f, 2.0f, 1.0f, 2.0f, 2.0f, 1.0f};  // none zero: the divisions are finite
  constants.throttle = {4.0f, 4.0f};
  constants.brake = {4.0f, 0.5f, 1.0f};
  constants.launch = {2.0f, 4.0f, 3.0f, 8.0f, 3.0f};
  World world{};
  world.timeStep = 1.0f / 60.0f;
  world.gameMode = 2;
  const auto tuningOf = [](std::uint32_t ref) { return ref == 5 ? LaunchTuning{30.0f, 6.0f} : LaunchTuning{999.0f, 999.0f}; };
  Car car{};
  car.revs = 3000.0f;
  car.sideForce.z = 100.0f;
  car.clutchTorque = 4.0f;
  CarBody body{};
  body.launchTuning = 5;
  car.launchRemaining = 0.5f;
  car.driven = 1;
  car.engagement = 1.0f;
  car.wheelCounts.wheelsDown = 4;
  car.speed = 10.0f;
  Car expected = car;
  // the launch assist: the clutch's torque joins, then the straight share (remaining / limit * share * scale / divisor) while the limit is up to 60
  ClutchLoadInputs in{};
  in.driven = true;
  in.torque = car.sideForce.z;
  in.clutchTorque = 4.0f;
  in.remaining = 0.5f;
  in.limit = 30.0f;
  in.share = 6.0f;
  in.straightScale = 2.0f;
  in.straightDivisor = 4.0f;
  in.squaredScale = 3.0f;
  in.squaredDivisor = 8.0f;
  in.timeStep = 1.0f / 60.0f;
  const ClutchLoad load = clutchLoad(in);
  CHECK(stepCarDrivetrain(car, body, data, constants, world, tuningOf) == GearTableRead::Done);
  CHECK(car.launchRemaining == load.remaining && car.launchRemaining < 0.5f);
  CHECK(car.ratio == 3.0f);  // the game's constant, every tick
  // with no wheel down the brake leaves the total alone: the torque is the clutch's and the assist's alone
  Car bare = expected;
  bare.wheelCounts.wheelsDown = 0;
  stepCarDrivetrain(bare, body, data, constants, world, tuningOf);
  ClutchLoadInputs after = in;  // the engine's stage gave the car its own clutch torque before the join
  after.clutchTorque = bare.clutchTorque;
  CHECK(std::isfinite(bare.sideForce.z) && bare.sideForce.z == clutchLoad(after).torque && bare.sideForce.z != 100.0f);
  Car bareLoose = expected;
  bareLoose.wheelCounts.wheelsDown = 0;
  bareLoose.driven = 0;
  stepCarDrivetrain(bareLoose, body, data, constants, world, tuningOf);
  CHECK(bareLoose.sideForce.z == 100.0f);
  // not driven: the torque and the assist are left as the brake's stage left them / as they were
  Car loose = expected;
  loose.driven = 0;
  stepCarDrivetrain(loose, body, data, constants, world, tuningOf);
  CHECK(loose.launchRemaining == 0.5f);
  // the brake ramp starts at one in a game mode of two or more when it is zero and so is the throttle's ramp
  Car idle{};
  idle.wheelCounts.wheelsDown = 4;
  idle.speed = 10.0f;
  idle.revs = 3000.0f;
  stepCarDrivetrain(idle, body, data, constants, world, tuningOf);
  CHECK(idle.brakeRamp == 1.0f);
  world.gameMode = 1;
  Car early{};
  early.revs = 3000.0f;
  stepCarDrivetrain(early, body, data, constants, world, tuningOf);
  CHECK(early.brakeRamp == 0.0f);
  // a gear outside the tables is reported and nothing after the engine runs
  world.gameMode = 2;
  Car lost{};
  lost.gear = 9;
  lost.launchRemaining = 0.5f;
  lost.driven = 1;
  CHECK(stepCarDrivetrain(lost, body, data, constants, world, tuningOf) == GearTableRead::GearOutsideTables);
  CHECK(lost.launchRemaining == 0.5f && lost.ratio == 0.0f);
}

}  // namespace

int main() {
  testLanePlan();
  testPlayerStep();
  testCorneringPush();
  testFrames();
  testDrivetrain();
  std::printf(g_failures ? "%d check(s) failed\n" : "drive stage tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
