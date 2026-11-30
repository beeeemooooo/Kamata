// The computer driver's stages of src/sim over the car record (pulse_stage.h, rev_band_stage.h, gap_stage.h, avoid_stage.h, chase_stage.h,
// catch_up_stage.h, look_ahead_stage.h): each stage must take every input
// from the field the table names and store every result in its field. The kernels (pulse.h, rev_band.h, gap_pick.h) are tested elsewhere; here the
// fields hold distinct values, so a stage that reads or writes the wrong field gives a different result from the kernel called by hand. The
// comparison with the game's own code is the V0 test.
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/avoid_stage.h"
#include "sim/catch_up_stage.h"
#include "sim/chase_stage.h"
#include "sim/gap_stage.h"
#include "sim/look_ahead_stage.h"
#include "sim/pulse_stage.h"
#include "sim/rev_band_stage.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

// The body of the car under test: the stages take it beside the car, and each test sets the words it needs (aCar resets it).
CarBody gBody{};

Car aCar() {
  gBody = CarBody{};
  Car car{};
  car.pulseMode = 0;
  car.pulseTarget = 8.0f;
  car.pulseValue = 1.5f;
  car.pulseSecondTarget = 6.0f;
  car.pulseSecondValue = 2.5f;
  car.pulseRemaining = 0.75f;
  car.pulseCooldown = 3.0f;
  car.pulseLengthWord = std::bit_cast<std::uint32_t>(1.5f);
  car.pulseRate = 4.0f;
  car.wheelCounts.wheelsDown = 4;
  car.node = 7;
  car.lateral = -2.0f;
  car.laneFraction = 0.5f;
  return car;
}

void testPulse() {
  for (const std::uint32_t mode : {0u, 1u}) {
    Car car = aCar();
    car.pulseMode = mode;
    const PulseState expected = updatePulse({8.0f, 1.5f, 6.0f, 2.5f, 0.75f, 3.0f}, {mode, 4, 1.0f / 60.0f, 1.5f, 4.0f});
    stepCarPulse(car, 1.0f / 60.0f);
    CHECK(car.pulseTarget == expected.targetA && car.pulseValue == expected.valueA && car.pulseSecondTarget == expected.targetB);
    CHECK(car.pulseSecondValue == expected.valueB && car.pulseRemaining == expected.remaining && car.pulseCooldown == expected.cooldown);
    CHECK(car.pulseLengthWord == std::bit_cast<std::uint32_t>(1.5f) && car.pulseRate == 4.0f && car.pulseMode == mode);  // not stored by this stage
  }
  // a pulse advances only with four wheels down
  Car car = aCar();
  car.wheelCounts.wheelsDown = 3;
  stepCarPulse(car, 1.0f / 60.0f);
  CHECK(car.pulseValue == 1.5f && car.pulseRemaining == 0.75f);
}

void testSetUp() {
  // kind 1: the pulse goes to the second target (the lane is not asked), and the car notes that it was planned
  int asked = 0;
  Car car = aCar();
  const PulseSetup before{{8.0f, 1.5f, 6.0f, 2.5f, 0.75f, 3.0f}, 0, 1.5f, 4.0f};
  const PulseSetupResult expected = setUpPulse(before, {1, {}, 0.5f, 1.0f / 60.0f});
  setUpCarPulse(car, 1, 1.0f / 60.0f, [&](std::int32_t) {
    ++asked;
    return LaneEntry{};
  });
  CHECK(asked == 0 && expected.planned);
  CHECK(car.pulseMode == expected.setup.mode && car.pulseTarget == expected.setup.state.targetA && car.pulseValue == expected.setup.state.valueA);
  CHECK(car.pulseSecondValue == expected.setup.state.valueB && car.pulseRemaining == expected.setup.state.remaining);
  CHECK(car.pulseLengthWord == std::bit_cast<std::uint32_t>(expected.setup.length) && car.pulseRate == expected.setup.rate && car.pulsePlanned == 1);
  CHECK(car.pulseSecondTarget == 6.0f && car.pulseCooldown == 3.0f);  // never stored

  // kind 0 on a car whose pulse runs in another mode asks for the lane of its node, with the car's lateral position
  Car back = aCar();
  back.pulseMode = 1;
  std::int32_t askedFor = -1;
  setUpCarPulse(back, 0, 1.0f / 60.0f, [&](std::int32_t node) {
    askedFor = node;
    return LaneEntry{1.0f, 8.0f, 9.0f};
  });
  const PulseSetupResult returned = setUpPulse({{8.0f, 1.5f, 6.0f, 2.5f, 0.75f, 3.0f}, 1, 1.5f, 4.0f}, {0, {-2.0f, 1.0f, 8.0f, 9.0f}, 0.5f, 1.0f / 60.0f});
  CHECK(askedFor == 7 && back.pulseMode == returned.setup.mode && back.pulseRate == returned.setup.rate);
  CHECK(back.pulsePlanned == (returned.planned ? 1u : 0u));

  // kind 0 on a car already in mode 0 does not ask for the lane
  asked = 0;
  Car stay = aCar();
  setUpCarPulse(stay, 0, 1.0f / 60.0f, [&](std::int32_t) {
    ++asked;
    return LaneEntry{};
  });
  CHECK(asked == 0);
}

void testRevBand() {
  Car car = aCar();
  gBody.carClass = 20;  // the band is for classes below 12: nothing changes, but the engine data is read
  car.padWord = 0x1234;
  car.revThreshold = 5000.0f;
  car.randomState = 77;
  int asked = 0;
  stepCarRevBand(car, gBody, {.carDrawDivisor = 65536.0f, .gameMode = 1, .frameCounter = 100}, [&](std::uint32_t) {
    ++asked;
    return EngineBand{9000.0f, 3000.0f};
  });
  CHECK(asked == 1 && car.padWord == 0x1234 && car.revThreshold == 5000.0f && car.randomState == 77);

  Car inBand = aCar();
  gBody.carClass = 2;
  inBand.revs = 9500.0f;
  inBand.padWord = 0x1234;
  inBand.revThreshold = 5000.0f;
  inBand.randomState = 77;
  const RevBandState expected = updateRevBand({0x1234, 5000.0f, 77}, {2, 1, 100, 9500.0f, 9000.0f, 3000.0f, 65536.0f});
  stepCarRevBand(inBand, gBody, {.carDrawDivisor = 65536.0f, .gameMode = 1, .frameCounter = 100}, [](std::uint32_t) { return EngineBand{9000.0f, 3000.0f}; });
  CHECK(inBand.padWord == expected.padWord && inBand.revThreshold == expected.threshold && inBand.randomState == expected.randomState);
}

void testGap() {
  const auto lane = [](std::int32_t) { return 0.0f; };
  const auto room = [](std::int32_t) { return NodeRoom{10.0f, 10.0f}; };  // negative and positive side
  Car car = aCar();
  car.carsInWay = 0;
  CHECK(!pickCarGap(car, lane, room));
  car.carsInWay = 3;  // more than the car keeps: nothing
  CHECK(!pickCarGap(car, lane, room));
  car.carsInWay = 2;
  car.inWayFirst = -4.0f;
  car.inWaySecond = 3.0f;
  car.roomLower = -9.0f;
  car.roomUpper = 9.0f;
  const float cars[2] = {-4.0f, 3.0f};
  const GapPick expected = pickGap(std::span<const float>(cars, 2), -9.0f, 9.0f, 0.0f, 10.0f, 10.0f);
  const std::optional<float> aim = pickCarGap(car, lane, room);
  CHECK(aim.has_value() == expected.found && (!aim || *aim == expected.aim));
  // the bounds and the positions come from their own fields
  car.roomUpper = 2.0f;
  const GapPick narrower = pickGap(std::span<const float>(cars, 2), -9.0f, 2.0f, 0.0f, 10.0f, 10.0f);
  const std::optional<float> narrowAim = pickCarGap(car, lane, room);
  CHECK(narrowAim.has_value() == narrower.found && (!narrowAim || *narrowAim == narrower.aim));
}

bool samePulse(const Car& a, const Car& b) {
  return a.pulseMode == b.pulseMode && a.pulseTarget == b.pulseTarget && a.pulseValue == b.pulseValue && a.pulseSecondTarget == b.pulseSecondTarget &&
         a.pulseSecondValue == b.pulseSecondValue && a.pulseRemaining == b.pulseRemaining && a.pulseCooldown == b.pulseCooldown &&
         a.pulseLengthWord == b.pulseLengthWord && a.pulseRate == b.pulseRate && a.pulsePlanned == b.pulsePlanned;
}

// A car with two cars ahead, one behind and room at its node; the cars it lists are told apart by their pointers.
Car anAvoidingCar() {
  Car car = aCar();
  car.node = 7;
  car.lateral = 0.0f;
  gBody.footprint[0].z = 5.0f;
  gBody.footprint[2].z = -5.0f;
  car.carsAhead[0] = 100;
  car.carsAhead[1] = 200;
  car.carsAhead[3] = 999;  // after the null one: never asked
  car.aheadGaps[0] = 10;
  car.aheadGaps[1] = 20;
  car.carsBehind[0] = 300;
  car.behindGaps[0] = 30;
  return car;
}

void testAvoid() {
  const AvoidGlobals globals{2.0f, 1.0f};  // told apart: with the scales swapped the cars behind would not narrow the room
  const auto room = [](std::int32_t node) {
    CHECK(node == 7);
    return NodeRoom{10.0f, 10.0f};
  };
  std::array<std::uint32_t, 4> asked{};
  std::size_t askedCount = 0;
  const auto neighbour = [&](std::uint32_t ref) {
    if (askedCount < asked.size()) asked[askedCount++] = ref;
    if (ref == 100) return NeighbourCar{0.0f, -20.0f, 4.0f};  // ahead and near enough: its lateral 4 bounds the right side at 1
    if (ref == 200) return NeighbourCar{0.0f, 0.0f, -4.0f};   // ahead and too near to count
    CHECK(ref == 300);
    return NeighbourCar{40.0f, 0.0f, -5.0f};  // behind: its lateral -5 bounds the left side at -2
  };
  // the gaps are from the footprint of the car; the first list uses the first scale and the second the second
  const Neighbour ahead[] = {{extentGap(5.0f, -5.0f, 0.0f, -20.0f, false), 10, 4.0f}, {extentGap(5.0f, -5.0f, 0.0f, 0.0f, false), 20, -4.0f}};
  const Neighbour behind[] = {{extentGap(5.0f, -5.0f, 40.0f, 0.0f, true), 30, -5.0f}};

  struct Scenario {
    float laneCenter, lateral;
    AvoidAction action;
  };
  for (const Scenario& s : {Scenario{0.0f, 0.0f, AvoidAction::None}, Scenario{5.0f, 0.0f, AvoidAction::HoldPosition}, Scenario{0.0f, 2.0f, AvoidAction::ReturnToCentre}}) {
    Car car = anAvoidingCar();
    car.lateral = s.lateral;
    car.pulseMode = 1;  // a running pulse asks for the lane when it returns
    asked = {};
    askedCount = 0;
    std::int32_t laneAsked = -1;
    const auto lane = [&](std::int32_t node) {
      laneAsked = node;
      return LaneEntry{s.laneCenter, 8.0f, 9.0f};
    };
    const AvoidResult expected = avoid({10.0f, 10.0f, s.lateral, s.laneCenter, 2.0f, 1.0f}, ahead, behind);
    CHECK(expected.action == s.action && expected.lowerBound == -2.0f && expected.upperBound == 1.0f);
    Car want = car;
    want.roomLower = expected.lowerBound;
    want.roomUpper = expected.upperBound;
    if (s.action == AvoidAction::HoldPosition) {
      want.pulseSecondTarget = expected.holdTarget;
      setUpCarPulse(want, 1, 1.0f / 60.0f, lane);
    } else if (s.action == AvoidAction::ReturnToCentre) {
      setUpCarPulse(want, 0, 1.0f / 60.0f, lane);
    }
    laneAsked = -1;
    const Car before = car;
    stepCarAvoid(car, gBody, globals, 1.0f / 60.0f, lane, room, neighbour);
    CHECK(car.roomLower == want.roomLower && car.roomUpper == want.roomUpper && samePulse(car, want));
    CHECK(askedCount == 3 && asked[0] == 100 && asked[1] == 200 && asked[2] == 300);
    CHECK(laneAsked == 7);
    CHECK(samePulse(car, before) == (s.action == AvoidAction::None));  // a pulse is set up exactly when the car re-aims
  }
}

// A car the chase acts on: a pulse is wanted, the nearest car behind is the leader's and the car is in the following class.
Car aChasingCar() {
  Car car = aCar();
  car.pulsePlanned = 0;
  car.pulseBlocked = 0;
  car.total = 5.0f;
  car.closing = -5.0f;
  gBody.carClass = kFollowingClass;
  gBody.variant = 2;
  car.carsBehind[0] = 777;
  car.behindGaps[0] = -100;
  car.lateral = 1.5f;
  car.brakeCounter = 0;
  car.speed = 50.0f;
  car.lap = 6;       // told apart from the place and the threshold
  car.standing = 3;
  return car;
}

void testChase() {
  const ChaseConstants globals{1.0f, 10.0f};
  const World world{.timeStep = 1.0f / 60.0f, .raceMode = kamata::core::RaceMode::Duel, .lapThreshold = 5, .leader = 777};
  const auto leader = [](std::uint32_t) { return LeaderCar{1.0f, 0.25f}; };
  int laneAsked = 0;
  const auto lane = [&](std::int32_t) {
    ++laneAsked;
    return LaneEntry{};
  };
  // runs the stage on `car` and the kernel by hand on `in` (the same facts, written out again), and compares what the result asks for
  const auto check = [&](Car car, const ChaseInputs& in, bool firstPulse, bool secondPulse, std::int32_t brakeCounter) {
    const ChaseResult expected = chase(in);
    CHECK(expected.firstPulse == firstPulse && expected.secondPulse == secondPulse && (expected.setBrakeCounter ? expected.brakeCounter : 0) == brakeCounter);
    Car want = car;
    if (expected.firstPulse) {
      want.pulseSecondTarget = 0.25f;
      setUpCarPulse(want, 1, 1.0f / 60.0f, lane);
    }
    if (expected.secondPulse) {
      want.pulseSecondTarget = 0.25f;
      setUpCarPulse(want, 1, 1.0f / 60.0f, lane);
    }
    if (expected.setBrakeCounter) want.brakeCounter = static_cast<std::uint32_t>(expected.brakeCounter);
    stepCarChase(car, gBody, globals, world, lane, leader);
    CHECK(samePulse(car, want) && car.brakeCounter == want.brakeCounter);
  };
  //                   mode planned blocked total thr  closing class  variant follows gap   lateral leaderLat brake speed near lap thr place
  const ChaseInputs base{kamata::core::RaceMode::Duel, false, false, 5.0f, 1.0f, -5.0f, kFollowingClass, 2, true, -100, 1.5f, 1.0f, 0, 50.0f, 10.0f, 6, 5, 3};
  laneAsked = 0;
  check(aChasingCar(), base, true, true, -60);  // both pulses; the lap and the place release the brake
  CHECK(laneAsked == 0);                        // a pulse toward another car never asks for the lane
  ChaseInputs held = base;
  held.lap = 1;
  Car heldCar = aChasingCar();
  heldCar.lap = 1;
  check(heldCar, held, true, true, 60);  // early in the race the brake is held while the cars are side by side
  ChaseInputs leading = base;
  leading.place = 1;
  Car leadingCar = aChasingCar();
  leadingCar.standing = 1;
  check(leadingCar, leading, true, true, 60);  // a leading place is not released

  // a pulse already planned, or blocked, stops everything (each alone)
  ChaseInputs planned = base;
  planned.pulsePlanned = true;
  Car plannedCar = aChasingCar();
  plannedCar.pulsePlanned = 1;
  check(plannedCar, planned, false, false, 0);
  ChaseInputs blocked = base;
  blocked.pulseBlocked = true;
  Car blockedCar = aChasingCar();
  blockedCar.pulseBlocked = 1;
  check(blockedCar, blocked, false, false, 0);

  // the variant class counts as the following one only with variant 0
  ChaseInputs variantOff = base;
  variantOff.carClass = kVariantClass;
  Car variantOffCar = aChasingCar();
  gBody.carClass = kVariantClass;
  check(variantOffCar, variantOff, true, false, 0);
  ChaseInputs variantOn = variantOff;
  variantOn.variant = 0;
  Car variantOnCar = variantOffCar;
  gBody.variant = 0;
  check(variantOnCar, variantOn, true, true, -60);

  // a race mode the chase does not run in: nothing changes, but the leader is looked at
  int looked = 0;
  Car idle = aChasingCar();
  stepCarChase(idle, gBody, globals, World{.timeStep = 1.0f / 60.0f, .raceMode = kamata::core::RaceMode::TimeAttack, .lapThreshold = 5, .leader = 777}, lane, [&](std::uint32_t ref) {
    CHECK(ref == 777);
    ++looked;
    return LeaderCar{1.0f, 0.25f};
  });
  CHECK(samePulse(idle, aChasingCar()) && idle.brakeCounter == 0 && looked == 1);
}

void testCatchUp() {
  struct Stored {
    int calls = 0;
    std::uint32_t player = 99;
    bool flagged = false;
  };
  // runs the stage on `car` and the kernel by hand on `in` (the same facts, written out again)
  const auto check = [](Car car, const CatchUpInputs& in, CatchUpMode mode, bool flagged) {
    gBody.player = 3;
    Stored stored;
    int scoreAsked = 0;
    const CatchUpResult expected = updateCatchUp(in);
    CHECK(expected.applies && expected.mode == mode && expected.flagged == flagged);
    stepCarCatchUp(car, gBody, CatchUpGlobals{in.raceMode, 555, in.lapThreshold},
                   [&](std::uint32_t ref) {
                     CHECK(ref == 555);
                     ++scoreAsked;
                     return in.leaderScore;
                   },
                   [&](std::uint32_t player, bool value) {
                     ++stored.calls;
                     stored.player = player;
                     stored.flagged = value;
                   });
    CHECK(car.driverMode == static_cast<std::uint32_t>(mode) && scoreAsked == 1);
    CHECK(stored.calls == 1 && stored.player == 3 && stored.flagged == flagged);
  };
  const auto aCatchingCar = [](CatchUpMode mode, std::int32_t score, std::uint32_t lap) {
    Car car = aCar();
    car.driverMode = static_cast<std::uint32_t>(mode);
    car.trackKey = static_cast<std::uint32_t>(score);
    gBody.catchUpLeadingLimit = 50;  // told apart from the trailing limit
    gBody.catchUpTrailingLimit = 20;
    gBody.carClass = kFirstFlaggedClass + 1;
    car.lap = lap;
    car.standing = 3;
    return car;
  };
  //                      mode score leader mode              lead trail class                  thr lap place
  const CatchUpInputs early{kamata::core::RaceMode::Duel, 10000, 0, CatchUpMode::None, 50, 20, kFirstFlaggedClass + 1, 5, 1, 3};
  check(aCatchingCar(CatchUpMode::None, 10000, 1), early, CatchUpMode::Leading, true);  // far ahead early in the race: leading, flagged
  CatchUpInputs late = early;
  late.lap = 6;
  check(aCatchingCar(CatchUpMode::None, 10000, 6), late, CatchUpMode::None, false);  // the late race clears it, and the flag with it
  CatchUpInputs near = early;
  near.score = 3000;  // 30 above: past the trailing limit, not the leading one
  check(aCatchingCar(CatchUpMode::None, 3000, 1), near, CatchUpMode::Close, false);
  CatchUpInputs behind = early;
  behind.mode = CatchUpMode::Leading;
  behind.score = 0;
  behind.leaderScore = 3000;  // 30 below: past the trailing limit
  check(aCatchingCar(CatchUpMode::Leading, 0, 1), behind, CatchUpMode::None, false);

  // a race mode that does not keep the state: the score is not asked, nothing is stored
  Car other = aCatchingCar(CatchUpMode::Close, 10000, 1);
  int scoreAsked = 0, stores = 0;
  stepCarCatchUp(other, gBody, CatchUpGlobals{kamata::core::RaceMode::FreeRun, 555, 5}, [&](std::uint32_t) {
    ++scoreAsked;
    return 0;
  }, [&](std::uint32_t, bool) { ++stores; });
  CHECK(other.driverMode == static_cast<std::uint32_t>(CatchUpMode::Close) && scoreAsked == 0 && stores == 0);
}

void testLookAhead() {
  const auto lane = [](std::int32_t i) { return LaneStep{0.05f * static_cast<float>(i % 7), 5.0f, 1.0f, 8.0f, 9.0f}; };
  const auto node = [](std::int32_t i) { return SegmentRecord{.angle = 0.04f * static_cast<float>(i % 5), .length = 6.0f, .taper = 0.5f}; };
  const float dt = 1.0f / 60.0f;
  float totals[2][2] = {};
  // the two tables are picked by the pulse's mode, the spread is the pulse's first value and the lateral position is the car's, the direction is the
  // game's (the car sits near the end of the ring: the walk wraps in one direction and not in the other); each result lands in its field
  for (const bool forward : {true, false}) {
    for (const std::uint32_t mode : {0u, 1u}) {
      Car car = aCar();
      car.speed = 30.0f;
      car.targetAngle = 0.3f;
      car.heading = 0.1f;
      car.node = 98;
      car.pulseMode = mode;
      car.pulseValue = -0.5f;  // negative: the first table uses the room on the left
      car.lateral = 2.0f;
      const Car before = car;
      const LookAheadInputs in{30.0f, 0.3f, 0.1f, forward, 98, 100, static_cast<std::int32_t>(mode), -0.5f, 2.0f, dt};
      const LookAheadResult expected = lookAhead(in, lane, node);
      CHECK(expected.total > 0.0f && expected.leftTurn != 0.0f);
      stepCarLookAhead(car, LookAheadGlobals{forward, 100}, dt, lane, node);
      CHECK(car.distance == expected.distance && car.leftTurn == expected.leftTurn && car.rightTurn == expected.rightTurn);
      CHECK(car.total == expected.total && car.largest == expected.largest && car.scaledTurn == expected.scaled);
      CHECK(car.pulseMode == before.pulseMode && car.pulseValue == before.pulseValue && car.targetAngle == before.targetAngle &&
            car.heading == before.heading && car.speed == before.speed && car.lateral == before.lateral && car.node == before.node);  // inputs are left alone
      totals[forward][mode] = car.total;
    }
  }
  CHECK(totals[1][0] != totals[1][1] && totals[0][0] != totals[0][1] && totals[1][0] != totals[0][0]);  // the table and the direction make a difference
}

}  // namespace

int main() {
  testPulse();
  testSetUp();
  testRevBand();
  testGap();
  testAvoid();
  testChase();
  testCatchUp();
  testLookAhead();
  std::printf(g_failures ? "%d check(s) failed\n" : "driver stage tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
