// The stages of src/sim over the car record that steer a computer-driven car: the swerve (swerve_stage.h), its pad word (driver_input_stage.h), the aim
// and the autopilot (aim_stage.h) and the steering tuning (steering_tuning_stage.h). Each stage must take every input from the field the table names and
// store every result in its field: the fields hold distinct values, so a stage that reads or writes the wrong field gives a different result from the
// kernel called by hand. The kernels are tested elsewhere (autopilot_test.cpp, course_state_test.cpp, car_test.cpp); the comparison with the game's own code
// is the V0 test and the lockstep.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/aim_stage.h"
#include "sim/autopilot_stage.h"
#include "sim/driver_input_stage.h"
#include "sim/steering_tuning_stage.h"
#include "sim/swerve_stage.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

// A count the compiler cannot see through: a course of no nodes.
std::int32_t g_noNodes = 0;

float arctangentTable(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

// A course of ten nodes, four apart along x, with a slight turn each.
struct TestCourse {
  kamata::core::Vec4 point(std::int32_t node) const { return {static_cast<float>(node) * 4.0f, 0.5f, 0.0f, 0.0f}; }
  SegmentRecord segment(std::int32_t node) const { return {0.1f * static_cast<float>(node), 4.0f, 1.0f, 3.0f, 3.5f, 5.0f + static_cast<float>(node), 6.0f}; }
  LaneShift laneShift(std::int32_t node) const { return {node, 2 * node, -node}; }
  NodeRoom laneRoom(std::int32_t node) const { return {7.0f + static_cast<float>(node), 9.0f}; }
};

float nodeLengthAt(std::int32_t) { return 4.0f; }
float nodeAngleAt(std::int32_t node) { return 0.05f * static_cast<float>(node); }
float lookAheadOfRecord(std::uint32_t ref) { return ref == 77 ? 1.5f : 0.0f; }

SwerveConstants swerveConstants() { return {0.5f, 0.25f}; }
World courseWorld(std::int32_t nodeCount = 10, bool reverse = true) { return {.carDrawDivisor = 32768.0f, .reverse = reverse ? 1u : 0u, .nodeCount = nodeCount}; }

// The body every swerving car has (the specification it names is the one whose look-ahead is 1.5); the cars differ in the state only.
const CarBody gBody = [] {
  CarBody body{};
  body.spec = 77;
  return body;
}();

Car aSwervingCar() {
  Car car{};
  car.wheelCounts.wheelsDown = 4;
  car.speed = 6.0f;
  car.node = 3;
  car.randomState = 12345;
  car.excursionActive = 0;
  car.excursionTarget = 99;
  car.progress = 9.0f;
  car.duration = 8.0f;
  car.amount = 7.0f;
  return car;
}

void testSwerve() {
  Car car = aSwervingCar();
  const SwerveState expected = planSwerve({false, 99, 9.0f, 8.0f, 7.0f, 12345}, {1.5f, 4, 6.0f, 3, true, 10, 0.5f, 0.25f, 32768.0f}, nodeLengthAt, nodeAngleAt);
  CHECK(expected.active && expected.target != 99);
  CHECK(stepCarSwerve(car, gBody, swerveConstants(), courseWorld(), lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
  CHECK(car.excursionActive == 1 && car.excursionTarget == static_cast<std::uint32_t>(expected.target) && car.progress == 0.0f);
  CHECK(car.duration == expected.duration && car.amount == expected.amount && car.randomState == expected.randomState);
  CHECK(car.speed == 6.0f && car.node == 3);  // the inputs are left alone

  // each condition of the planning, one at a time: the car is left as it was
  const auto untouched = [](Car c, const CarBody& body = gBody) {
    const Car before = c;
    CHECK(stepCarSwerve(c, body, swerveConstants(), courseWorld(), lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
    CHECK(c.excursionActive == before.excursionActive && c.excursionTarget == before.excursionTarget && c.randomState == before.randomState);
  };
  Car busy = aSwervingCar();
  busy.excursionActive = 1;
  untouched(busy);
  Car airborne = aSwervingCar();
  airborne.wheelCounts.wheelsDown = 3;
  untouched(airborne);
  Car noLook = aSwervingCar();
  CarBody lookless = gBody;
  lookless.spec = 5;
  untouched(noLook, lookless);
  // a car that is not moving still plans: the walk covers nothing and the target is its own node
  Car still = aSwervingCar();
  still.speed = 0.0f;
  CHECK(stepCarSwerve(still, gBody, swerveConstants(), courseWorld(), lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
  CHECK(still.excursionActive == 1 && still.excursionTarget == 3 && still.randomState != 12345);

  // a course of no nodes: the original takes break 7 when it plans (the stage returns false, the car is as it was), and nothing when it does not
  Car trapped = aSwervingCar();
  const World empty = courseWorld(g_noNodes);
  CHECK(!stepCarSwerve(trapped, gBody, swerveConstants(), empty, lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
  CHECK(trapped.randomState == 12345 && trapped.excursionActive == 0);
  CHECK(stepCarSwerve(busy, gBody, swerveConstants(), empty, lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
  CHECK(stepCarSwerve(still, gBody, swerveConstants(), empty, lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
}

DriverInputConstants driverConstants() { return {20.0f, 10.0f, 2.0f, 0.5f, swerveConstants()}; }

void testDriverInput() {
  Car car = aSwervingCar();
  car.padWord = 0xFFFF0000u;
  car.brakeCounter = 3;
  car.scaledTurn = 2.0f;
  car.negativeScale = 5.0f;  // the limit: the car is under it, so the throttle is set and no swerve is planned
  car.speed = 12.0f;
  car.driverMode = 1;
  car.restart = 0;
  const DriverInputResult expected = updateDriverInput({0xFFFF0000u, 3}, {2.0f, 5.0f, 12.0f, 1, false, 20.0f, 10.0f, 2.0f, 0.5f});
  CHECK(!expected.runSwervePlanner);
  CHECK(stepCarDriverInput(car, gBody, driverConstants(), courseWorld(), lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
  CHECK(car.padWord == expected.state.padWord && car.brakeCounter == static_cast<std::uint32_t>(expected.state.brakeCounter) && car.excursionActive == 0);

  // at its limit the swerve planner runs on the same car; the restart word sets the brake counter to its lowest value
  Car at = aSwervingCar();
  at.padWord = 0;
  at.brakeCounter = 2;
  at.scaledTurn = 6.0f;
  at.negativeScale = 5.0f;
  at.restart = 9;
  const DriverInputResult planned = updateDriverInput({0, 2}, {6.0f, 5.0f, 6.0f, 0, true, 20.0f, 10.0f, 2.0f, 0.5f});
  CHECK(planned.runSwervePlanner);
  CHECK(stepCarDriverInput(at, gBody, driverConstants(), courseWorld(), lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
  CHECK(at.padWord == planned.state.padWord && at.brakeCounter == static_cast<std::uint32_t>(planned.state.brakeCounter) && at.excursionActive == 1);

  // a course of no nodes ends the planner and the stage before the pad word is stored
  Car trapped = aSwervingCar();
  trapped.scaledTurn = 6.0f;
  trapped.negativeScale = 5.0f;
  trapped.padWord = 0x1234;
  const World empty = courseWorld(g_noNodes);
  CHECK(!stepCarDriverInput(trapped, gBody, driverConstants(), empty, lookAheadOfRecord, nodeLengthAt, nodeAngleAt));
  CHECK(trapped.padWord == 0x1234 && trapped.randomState == 12345);
}

Car anAimingCar() {
  Car car{};
  car.node = 2;
  car.carFraction = 0.25f;
  car.carPosition = {3.0f, 0.0f, -1.0f, 0.0f};
  car.toSlope = kamata::core::identity();
  car.pulseValue = -0.75f;
  car.pulseSecondValue = 0.5f;
  car.lateral = 1.5f;
  car.movingAlong = 1;
  return car;
}

void testAimAhead() {
  const TestCourse course;
  const AimConstants globals{0.125f};
  const World world = courseWorld();
  for (const bool laneMode : {true, false}) {
    Car car = anAimingCar();
    car.pulseMode = laneMode ? 0 : 1;
    const AimNodes nodes = aimNodes(2, true, 10);
    AimAheadInputs in{};
    in.laneMode = laneMode;
    in.span.fromPoint = course.point(nodes.from);
    in.span.toPoint = course.point(nodes.to);
    in.span.fraction = 0.25f;
    in.span.fromAngle = course.segment(nodes.from).angle;
    in.span.toAngle = course.segment(nodes.to).angle;
    in.car.position = car.carPosition;
    in.car.matrix = car.toSlope;
    if (laneMode) {
      in.fromShift = course.laneShift(nodes.from);
      in.toShift = course.laneShift(nodes.to);
      in.shiftScale = 0.125f;
      in.side = -0.75f;
      in.lane = course.laneRoom(nodes.from);
    } else {
      in.side = 0.5f;
      in.fromRoom = {course.segment(nodes.from).leftRoom, course.segment(nodes.from).rightRoom};
      in.toRoom = {course.segment(nodes.to).leftRoom, course.segment(nodes.to).rightRoom};
    }
    const float expected = aimAhead(in, arctangentTable).angle;
    const std::optional<float> got = aimAheadAngle(car, globals, world, course, arctangentTable);
    CHECK(got && *got == expected);
  }
  // the mode picks the sideways value, the lane or the node's room
  Car laneCar = anAimingCar(), roomCar = anAimingCar();
  roomCar.pulseMode = 1;
  CHECK(*aimAheadAngle(laneCar, globals, world, course, arctangentTable) != *aimAheadAngle(roomCar, globals, world, course, arctangentTable));
  // the direction and the node count are the game's; no nodes is the original's break 7
  const World backwards = courseWorld(10, false);
  CHECK(*aimAheadAngle(laneCar, globals, backwards, course, arctangentTable) != *aimAheadAngle(laneCar, globals, world, course, arctangentTable));
  CHECK(!aimAheadAngle(laneCar, globals, courseWorld(g_noNodes), course, arctangentTable));
}

void testAimAtNode() {
  const TestCourse course;
  Car car = anAimingCar();
  car.movingAlong = 0;  // backwards
  int probes = 0;
  const auto ground = [&](const kamata::core::Vec4& point) {
    ++probes;
    CHECK(point.y == 0.0f);
    return 0.25f;
  };
  const AimNodes nodes = aimNodes(2, false, 10, 5);
  NodeAimInputs in{};
  in.span.fromPoint = course.point(nodes.from);
  in.span.toPoint = course.point(nodes.to);
  in.span.fromAngle = course.segment(nodes.from).angle;
  in.span.toAngle = course.segment(nodes.to).angle;
  in.span.fraction = 0.25f;
  in.width = 1.5f;
  in.car.position = car.carPosition;
  in.car.matrix = car.toSlope;
  const std::optional<float> got = aimAtCarNode(car, 5, 10, course, arctangentTable, ground);
  CHECK(got && *got == aimAtNode(in, arctangentTable, ground).angle && probes == 2);
  CHECK(!aimAtCarNode(car, 5, g_noNodes, course, arctangentTable, ground));
}

void testFollowAim() {
  const TestCourse course;
  Car car = anAimingCar();
  car.pulseMode = 1;
  car.excursionTotal = 0.3f;  // the tracked angle
  car.slip = 0.1f;
  car.negativeScale = 0.4f;   // the upper limit of the wanted turn
  car.positiveScale = -0.4f;
  car.localVelocity = {2.0f, 0.0f, 3.0f, 0.0f};
  car.wheelCounts.wheelsDown = 4;
  car.angles = {0.0f, 0.7f, 0.0f, 0.0f};
  car.excursionValue = 0.2f;
  car.travelAngle = 0.9f;
  const float pi = 3.14159274f;
  const WrapBounds wrap{pi, 2.0f * pi, -pi, 2.0f * pi};
  const FollowAimConstants globals{{0.125f}, {wrap, 0.1f, wrap, 2.0f, wrap, 3.0f}};
  const World world{.timeStep = 1.0f / 60.0f, .reverse = 1, .nodeCount = 10};
  const float aimed = *aimAheadAngle(car, globals.aim, world, course, arctangentTable);
  FollowInputs in{};
  in.aimed = aimed;
  in.tracked = 0.3f;
  in.slip = 0.1f;
  in.turnLimitHigh = 0.4f;
  in.turnLimitLow = -0.4f;
  in.timeStep = 1.0f / 60.0f;
  in.directionX = 2.0f;
  in.directionZ = 3.0f;
  in.wheelsDown = 4;
  in.carAngle = 0.7f;
  in.rateSource = 0.2f;
  in.target = 0.9f;
  in.constants = globals.follow;
  const FollowResult expected = followAim(in, arctangentTable);
  CHECK(stepCarFollowAim(car, globals, world, course, arctangentTable));
  CHECK(car.targetAngle == aimed && car.slip == expected.slip && car.steeringValue == expected.angleBack && car.excursionTotal == expected.tracked);
  CHECK(car.rateBias == expected.angleRate && car.steerAngle == expected.targetRate);
  CHECK(car.slip != 0.1f && car.excursionTotal != 0.3f);
  // a course of no nodes stores nothing
  Car trapped = anAimingCar();
  World empty = world;
  empty.nodeCount = g_noNodes;
  CHECK(!stepCarFollowAim(trapped, globals, empty, course, arctangentTable) && trapped.targetAngle == 0.0f && trapped.slip == 0.0f);
}

void testAutopilot() {
  const TestCourse course;
  Car car = anAimingCar();
  car.movingAlong = 0;
  car.travelAngle = 0.2f;
  car.pulsePlanned = 0xABCD0000u | 0x1234u;  // the car's pad word is the high half; the low half is the computer driver's
  const AutopilotGlobals globals{1, 10, 0.25f};
  const auto ground = [](const kamata::core::Vec4&) { return 0.0f; };
  Car expectedCar = car;
  expectedCar.movingAlong = 1;
  const NodeAimInputs aim = nodeAimInputs(expectedCar, kAutopilotLookAhead, 10, course);
  CHECK(aim.width == 1.5f);
  const std::int8_t steering = autopilotSteering(aim, 0.25f, 0.2f, static_cast<std::int8_t>(0xCD), arctangentTable, ground);
  const std::uint16_t word = clearAutopilotPadFlags(static_cast<std::uint16_t>(0xAB00u | static_cast<std::uint8_t>(steering)));
  CHECK(stepCarAutopilot(car, globals, course, arctangentTable, ground));
  CHECK(car.movingAlong == 1 && autopilotPadWord(car) == word && (car.pulsePlanned & 0xFFFFu) == 0x1234u);
  CHECK(autopilotPadWord(car) != 0xABCD);
  // a course of no nodes: the direction is stored, the pad word is not
  Car trapped = anAimingCar();
  trapped.movingAlong = 0;
  trapped.pulsePlanned = 0x55550000u;
  CHECK(!stepCarAutopilot(trapped, AutopilotGlobals{7, g_noNodes, 0.25f}, course, arctangentTable, ground));
  CHECK(trapped.movingAlong == 7 && trapped.pulsePlanned == 0x55550000u);
}

void testSteeringTuning() {
  Car car{};
  car.speed = 5.0f;
  car.ratio = 0.5f;  // the lateral value
  const Handling handling{10.0f, 0.5f, 2.0f, 0.0f, 0.0f, 1.0f};
  const SteeringTuningValues expected = steeringTuningFor(handling, 5.0f, 0.5f, 0.5f);
  stepCarSteeringTuning(car, handling, 0.5f);
  CHECK(car.rate == expected.rate && car.bias == expected.bias && car.magnitude == expected.magnitude);
  CHECK(car.negativeScale == expected.steering.negativeScale && car.positiveScale == expected.steering.positiveScale);
  CHECK(car.negativeStep == expected.steering.negativeStep && car.positiveStep == expected.steering.positiveStep);
  CHECK(car.rate != 0.0f && car.negativeScale == -car.positiveScale && car.speed == 5.0f && car.ratio == 0.5f);
}

}  // namespace

int main() {
  testSwerve();
  testDriverInput();
  testAimAhead();
  testAimAtNode();
  testFollowAim();
  testAutopilot();
  testSteeringTuning();
  std::printf(g_failures ? "%d check(s) failed\n" : "aim stage tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
