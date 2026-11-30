// The root of the update (src/sim/update_stage.h): the order of the calls, which cars they get, the mode that stops the player step, and that
// the counts and the list entries are read again after every callee (the original reads memory again).
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "sim/update_stage.h"

int g_failures = 0;

namespace {

using kamata::sim::Race;

// Records every call as "name(arguments)"; `onCall` lets a test change the race the way a callee would.
struct Recorder {
  Race& race;
  std::vector<std::string> calls;
  void (*onCall)(Race&, const std::string&) = nullptr;

  void note(const std::string& text) {
    calls.push_back(text);
    if (onCall) onCall(race, text);
  }
  static std::string show(std::uint32_t value) { return std::to_string(value); }
  void neighboursOfAllCars() { note("neighbours"); }
  void playerStep(std::uint32_t car, std::uint32_t index) { note("playerStep(" + show(car) + "," + show(index) + ")"); }
  void carUpdate(std::uint32_t car) { note("carUpdate(" + show(car) + ")"); }
  void playerSound(std::uint32_t index) { note("playerSound(" + show(index) + ")"); }
  void rumble(std::uint32_t car, std::uint32_t index) { note("rumble(" + show(car) + "," + show(index) + ")"); }
  void computerCarUpdate(std::uint32_t car) { note("computerCarUpdate(" + show(car) + ")"); }
  void excursionMark(std::uint32_t index) { note("excursionMark(" + show(index) + ")"); }
  void carsInTurn() { note("carsInTurn"); }
  void rankCars() { note("rankCars"); }
  void statusSlots() { note("statusSlots"); }
};

Race raceOf(std::int32_t players, std::int32_t computers, std::int32_t mode) {
  Race race{};
  race.playerCount = players;
  race.computerCount = computers;
  race.gameMode = mode;
  for (std::uint32_t i = 0; i < 2; ++i) race.playerList[i] = 10 + i;
  for (std::uint32_t i = 0; i < 13; ++i) race.computerList[i] = 20 + i;
  return race;
}

using Calls = std::vector<std::string>;

void theCallsKeepTheOriginalsOrder() {
  Race race = raceOf(2, 2, 2);
  Recorder recorder{race, {}};
  CHECK(kamata::sim::stepUpdate(race, recorder));
  const Calls expected = {"neighbours",
                          "playerStep(10,0)", "carUpdate(10)", "playerSound(0)", "rumble(10,0)",
                          "playerStep(11,1)", "carUpdate(11)", "playerSound(1)", "rumble(11,1)",
                          "computerCarUpdate(20)", "excursionMark(0)", "computerCarUpdate(21)", "excursionMark(1)",
                          "carsInTurn", "rankCars", "statusSlots"};
  CHECK(recorder.calls == expected);
}

void aNegativeModeSkipsThePlayerStepOnly() {
  Race race = raceOf(1, 0, -1);
  Recorder recorder{race, {}};
  CHECK(kamata::sim::stepUpdate(race, recorder));
  const Calls expected = {"neighbours", "carUpdate(10)", "playerSound(0)", "rumble(10,0)", "carsInTurn", "rankCars", "statusSlots"};
  CHECK(recorder.calls == expected);
}

// The counts are signed words: a negative one is no car, as in the original.
void aNegativeCountIsNoCar() {
  Race race = raceOf(-1, -1, 2);
  Recorder recorder{race, {}};
  CHECK(kamata::sim::stepUpdate(race, recorder));
  const Calls expected = {"neighbours", "carsInTurn", "rankCars", "statusSlots"};
  CHECK(recorder.calls == expected);
}

void noCarsStillRunsTheTail() {
  Race race = raceOf(0, 0, 2);
  Recorder recorder{race, {}};
  CHECK(kamata::sim::stepUpdate(race, recorder));
  const Calls expected = {"neighbours", "carsInTurn", "rankCars", "statusSlots"};
  CHECK(recorder.calls == expected);
}

// What a callee writes is seen by the next read: the mode, the count and the list entry are not copied before the call.
void theRaceIsReadAgainAfterEveryCallee() {
  Race race = raceOf(2, 3, 2);
  Recorder recorder{race, {}};
  recorder.onCall = [](Race& r, const std::string& call) {
    if (call == "carUpdate(10)") r.gameMode = -1;                       // the next player step does not run
    if (call == "playerSound(0)") r.playerList[0] = 99;                 // the rumble gets the new entry
    if (call == "excursionMark(0)") r.computerCount = 1;                // the loop ends after the first computer car
  };
  CHECK(kamata::sim::stepUpdate(race, recorder));
  const Calls expected = {"neighbours",
                          "playerStep(10,0)", "carUpdate(10)", "playerSound(0)", "rumble(99,0)",
                          "carUpdate(11)", "playerSound(1)", "rumble(11,1)",
                          "computerCarUpdate(20)", "excursionMark(0)",
                          "carsInTurn", "rankCars", "statusSlots"};
  CHECK(recorder.calls == expected);
}

// A count beyond the hub's room stops the stage before the call that would index past it, and says so.
void aCountBeyondTheListsRoomStops() {
  Race race = raceOf(3, 0, 2);
  Recorder recorder{race, {}};
  CHECK(!kamata::sim::stepUpdate(race, recorder));
  CHECK(recorder.calls.size() == 1 + 2 * 4);  // the neighbours, then the two cars that fit
  Race computers = raceOf(0, 14, 2);
  Recorder second{computers, {}};
  CHECK(!kamata::sim::stepUpdate(computers, second));
  CHECK(second.calls.size() == 1 + 13 * 2);
}

}  // namespace

int main() {
  theCallsKeepTheOriginalsOrder();
  aNegativeModeSkipsThePlayerStepOnly();
  noCarsStillRunsTheTail();
  aNegativeCountIsNoCar();
  theRaceIsReadAgainAfterEveryCallee();
  aCountBeyondTheListsRoomStops();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("update stage tests passed\n");
  return 0;
}
