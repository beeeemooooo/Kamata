// The placement of the cars on the grid and the line-up (src/sim/car_placement.h, line_up.h): hand-worked values and the branches. The comparison with the
// game's own result is tests/v1/setup_first_tick.cpp.
#include <cstdio>
#include <memory>

#include "check.h"
#include "core/angle.h"
#include "core/atan.h"
#include "core/math_library.h"
#include "core/trig.h"
#include "sim/car_body.h"
#include "sim/car_placement.h"
#include "sim/line_up.h"

int g_failures = 0;

namespace {

using kamata::core::Vec4;
using namespace kamata::sim;

// A course of four nodes (lengths 10, 20, 30, 40, points on the x axis) and callees that answer a fixed height and find the node they are given.
struct FakeCallees {
  float height = 2.0f;
  std::int32_t segment = -1;  // what `locate` returns; -1: the node it is given
  int frames = 0;
  float heightAt(const Vec4&, std::int32_t) const { return height; }
  std::int32_t locate(const Vec4&, std::int32_t node, std::int32_t limit) const {
    CHECK(limit == 30);
    return segment >= 0 ? segment : node;
  }
  void slopeFrames(Car&) { ++frames; }
};
Vec4 pointAt(std::int32_t node) { return {10.0f * static_cast<float>(node), 1.0f * static_cast<float>(node), 0.0f, 1.0f}; }
std::int32_t lengthAt(std::int32_t node) { return 10 * (node + 1); }

StartGrid aGrid() {
  StartGrid grid{};
  grid.firstWord = 1, grid.secondWord = 2;  // the first slot starts on node 3
  grid.gaps[0] = 1, grid.gaps[1] = -2;      // slot 1 on node 4 (node 0 of 4), slot 2 on node 2
  grid.slots[0] = {1.0f, 2.0f, 0.5f};
  grid.slots[1] = {-3.0f, 4.0f, 3.0f};
  return grid;
}

Car aCar() { return Car{}; }

CarBody aBody() {
  CarBody body{};
  body.rideBias = 0.1f;
  body.footprint[1].z = 1.5f;
  body.rideScale = 16.0f;
  body.wheels[0].lift = 0.25f;
  return body;
}

void placesACarOnItsSlot() {
  Car car = aCar();
  FakeCallees callees;
  const PlacementWorld world{4, false, 1};
  CHECK(placeCar(car, aBody(), 0, aGrid(), world, kGamePlacementConstants, pointAt, lengthAt, callees));
  const float heading = 0.5f + kamata::core::kHalfPi;
  CHECK(car.angles.y == heading);  // inside the range: unchanged
  CHECK(car.carPosition.y == (2.0f + 0.1f) - 0.25f);
  CHECK(car.carPosition.x == 1.0f + kamata::core::gameSin(heading) * (1.5f + 0.2f));
  CHECK(car.carPosition.z == 2.0f - kamata::core::gameCos(heading) * (1.5f + 0.2f));
  CHECK(car.carPosition.w == 1.0f);
  CHECK(car.bodyPosition.x == car.carPosition.x * 16.0f && car.bodyPosition.w == 16.0f);
  CHECK(car.node == 3 && car.previousNode == 3);  // the node the fake finds is the one it was given: 1 + 2
  // the course runs back to node 2 (a step of -10 in x and -1 in y): a pitch of atan2(-1, 10)
  CHECK(car.angles.x == kamata::core::arctangent2(-1.0f, 10.0f, kamata::core::MathLibraryMode::Xopen).value);
  CHECK(callees.frames == 1);
  CHECK(car.travelled == 0);
}

void movesTheSlotOnByTheGaps() {
  Car car = aCar();
  FakeCallees callees;
  const PlacementWorld world{4, false, 0};
  CHECK(placeCar(car, aBody(), 1, aGrid(), world, kGamePlacementConstants, pointAt, lengthAt, callees));
  CHECK(car.node == 0);  // 1 + 2 + 1 = 4, which is node 0 of 4
  CHECK(car.angles.y == kamata::core::wrapOnce(3.0f + kamata::core::kHalfPi));  // 4.57 is above the bound
  CHECK(placeCar(car, aBody(), 2, aGrid(), world, kGamePlacementConstants, pointAt, lengthAt, callees));
  CHECK(car.node == 2);  // 1 + 2 + 1 - 2
}

void aCourseThatRunsForwardsTurnsTheCarAgain() {
  Car car = aCar();
  FakeCallees callees;
  const PlacementWorld world{4, true, 0};
  CHECK(placeCar(car, aBody(), 0, aGrid(), world, kGamePlacementConstants, pointAt, lengthAt, callees));
  const float first = 0.5f + kamata::core::kHalfPi;
  CHECK(car.angles.y == kamata::core::wrapOnce(first + kamata::core::kPi));
}

void theKeyWalksFromTheStartNode() {
  const PlacementWorld up{4, false, 1}, down{4, true, 1};
  Car car = aCar();
  FakeCallees callees;
  callees.segment = 3;
  CHECK(placeKey(car, up, kGamePlacementConstants, lengthAt, callees));
  CHECK(static_cast<std::int32_t>(car.lastKey) == -(20 + 30 + 40) && car.segmentKey == car.lastKey && car.node == 3 && car.travelled == 0);
  CHECK(placeKey(car, down, kGamePlacementConstants, lengthAt, callees));
  CHECK(static_cast<std::int32_t>(car.lastKey) == -(10 + 40));  // nodes 0 and 3
  callees.segment = 1;
  CHECK(placeKey(car, up, kGamePlacementConstants, lengthAt, callees));
  CHECK(static_cast<std::int32_t>(car.lastKey) == -20);  // the start node itself
  CHECK(placeKey(car, down, kGamePlacementConstants, lengthAt, callees));
  CHECK(static_cast<std::int32_t>(car.lastKey) == -(10 + 40 + 30 + 20));  // a car on the start node walks the whole ring
}

void refusesWhatTheOriginalWouldNeverFinish() {
  Car car = aCar();
  FakeCallees callees;
  CHECK(!placeCar(car, aBody(), 0, aGrid(), {0, false, 0}, kGamePlacementConstants, pointAt, lengthAt, callees));  // break 7
  CHECK(car.carPosition.x == 0.0f && callees.frames == 0);
  CHECK(!placeCar(car, aBody(), 14, aGrid(), {4, false, 0}, kGamePlacementConstants, pointAt, lengthAt, callees));
  callees.segment = 9;
  CHECK(!placeKey(car, {4, false, 1}, kGamePlacementConstants, lengthAt, callees));  // a segment outside the course
  callees.segment = 2;
  CHECK(!placeKey(car, {4, false, 7}, kGamePlacementConstants, lengthAt, callees));  // a start node outside it
  callees.segment = 7;
  CHECK(!placeCar(car, aBody(), 0, aGrid(), {4, false, 0}, kGamePlacementConstants, pointAt, lengthAt, callees));  // a segment the walk returns outside the course
}

Race raceWith(std::int32_t cars) {
  Race race{};
  race.carCount = cars;
  return race;
}

void theLineUpChoosesTheListsByMode() {
  Race race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::Demo, 0, 10}));  // the demo: ten cars, all the computer's
  CHECK(race.carCount == 10 && race.playerCount == 0 && race.computerCount == 10);
  CHECK(race.allCars[9] == 10 && race.computerList[0] == 1 && race.computerList[9] == 10);
  race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::Duel, 2, 0}));
  CHECK(race.carCount == 2 && race.playerCount == 1 && race.computerCount == 1 && race.playerList[0] == 1 && race.computerList[0] == 2);
  race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::Duel, 4, 0}));  // from a course word of 4, the same as Pac-Man
  CHECK(race.carCount == 5 && race.computerCount == 4 && race.computerList[3] == 5);
  race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::PacMan, 0, 0}));
  CHECK(race.carCount == 5 && race.playerCount == 1 && race.computerCount == 4);
  race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::TwoPlayers, 0, 0}));  // two players against nobody, or against four
  CHECK(race.carCount == 2 && race.playerCount == 2 && race.computerCount == 0 && race.playerList[1] == 2);
  race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::TwoPlayers, 3, 0}));
  CHECK(race.carCount == 6 && race.playerCount == 2 && race.computerCount == 4 && race.computerList[0] == 3 && race.computerList[3] == 6);
  race = raceWith(3);
  CHECK(lineUp(race, {kamata::core::RaceMode::TimeAttack, 0, 0}));  // the count stays
  CHECK(race.carCount == 3 && race.playerCount == 1 && race.computerCount == 0 && race.allCars[2] == 3);
  race = raceWith(3);
  CHECK(lineUp(race, {kamata::core::RaceMode::GrandPrix, 0, 0}));  // one player and thirteen
  CHECK(race.carCount == 14 && race.playerCount == 1 && race.computerCount == 13 && race.computerList[12] == 14);
  race = raceWith(105);
  CHECK(lineUp(race, {kamata::core::RaceMode::NinetyNineTrial, 0, 0}));  // a count of 100 or more is reduced by 100
  CHECK(race.carCount == 5 && race.computerCount == 4);
}

void theLineUpRefusesACountBeyondTheLists() {
  Race race = raceWith(0);
  CHECK(!lineUp(race, {kamata::core::RaceMode::Demo, 0, 15}));
  CHECK(race.carCount == 0 && race.allCars[0] == 0);  // the race is as it was
  race = raceWith(0);
  CHECK(!lineUp(race, {kamata::core::RaceMode::Demo, 0, -1}));
  race = raceWith(120);
  CHECK(!lineUp(race, {kamata::core::RaceMode::GrandPrix, 0, 0}));  // 120 - 100 = 20 cars
}

// The contract that makes the pool slot the car's number (simstate.md 7.14): in every mode the players take the first slots and the computer cars the slots after
// them, in order; `SimData::carBodies` is indexed by it, by the loader and by the set-up alike.
void theListsNameTheCarsInPoolOrder() {
  int checked = 0;
  for (const kamata::core::RaceMode mode : {kamata::core::RaceMode::GrandPrix, kamata::core::RaceMode::Duel, kamata::core::RaceMode::NinetyNineTrial, kamata::core::RaceMode::PacMan, kamata::core::RaceMode::TwoPlayers, kamata::core::RaceMode::Demo}) {
    for (const std::int32_t classWord : {1, 3, 4}) {
      Race race = raceWith(0);
      if (!lineUp(race, {mode, classWord, 10})) continue;
      ++checked;
      for (std::int32_t i = 0; i < race.playerCount; ++i) CHECK(race.playerList[static_cast<std::size_t>(i)] == poolCarRef(static_cast<std::size_t>(i)));
      for (std::int32_t i = 0; i < race.computerCount; ++i) CHECK(race.computerList[static_cast<std::size_t>(i)] == poolCarRef(static_cast<std::size_t>(race.playerCount + i)));
    }
  }
  CHECK(checked >= 10);
}

void theRolesNameEachCar() {
  Race race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::GrandPrix, 0, 0}));
  race.carCount = 4, race.computerCount = 3;
  auto cars = std::make_unique<std::array<CarBody, kMaxRaceCars>>();  // the bodies of the pool's cars
  const auto bodyAt = [&](std::uint32_t ref) -> CarBody& { return (*cars)[ref - 1]; };
  CHECK(assignRoles(race, kamata::core::RaceMode::GrandPrix, bodyAt));
  CHECK((*cars)[0].variant == 0 && (*cars)[0].playerFlag == 0);
  CHECK((*cars)[1].variant == 0 && (*cars)[1].playerFlag == 1);  // the first computer car sits at index 1 of the pool and 0 of its list
  CHECK((*cars)[3].variant == 2 && (*cars)[3].playerFlag == 1);
  for (std::uint32_t i = 0; i < 4; ++i) CHECK((*cars)[i].carNumber == i);
  Race none = race;
  none.computerList[1] = 0;  // a ref of no car stops the roles before any is written
  (*cars)[0].variant = 7;
  CHECK(!assignRoles(none, kamata::core::RaceMode::GrandPrix, bodyAt) && (*cars)[0].variant == 7);
  // mode 6 has two players, mode 8 none
  race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::TwoPlayers, 3, 0}));
  CHECK(assignRoles(race, kamata::core::RaceMode::TwoPlayers, bodyAt));
  CHECK((*cars)[1].variant == 1 && (*cars)[1].playerFlag == 0 && (*cars)[2].variant == 0 && (*cars)[2].playerFlag == 1);
  race = raceWith(0);
  CHECK(lineUp(race, {kamata::core::RaceMode::Demo, 0, 10}));
  for (CarBody& body : *cars) body = CarBody{};
  CHECK(assignRoles(race, kamata::core::RaceMode::Demo, bodyAt));
  CHECK((*cars)[0].variant == 0 && (*cars)[0].playerFlag == 1 && (*cars)[9].variant == 9 && (*cars)[9].carNumber == 9);
}

}  // namespace

int main() {
  placesACarOnItsSlot();
  movesTheSlotOnByTheGaps();
  aCourseThatRunsForwardsTurnsTheCarAgain();
  theKeyWalksFromTheStartNode();
  refusesWhatTheOriginalWouldNeverFinish();
  theLineUpChoosesTheListsByMode();
  theLineUpRefusesACountBeyondTheLists();
  theListsNameTheCarsInPoolOrder();
  theRolesNameEachCar();
  if (g_failures == 0) std::printf("car placement: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
