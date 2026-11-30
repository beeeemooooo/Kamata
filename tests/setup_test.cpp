// The set-up's own decisions (src/sim/computer_plan.h, car_creation.h, race_setup.h `raceTimeLimit`, setup.h): hand-worked from the listing of 0x213D58, 0x219FF8 and
// 0x21A150 (docs/research/game-index/all.txt), for the branches the two recordings do not reach (the other modes, the lowered model, the refusals). The whole
// set-up against the game's own state is `v1_setup_first_tick` (tests/v1/setup_first_tick.cpp).
#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "sim/car_body.h"
#include "sim/car_creation.h"
#include "sim/events.h"
#include "sim/computer_plan.h"
#include "sim/race_mode_rules.h"
#include "sim/race_setup.h"
#include "sim/random.h"
#include "sim/setup.h"
#include "sim/sim_fault.h"

int g_failures = 0;

namespace {

using namespace kamata::sim;

// A source of draws that returns the scripted values and counts them.
struct Script {
  std::vector<std::uint32_t> values;
  std::size_t used = 0;
  std::uint32_t operator()() { return values.at(used++); }
};

bool placed(const ComputerPlan& plan, std::initializer_list<ComputerPlace> expected) {
  if (plan.count != static_cast<std::int32_t>(expected.size())) return false;
  std::size_t i = 0;
  for (const ComputerPlace& e : expected) {
    if (plan.places[i].specIndex != e.specIndex || plan.places[i].slot != e.slot) return false;
    ++i;
  }
  return true;
}

void theOpponentsOfMostModesAreTheClassesInOrderOnTheLastSlots() {
  Script none;
  CHECK(placed(planComputers(kamata::core::RaceMode::GrandPrix, 0, 1, 3, none), {{0, 10}, {1, 11}, {2, 12}}));  // 14 - 3 - 1 + i
  CHECK(placed(planComputers(kamata::core::RaceMode::Demo, 0, 0, 2, none), {{0, 11}, {1, 12}}));           // a race with no player counts one
  CHECK(placed(planComputers(kamata::core::RaceMode::NinetyNineTrial, 7, 1, 1, none), {{0, 12}}));
  CHECK(planComputers(kamata::core::RaceMode::GrandPrix, 0, 1, 0, none).count == 0);
  CHECK(planComputers(kamata::core::RaceMode::GrandPrix, 0, 1, 14, none).count == 0);  // beyond the pool's room: nothing
  CHECK(none.used == 0);
}

void modeOneTakesOneOpponentUnlessTheCourseWordIsFour() {
  Script none;
  CHECK(placed(planComputers(kamata::core::RaceMode::Duel, 2, 1, 1, none), {{2, 12}}));  // the class is the course word, slot 14 - computers - players
  CHECK(placed(planComputers(kamata::core::RaceMode::Duel, 5, 1, 4, none), {{5, 9}}));   // one car whatever the count says (the original's quirk)
  CHECK(placed(planComputers(kamata::core::RaceMode::Duel, 4, 1, 4, none), {{4, 9}, {5, 10}, {6, 11}, {7, 12}}));
  CHECK(none.used == 0);
}

void modeFiveShufflesTheFourSlotsWithEightDraws() {
  Script script{{4, 1, 2, 3, 1, 1, 0, 7}};  // the low two bits are (0, 1), (2, 3), (1, 1), (0, 3)
  const ComputerPlan plan = planComputers(kamata::core::RaceMode::PacMan, 0, 1, 4, script);
  CHECK(script.used == 8);
  // [9 10 11 12] -> swap 0,1: [10 9 11 12] -> swap 2,3: [10 9 12 11] -> same index: no swap -> swap 0,3: [11 9 12 10]
  CHECK(placed(plan, {{8, 11}, {9, 9}, {10, 12}, {11, 10}}));
  Script again{{0, 0, 0, 0, 0, 0, 0, 0}};
  CHECK(planComputers(kamata::core::RaceMode::PacMan, 0, 1, 0, again).count == 0 && again.used == 8);  // the shuffle is drawn even when no car is made
}

void modeSixTakesFourClassesForTheCourse() {
  Script none;
  CHECK(placed(planComputers(kamata::core::RaceMode::TwoPlayers, 2, 2, 4, none), {{4, 8}, {5, 9}, {6, 10}, {7, 11}}));
  CHECK(placed(planComputers(kamata::core::RaceMode::TwoPlayers, 1, 2, 2, none), {{0, 10}, {1, 11}}));
}

void theTimeLimitFollowsTheJumpTableOfTheOriginal() {
  CHECK(raceTimeLimit(kamata::core::RaceMode::GrandPrix, 0, 9) == kTenMinutesLimit && raceTimeLimit(kamata::core::RaceMode::GrandPrix, 2, 9) == 540);
  CHECK(raceTimeFromTable(kamata::core::RaceMode::GrandPrix, 2) && raceTimeFromTable(kamata::core::RaceMode::NinetyNineTrial, 0) && raceTimeFromTable(kamata::core::RaceMode::PacMan, 2));   // 0x213D58 takes byte 0 and counts bonusIndex up to 1
  CHECK(!raceTimeFromTable(kamata::core::RaceMode::GrandPrix, 0) && !raceTimeFromTable(kamata::core::RaceMode::Duel, 2) && !raceTimeFromTable(kamata::core::RaceMode::TimeAttack, 2) && !raceTimeFromTable(kamata::core::RaceMode::PacMan, 4));
  CHECK(raceTimeLimit(kamata::core::RaceMode::PacMan, 2, 3) == 180 && raceTimeLimit(kamata::core::RaceMode::PacMan, 1, 3) == kTenMinutesLimit);
  CHECK(raceTimeLimit(kamata::core::RaceMode::Duel, 2, 9) == kTenMinutesLimit && raceTimeLimit(kamata::core::RaceMode::TimeAttack, 0, 9) == kTenMinutesLimit);
  CHECK(raceTimeLimit(kamata::core::RaceMode::NinetyNineTrial, 0, 2) == 120);
  CHECK(raceTimeLimit(kamata::core::RaceMode::TwoPlayers, 0, 9) == kThirtyMinutesLimit);
  CHECK(raceTimeLimit(kamata::core::RaceMode::FreeRun, 0, 9) == kNoLimit && raceTimeLimit(kamata::core::RaceMode::Demo, 0, 9) == kNoLimit);
}

void theSlipstreamFollowsTheHubWordAndModeSixTakesTheSecond() {
  CHECK(slipstreamStrengthFor(kamata::core::RaceMode::GrandPrix, 0, 0.18f, 0.3f, 0.6f) == 0.18f && slipstreamStrengthFor(kamata::core::RaceMode::GrandPrix, 1, 0.18f, 0.3f, 0.6f) == 0.3f);
  CHECK(slipstreamStrengthFor(kamata::core::RaceMode::Demo, 2, 0.18f, 0.3f, 0.6f) == 0.6f && slipstreamStrengthFor(kamata::core::RaceMode::Demo, -1, 0.18f, 0.3f, 0.6f) == 0.6f);
  CHECK(slipstreamStrengthFor(kamata::core::RaceMode::TwoPlayers, 0, 0.18f, 0.3f, 0.6f) == 0.3f && slipstreamStrengthFor(kamata::core::RaceMode::TwoPlayers, 5, 0.18f, 0.3f, 0.6f) == 0.3f);
}

// Every slot of the pool has a body of its own (its mass tells the slots apart: 1000 plus the slot), made as the loader makes it: a player's from the specification
// of its own record, a computer car's from the class of its slot.
struct Fixture {
  std::unique_ptr<SimData> data = std::make_unique<SimData>();
  CarModel model{};
  CreationConstants constants{0.25f, 0.5f, 1.5f, 3000.0f};
  Fixture() {
    model.travelFirst = model.travelSecond = 0.1f;
    model.liftFront = 0.75f;
    model.liftRear = 1.0f;
    for (int i = 0; i < 4; ++i) model.anchors[i] = {i < 2 ? 1.0f : -1.0f, 0.0f, i < 2 ? -1.0f : 1.0f, 1.0f};
    for (std::size_t k = 0; k < data->specs.size(); ++k) data->specs[k].wheelSize = 0.5f, data->specs[k].mass = 1000.0f + static_cast<float>(k);
    for (EngineData& engine : data->engines) engine.idle = 800.0f;
    data->constants.streamDrawDivisor = 65536.0f;
    data->lineUp[3] = {111, 222};
  }
  // The body of car `index` as a player's (class `carClass`, the second player's specification when `index` is 1) or a computer's (the class `specIndex`).
  CarBody player(std::int32_t index, std::int32_t carClass, std::uint32_t manual) const {
    const std::size_t spec = kClassSpecCount + static_cast<std::size_t>(index);
    return makePlayerBody({index, carClass, specRef(spec)}, model, data->specs[spec], constants, manual);
  }
  CarBody computer(std::int32_t index, std::int32_t carClass, std::int32_t specIndex, kamata::core::RaceMode mode) const {
    return makeComputerBody({index, carClass, specRef(static_cast<std::size_t>(specIndex))}, model, data->specs[static_cast<std::size_t>(specIndex)], constants, mode,
                            [this, specIndex] { return data->lineUp[static_cast<std::size_t>(specIndex)]; });
  }
};

void thePlayersWheelsOfTheLoweredModelSitLowerByTheirOwnWord() {
  Fixture f;
  auto car = std::make_unique<Car>();
  RandomStream stream{1234u, 65536.0f};
  const auto place = [](Car&, const CarBody&, std::int32_t) { return true; };
  const auto bits = [](std::int32_t node) { return static_cast<std::uint32_t>(node) + 5u; };
  const CarBody body = f.player(1, kLoweredCarClass, 1u);
  CHECK(body.carClass == 14u && body.player == 1u && body.manual == 1u && body.corneringTuning == specRef(kClassSpecCount + 1) && body.spec == specRef(kClassSpecCount + 1));
  f.data->carBodies[1] = body;
  CHECK(createPlayerCar(*car, {1, 13}, body, f.model, stream, place, bits));
  CHECK(body.wheels[0].lift == 0.75f - 0.25f && body.wheels[3].lift == 1.0f - 0.25f);  // the lowered model's lift is the body's, by the player's word
  CHECK(car->wheels[0].suspension.travel == 0.1f && car->wheels[0].suspension.previousTravel == 0.1f);  // the model's travel, not the body's (the wheel size is added to that)
  CHECK(car->padWord == 1u && car->progressBoost == 1.0f && car->nodeBits == 5u);
  CHECK(car->randomState == nextRandom(1234u).value && stream.state == nextRandom(1234u).state);  // one draw of the first stream seeds the car's own
  // the springs follow the body's mass: a car built from the body of the other slot (a lighter one) has other springs
  auto other = std::make_unique<Car>();
  RandomStream again{1234u, 65536.0f};
  const CarBody lighter = f.player(0, 2, 0u);
  f.data->carBodies[0] = lighter;
  CHECK(createPlayerCar(*other, {0, 13}, lighter, f.model, again, place, bits));
  CHECK(lighter.wheels[0].lift == 0.75f);
  CHECK(lighter.mass == 1000.0f + static_cast<float>(kClassSpecCount) && body.mass == lighter.mass + 1.0f);
  CHECK(body.wheels[0].springRate > lighter.wheels[0].springRate);
  CHECK(!createPlayerCar(*other, {0, 13}, lighter, f.model, again, [](Car&, const CarBody&, std::int32_t) { return false; }, bits));
}

void aComputerCarStartsItsPulseAndItsExcursionAndDrawsTwiceFromItsOwnStream() {
  Fixture f;
  auto car = std::make_unique<Car>();
  RandomStream second{777u, 65536.0f};
  Race race{};
  race.raceMode = 0;
  const auto place = [](Car& c, const CarBody&, std::int32_t) {
    c.angles.y = 3.0f;
    c.laneFraction = 0.5f;
    c.node = 9;
    return true;
  };
  const auto bits = [](std::int32_t node) { return static_cast<std::uint32_t>(node); };
  const CarBody body = f.computer(4, kLoweredCarClass, 3, raceModeOf(race));
  CHECK(body.launchTuning == specRef(3) && body.catchUpLeadingLimit == 0 && body.catchUpTrailingLimit == 0);  // mode 0 does not take the line-up table
  CHECK(createComputerCar(*car, {4, 7}, body, f.model, *f.data, race, f.constants, second, place, bits));
  CHECK(body.wheels[0].lift == 0.75f - 0.5f);  // the computer's own word
  const RandomStep seedDraw = nextRandom(777u);
  CHECK(car->launchRemaining == f.data->specs[3].aiFactor && second.state == seedDraw.state);
  CHECK(car->pulseMode == 1 && car->pulseSecondTarget == 0.5f && car->pulseSecondValue == 0.5f && car->nodeBits == 9u);
  CHECK(car->excursionTotal == 3.0f + 1.5f - kamata::core::kTwoPi);  // above pi: one turn less
  const RandomStep first = nextRandom(seedDraw.value);
  const RandomStep next = nextRandom(first.state);
  const float cooldown = static_cast<float>(first.value) / 65536.0f * 3.0f + 5.0f + 7.0f * 10.0f / 14.0f;  // slot 7 of mode 0
  CHECK(car->pulseCooldown == cooldown);
  CHECK(car->revThreshold == 800.0f + static_cast<float>(next.value) / 65536.0f * 3000.0f);
  CHECK(car->randomState == next.state && car->progressBoost == 1.0f);
  race.raceMode = 1;  // the line-up table is read in the modes 1 and 5, and the slot spreads the cooldown only in mode 0
  RandomStream third{777u, 65536.0f};
  auto limited = std::make_unique<Car>();
  const CarBody limitedBody = f.computer(4, 2, 3, raceModeOf(race));
  CHECK(limitedBody.catchUpLeadingLimit == 111 && limitedBody.catchUpTrailingLimit == 222);
  CHECK(createComputerCar(*limited, {4, 7}, limitedBody, f.model, *f.data, race, f.constants, third, place, bits));
  CHECK(limited->pulseCooldown == static_cast<float>(first.value) / 65536.0f * 3.0f + 5.0f);
}

void aSetUpOfACourseWithNoNodesIsRefusedWithItsReason() {
  Fixture f;
  auto state = std::make_unique<SimState>();
  bool refused = false;
  try {
    Events setUpEvents;   // the refusal is the check: the set-up's sound requests are not read
    setup(*state, *f.data, RaceConfig{}, 1, setUpEvents);
  } catch (const SimFault& fault) {
    refused = std::string(fault.what()).find("no nodes") != std::string::npos;
  }
  CHECK(refused);
}

}  // namespace

int main() {
  theOpponentsOfMostModesAreTheClassesInOrderOnTheLastSlots();
  modeOneTakesOneOpponentUnlessTheCourseWordIsFour();
  modeFiveShufflesTheFourSlotsWithEightDraws();
  modeSixTakesFourClassesForTheCourse();
  theTimeLimitFollowsTheJumpTableOfTheOriginal();
  theSlipstreamFollowsTheHubWordAndModeSixTakesTheSecond();
  thePlayersWheelsOfTheLoweredModelSitLowerByTheirOwnWord();
  aComputerCarStartsItsPulseAndItsExcursionAndDrawsTwiceFromItsOwnStream();
  aSetUpOfACourseWithNoNodesIsRefusedWithItsReason();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("set-up tests passed\n");
  return 0;
}
