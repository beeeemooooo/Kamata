// The small functions of the race set-up (src/sim/race_setup.h): hand-worked values and the branches. The comparison with the game's own code is the V0
// test (tests/v1/v0_ports.cpp).
#include <array>
#include <cstdio>

#include "core/race_mode.h"
#include "check.h"
#include "sim/race_setup.h"

int g_failures = 0;

namespace {

void theSecondStreamSeedIsAProductOfTwoConfigurationWords() {
  CHECK(kamata::sim::secondStreamSeed(0, 0) == 16u);          // (0 + 5) * (0 + 3) + 1
  CHECK(kamata::sim::secondStreamSeed(2, 1) == 29u);          // 7 * 4 + 1
  CHECK(kamata::sim::secondStreamSeed(-5, 100) == 1u);        // a zero factor
  CHECK(kamata::sim::secondStreamSeed(0x55555555, 0) == 0xFu);  // the product wraps at 32 bits: 0x5555555A * 3 = 0x10000000E
  kamata::sim::GlobalWords words{};
  kamata::sim::seedSecondStream(words, 0xDEADBEEFu);
  CHECK(words.randomSecond == 0xDEADBEEFu && words.randomFirst == 0);
}

void theWorldRecordStartsAtZeroAndTheDemoAtTwoThenThree() {
  kamata::sim::Race race{};
  race.frameCounter = 99;
  race.worldCount = 7;
  race.gameMode = 5;
  kamata::sim::startWorldRecord(race, kamata::core::RaceMode::FreeRun);
  CHECK(race.gameMode == 0 && race.worldCount == 0 && race.frameCounter == 0);
  kamata::sim::startWorldRecord(race, kamata::core::RaceMode::GrandPrix);
  CHECK(race.gameMode == 0);
  kamata::sim::startWorldRecord(race, kamata::core::RaceMode::Demo);
  CHECK(race.gameMode == 2);
  kamata::sim::startDemoWorld(race);
  CHECK(race.gameMode == 3 && race.silence == 1);
}

void theRaceClockIsTheLimitInMilliseconds() {
  const float tick = 1.0f / 60.0f;
  CHECK(kamata::sim::raceClockMilliseconds(0, tick) == 0);
  CHECK(kamata::sim::raceClockMilliseconds(60, tick) == 1000);
  CHECK(kamata::sim::raceClockMilliseconds(35999, tick) == 599983);  // ten minutes at 60 Hz less one tick: 599.9833 s
  CHECK(kamata::sim::raceClockMilliseconds(-60, tick) == -1000);
}

void everyCarOfTheRaceIsEngaged() {
  kamata::sim::Race race{};
  std::array<kamata::sim::Car, 3> cars{};
  for (kamata::sim::Car& car : cars) car.engagement = 0.25f;
  race.carCount = 2;
  race.allCars[0] = 1;
  race.allCars[1] = 3;
  const auto carAt = [&cars](std::uint32_t ref) -> kamata::sim::Car& { return cars[ref - 1]; };
  CHECK(kamata::sim::engageAllClutches(race, carAt));
  CHECK(cars[0].engagement == 1.0f && cars[1].engagement == 0.25f && cars[2].engagement == 1.0f);
  race.carCount = 0;
  cars[0].engagement = 0.5f;
  CHECK(kamata::sim::engageAllClutches(race, carAt) && cars[0].engagement == 0.5f);  // no car, no change
  race.carCount = -1;  // the count is a signed word: no car
  cars[0].engagement = 0.5f;
  CHECK(kamata::sim::engageAllClutches(race, carAt) && cars[0].engagement == 0.5f);
  race.carCount = 15;                                                                 // beyond the list: stops, and says so
  CHECK(!kamata::sim::engageAllClutches(race, [&](std::uint32_t) -> kamata::sim::Car& { return cars[0]; }));
}

}  // namespace

int main() {
  theSecondStreamSeedIsAProductOfTwoConfigurationWords();
  theWorldRecordStartsAtZeroAndTheDemoAtTwoThenThree();
  theRaceClockIsTheLimitInMilliseconds();
  everyCarOfTheRaceIsEngaged();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("race set-up tests passed\n");
  return 0;
}
