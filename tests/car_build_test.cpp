// The car build (src/sim/car_build.h, car_physics.h, sim_data.h): hand-worked values and the branches. The comparison with the game's own code is the V0
// test (tests/v1/v0_ports.cpp).
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>

#include "check.h"
#include "sim/car_body.h"
#include "sim/car_build.h"
#include "sim/car_physics.h"
#include "sim/race_mode_rules.h"
#include "sim/sim_data.h"

int g_failures = 0;

namespace {

using kamata::core::Vec4;
using namespace kamata::sim;

CarModel aModel() {
  CarModel model{};
  model.sideFirst = -0.8f;
  model.sideSecond = 0.8f;
  model.cornerHeight = 0.5f;
  model.reachRear = -2.0f;
  model.reachFront = 2.5f;
  // the rear pair first: the build swaps the pairs so that the pair with the larger z is the front (wheels 0 and 1)
  model.anchors[0] = {-0.7f, 0.3f, -1.5f, 1.0f};
  model.anchors[1] = {0.7f, 0.3f, -1.5f, 1.0f};
  model.anchors[2] = {-0.7f, 0.3f, 1.4f, 1.0f};
  model.anchors[3] = {0.7f, 0.3f, 1.4f, 1.0f};
  model.liftFront = 0.1f;
  model.liftRear = 0.2f;
  model.travelFirst = 0.25f;
  model.travelSecond = 0.15f;
  return model;
}

void thePairsAreSwappedAndTheTravelIsTheSmaller() {
  const BuiltCar built = buildCarGeometry(aModel(), kGameCarBuildConstants, 3);
  CHECK(built.index == 3);
  CHECK(std::fabs(built.centreOffset.z - 0.7f) < 1e-6f);                       // half the first (front) mount's z
  CHECK(built.centreOffset.y == kGameCarBuildConstants.rideBias && built.centreOffset.w == 1.0f && built.centreOffset.x == 0.0f);
  CHECK(built.wheels[0].travel == 0.15f && built.wheels[3].travel == 0.15f);
  CHECK(std::fabs(built.wheels[0].mount.z - 0.7f) < 1e-6f && std::fabs(built.wheels[2].mount.z - (-1.5f - 0.7f)) < 1e-6f);
  CHECK(built.wheels[0].mount.w == 1.0f);
  CHECK(std::fabs(built.wheels[0].anchor.y - (built.wheels[0].mount.y + 0.15f)) < 1e-6f && built.wheels[0].anchor.w == 1.0f);
}

void theCornersAndWheelPointsDifferByTheRearInset() {
  const BuiltCar built = buildCarGeometry(aModel(), kGameCarBuildConstants, 0);
  const Vec4 offset = built.centreOffset;
  CHECK(std::fabs(built.wheels[0].footprint.x - (-0.8f - offset.x)) < 1e-6f && std::fabs(built.wheels[1].footprint.x - (0.8f - offset.x)) < 1e-6f);
  CHECK(std::fabs(built.wheels[0].footprint.z - (2.5f - offset.z)) < 1e-6f && std::fabs(built.wheels[2].footprint.z - (-2.0f - offset.z)) < 1e-6f);
  CHECK(std::fabs(built.wheels[2].wheelPoint.z - (-2.0f - 0.35f - offset.z)) < 1e-6f && std::fabs(built.wheels[0].wheelPoint.z - (2.5f - offset.z)) < 1e-6f);
  CHECK(built.wheels[0].footprint.w == 1.0f && built.wheels[3].wheelPoint.w == 1.0f);
  CHECK(built.wheels[0].lift == 0.1f && built.wheels[1].lift == 0.1f && built.wheels[2].lift == 0.2f && built.wheels[3].lift == 0.2f);
}

void aSmallSpreadInputBecomesAUnit() {
  CarModel model = aModel();
  model.anchors[2] = {0.05f, 0.3f, 1.4f, 1.0f};   // wheel 0 after the swap: |x| < 0.1
  model.anchors[3] = {-0.05f, 0.3f, 1.4f, 1.0f};  // wheel 1
  const BuiltCar built = buildCarGeometry(model, kGameCarBuildConstants, 0);
  CHECK(built.wheels[0].spreadInput.x == 1.0f - built.centreOffset.x);
  CHECK(built.wheels[1].spreadInput.x == -1.0f - built.centreOffset.x);
  CHECK(built.wheels[2].spreadInput.x != 1.0f);  // a large one stays
}

void theBuiltCarIsStoredInTheRecord() {
  Car car{};
  CarBody body{};
  const BuiltCar built = buildCarGeometry(aModel(), kGameCarBuildConstants, 5);
  applyBuiltCar(car, built);
  applyBuiltBody(body, built);
  CHECK(body.player == 5 && body.rideScale == 16.0f && body.rideBias == kGameCarBuildConstants.rideBias);
  CHECK(body.footprint[0].w == 1.0f && body.wheelPoints[3].w == 1.0f && body.footprint[2].z == built.wheels[2].footprint.z);
  CHECK(car.wheels[1].suspension.travel == 0.15f);
  CHECK(body.wheels[1].travelMax == 0.15f && body.wheels[1].mount.y == built.wheels[1].mount.y && body.wheels[2].lift == 0.2f);  // the model's travel, before the wheel size
  CHECK(car.carMatrix.row[0].x == 1.0f && car.frameRotation.row[3].w == 1.0f);
}

void thePhysicsFollowsTheSpecification() {
  Car car{};
  const BuiltCar built = buildCarGeometry(aModel(), kGameCarBuildConstants, 0);
  applyBuiltCar(car, built);
  CarSpec spec{};
  spec.mass = 1000.0f;
  spec.wheelSize = 0.5f;
  spec.damperRisingBase = 3.0f;
  spec.damperFallingBase = 6.0f;
  RandomStream stream{1u, 65536.0f};
  CarBody body{};
  applyBuiltBody(body, built);
  applyBodyPhysics(body, spec, 7, kGameCarPhysicsConstants, modelTravel(built), [](std::uint32_t ref) { return ref + 0x100; },
                   [](std::uint32_t ref) { return ref + 0x200; });
  setCarPhysics(car, modelTravel(built), stream);
  const WheelBodies once = body.wheels;
  applyWheelSuspension(body.wheels, body.mass, spec, kGameCarPhysicsConstants, modelTravel(built));  // from its inputs: running it again changes nothing
  CHECK(std::memcmp(&once, &body.wheels, sizeof once) == 0);
  CHECK(body.mass == 1000.0f && body.inertia.x == 0.00125f && body.inertia.y == 0.002f && body.inertia.z == 0.002f && body.inertia.w == 0.0f);
  CHECK(body.spec == 7 && body.handling == 0x107 && body.engineData == 0x207);
  const WheelSuspension& s = car.wheels[0].suspension;
  CHECK(s.previousTravel == 0.15f && s.travel == 0.15f);  // the state half starts from the model's travel, not the body's (the wheel size is added to that)
  const WheelBody& w = body.wheels[0];
  CHECK(w.travelMax == 0.65f && w.leverRatio == 10.0f && w.mount.z == built.wheels[0].mount.z);
  CHECK(w.damperRising == 3.0f * 9.8f / 0.3f && w.damperFalling == 6.0f * 9.8f / 0.3f);
  CHECK(body.limitSide == 1000.0f * 9.8f && body.limitAlong == body.limitSide);
  CHECK(body.wheels[0].springRate == body.wheels[1].springRate && body.wheels[2].springRate == body.wheels[3].springRate);
  // each pair takes the share of the weight that the other pair's z gives it, in the original's order of operations (the V0 test compares the values)
  CHECK(body.wheels[0].springRate > 0.0f && body.wheels[2].springRate > 0.0f);
  CHECK(car.randomState == (1u * 0x41C64E6Du + 0x3039u) >> 16);  // one draw of the stream
}

void aComputerCarKeepsItsSpecificationAndTheLineUpInTwoModes() {
  const auto lineUpOf = [] { return LineUpLimits{102, 202}; };
  for (const kamata::core::RaceMode mode : {kamata::core::RaceMode::GrandPrix, kamata::core::RaceMode::Duel, kamata::core::RaceMode::PacMan, kamata::core::RaceMode::FreeRun}) {
    CarBody body{};
    keepAiSpec(body, specRef(2), mode, lineUpOf);
    CHECK(body.launchTuning == 3);
    const bool lineUp = kamata::sim::racesNamedOpponents(mode);
    CHECK(body.catchUpLeadingLimit == (lineUp ? 102 : 0) && body.catchUpTrailingLimit == (lineUp ? 202 : 0));
  }
  CarBody player{};
  keepPlayerSpec(player, 17);
  CHECK(player.corneringTuning == 17);
}

void theHandlingIsScaledOnceByTheLoader() {
  Handling handling{};
  handling.speedCap = 2.0f;
  std::uint32_t scaled = 0;
  scaleHandling(handling, scaled, kGameCarPhysicsConstants);
  CHECK(scaled == 1 && handling.speedCap == 2.0f * kGameCarPhysicsConstants.handlingScale);
  scaleHandling(handling, scaled, kGameCarPhysicsConstants);
  CHECK(handling.speedCap == 2.0f * kGameCarPhysicsConstants.handlingScale);  // not twice
  SimData data{};
  data.handlings[3].speedCap = 7.0f;
  CHECK(isSpecRef(specPartRef(specRef(3), SpecPart::Handling)) && !isSpecRef(0) && !isSpecRef(specRef(kSpecCount)) && handlingOf(data, specPartRef(specRef(3), SpecPart::Handling)).speedCap == 7.0f);
  CHECK(partOfRef(specPartRef(specRef(4), SpecPart::Engine)) == SpecPart::Engine && specRefOfPart(specPartRef(specRef(4), SpecPart::Engine)) == specRef(4));
}

}  // namespace

int main() {
  thePairsAreSwappedAndTheTravelIsTheSmaller();
  theCornersAndWheelPointsDifferByTheRearInset();
  aSmallSpreadInputBecomesAUnit();
  theBuiltCarIsStoredInTheRecord();
  thePhysicsFollowsTheSpecification();
  aComputerCarKeepsItsSpecificationAndTheLineUpInTwoModes();
  theHandlingIsScaledOnceByTheLoader();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("car build tests passed\n");
  return 0;
}
