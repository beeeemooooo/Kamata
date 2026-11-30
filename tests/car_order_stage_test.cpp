// The stages over the race's list of cars (src/sim/car_order_stage.h, neighbours_stage.h) on the real records: a SimState, with the refs of the list as the loader will make them
// (the index of a car in the pool plus one, simstate.md 3.4). The comparison with the game's own code is the V0 test and the lockstep, which run the same
// stages through a narrow view of the cars; this one proves the stages compile and behave over `sim::Car`, the path `sim::step` takes.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include "check.h"
#include "sim/car_order_stage.h"
#include "sim/car_ring_stage.h"
#include "sim/neighbours_stage.h"
#include "sim/player_snapshot_stage.h"
#include "sim/status_slot_stage.h"
#include "sim/sim_state.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

std::unique_ptr<SimState> raceOf(std::int32_t count) {
  auto state = std::make_unique<SimState>();
  state->race.carCount = count;
  for (std::int32_t i = 0; i < count; ++i) state->race.allCars[static_cast<std::size_t>(i)] = static_cast<std::uint32_t>(i) + 1;
  return state;
}

auto carsOf(SimState& state) {
  return [&state](std::uint32_t ref) -> Car& { return state.cars[ref - 1]; };
}

void testClearRestarts() {
  auto state = raceOf(3);
  for (Car& car : state->cars) car.contacts = car.restart = 0x55, car.impact = -7;
  stepClearRestarts(state->race, carsOf(*state));
  for (std::size_t i = 0; i < 3; ++i) CHECK(state->cars[i].contacts == 0 && state->cars[i].restart == 0 && state->cars[i].impact == 0);
  CHECK(state->cars[3].contacts == 0x55 && state->cars[3].impact == -7);  // a car outside the list is not touched
}

void testOrderCars() {
  auto state = raceOf(4);
  const std::uint32_t keys[] = {3, 1, 2, 0};
  for (std::size_t i = 0; i < 4; ++i) state->cars[i].keyByRing = keys[i];
  stepOrderCars(state->race, 10, carsOf(*state));
  // ascending: the cars 3, 1, 2, 0 (their refs 4, 2, 3, 1), written to the ring of cars
  const std::uint32_t expected[] = {4, 2, 3, 1};
  for (std::size_t place = 0; place < 4; ++place) CHECK(state->race.ringCars[place] == expected[place]);
  CHECK(state->race.ringCursor >= 0 && state->race.ringCursor < 4);

  // already in order: the ring is the list
  auto sorted = raceOf(3);
  for (std::size_t i = 0; i < 3; ++i) sorted->cars[i].keyByRing = static_cast<std::uint32_t>(i);
  stepOrderCars(sorted->race, 10, carsOf(*sorted));
  CHECK(sorted->race.ringCars[0] == 1 && sorted->race.ringCars[1] == 2 && sorted->race.ringCars[2] == 3);
}

void testRankCars() {
  auto state = raceOf(4);
  const std::uint32_t keys[] = {5, 9, 9, 1};
  for (std::size_t i = 0; i < 4; ++i) {
    state->cars[i].trackKey = keys[i];
    state->cars[i].rank = 20 + static_cast<std::uint32_t>(i);
  }
  state->race.gameMode = 3;
  stepRankCars(state->race, carsOf(*state));
  // descending, equal keys in the list's order: the cars 1, 2, 0, 3
  const std::uint32_t listIndex[] = {1, 2, 0, 3};
  for (std::size_t rank = 0; rank < 4; ++rank) {
    CHECK(state->race.rankedPairs[2 * rank] == listIndex[rank] + 1 && state->race.rankedPairs[2 * rank + 1] == listIndex[rank]);
    CHECK(state->cars[listIndex[rank]].rank == rank && state->cars[listIndex[rank]].previousRank == 20 + listIndex[rank]);
  }

  // the game's state word at 4 or more: nothing is ranked
  auto held = raceOf(2);
  held->cars[0].trackKey = 1;
  held->cars[1].trackKey = 2;
  held->race.gameMode = 4;
  stepRankCars(held->race, carsOf(*held));
  CHECK(held->cars[0].rank == 0 && held->cars[1].rank == 0 && held->race.rankedPairs[0] == 0);
}

void testNeighbours() {
  auto state = raceOf(3);
  const std::uint32_t keys[] = {10, 30, 95};
  for (std::size_t i = 0; i < 3; ++i) state->cars[i].trackKey = keys[i];
  const auto keyOf = [&state](std::uint32_t ref) { return static_cast<std::int32_t>(state->cars[ref - 1].trackKey); };
  const auto listsOf = carsOf(*state);
  CHECK(carsListedOnce(state->race));
  stepFindNeighbours(state->race, 1, 100, keyOf, listsOf);
  // car 1 (key 10): car 2 is 20 ahead, car 3 is 15 behind (the short way round); the unused places are no car, plus and minus half the modulus
  const Car& first = state->cars[0];
  CHECK(first.carsAhead[0] == 2 && first.aheadGaps[0] == 20 && first.carsBehind[0] == 3 && first.behindGaps[0] == -15);
  CHECK(first.carsAhead[1] == 0 && first.aheadGaps[1] == 50 && first.carsBehind[1] == 0 && first.behindGaps[6] == -50);

  stepAllNeighbours(state->race, 100, keyOf, listsOf);
  const Car& second = state->cars[1];  // key 30: both others are behind it
  CHECK(second.carsAhead[0] == 0 && second.carsBehind[0] == 1 && second.behindGaps[0] == -20 && second.carsBehind[1] == 3 && second.behindGaps[1] == -35);

  CHECK(neighboursApply(state->race, 100) && !neighboursApply(state->race, 0) && !neighboursApply(state->race, -5));
  state->race.allCars[2] = state->race.allCars[1];  // a car named twice
  CHECK(!carsListedOnce(state->race) && !neighboursApply(state->race, 100));

  // two cars: one entry
  auto pair = raceOf(2);
  pair->cars[0].trackKey = 10;
  pair->cars[1].trackKey = 60;
  const auto pairKey = [&pair](std::uint32_t ref) { return static_cast<std::int32_t>(pair->cars[ref - 1].trackKey); };
  stepFindNeighbours(pair->race, 1, 100, pairKey, carsOf(*pair));
  // exactly half the modulus away is taken the other way round: behind
  CHECK(pair->cars[0].carsBehind[0] == 2 && pair->cars[0].behindGaps[0] == -50 && pair->cars[0].carsAhead[0] == 0 && pair->cars[0].aheadGaps[0] == 50);
}

struct RecordedCallees {
  std::vector<int> calls;  // -1 clear, -2 order, then 100 + the ref for contacts and 200 + the ref for the alignment
  void clearRestarts() { calls.push_back(-1); }
  void orderCars() { calls.push_back(-2); }
  void contacts(std::uint32_t ref) { calls.push_back(100 + static_cast<int>(ref)); }
  void roadAlignment(std::uint32_t ref) { calls.push_back(200 + static_cast<int>(ref)); }
};

void testCarsInTurn() {
  auto state = raceOf(3);
  for (std::size_t i = 0; i < 3; ++i) {
    state->race.ringCars[i] = static_cast<std::uint32_t>(i) + 1;
    state->cars[i].carPosition = {1.0f + static_cast<float>(i), 2.0f, 3.0f, 1.0f};
    state->cars[i].particlesAllowed = 5;
  }
  state->race.ringCursor = 1;  // the ring is taken from its second car: 2, 3, then 1
  RecordedCallees callees;
  CHECK(stepCarsInTurn(state->race, 2.0f, carsOf(*state), callees));
  const std::vector<int> expected{-1, -2, 102, 202, 103, 203, 101, 201};
  CHECK(callees.calls == expected);
  for (std::size_t i = 0; i < 3; ++i) {
    CHECK(state->cars[i].particlesAllowed == 0);
    CHECK(state->cars[i].bodyPosition.x == 2.0f * (1.0f + static_cast<float>(i)) && state->cars[i].bodyPosition.y == 4.0f);
  }

  // a race without cars runs the first two callees and nothing else; a cursor outside the ring stops the stage
  auto empty = raceOf(0);
  RecordedCallees none;
  CHECK(stepCarsInTurn(empty->race, 2.0f, carsOf(*empty), none) && none.calls.size() == 2);
  auto lost = raceOf(2);
  lost->race.ringCursor = 20;
  RecordedCallees stopped;
  CHECK(!stepCarsInTurn(lost->race, 2.0f, carsOf(*lost), stopped) && stopped.calls.size() == 2);
}

void testStatusSlots() {
  std::array<PlayerStatus, 3> status{};
  status[0].index = 0;
  status[0].following = 0;  // mode 0
  status[0].slotFirst = 0x40;
  status[0].slotSecond = 0x80;
  status[1].index = 2;
  status[1].following = 2;  // mode 2: the amount grows to the ceiling
  status[2].index = -1;     // the end of the list
  status[2].slotFirst = 0x40;
  int faded = 0;
  const auto statusAt = [&status](std::uint32_t slot) -> PlayerStatus& { return status[slot]; };
  const auto ceilingOf = [](std::int32_t index) { return index == 0 ? 100.0f : 160.0f; };
  const int result = stepStatusSlots(statusAt, ceilingOf, [&faded] { return ++faded + 6; });
  CHECK(result == 7 && faded == 1);  // the voices' fading is the last callee, and its result is the stage's
  CHECK(status[0].slotFirst == 0x20 && status[0].slotSecond == 0x60);  // mode 0: the first level falls by 0x20, the second too
  CHECK(status[1].slotAmount == 10.0f);  // mode 2: the amount grows by a sixteenth of the ceiling
  CHECK(status[2].slotFirst == 0x40);    // beyond the list nothing is touched
}

void testPlayerSnapshot() {
  auto state = raceOf(0);
  state->race.playerCount = 2;
  state->race.allCars[3] = 7;
  state->race.computerList[1] = 9;
  const auto refs = excursionRefs(state->race, 1);
  CHECK(refs && refs->listed == 7 && refs->computer == 9);
  CHECK(!excursionRefs(state->race, 13) && !excursionRefs(state->race, 12));  // the list of all cars has 14 places, 12 + 2 is past them
  CHECK(snapshotRef(state->race, 3) == 7u && !snapshotRef(state->race, 14));

  Car listed{}, player{};
  listed.clutch = 1.0f;
  listed.revs = 300.5f;
  listed.node = 9;
  listed.previousNode = 4;
  listed.speed = 12.0f;
  player.dumpStrength = 200;
  player.excursionValue = 2.0f;
  player.excursionFlag = 1;
  PlayerSoundRecord record{};
  stepExcursionMark(listed, player, record, {0.5f, {4.0f, 0.1f, 255.0f}});
  CHECK(record.engineSet == 1 && record.level == 1.0f && record.revs == 300 && record.node == 9 && record.previousNode == 4 && record.speed == 12.0f);
  CHECK(record.mark == 200 && record.kind == 2 && record.bodyVolume == 127 && record.bodyPitch == 0x4000);
  // no strength and no excursion: the byte and the amount keep their value, the kind is cleared
  player.dumpStrength = 0;
  player.excursionValue = 0.0f;
  stepExcursionMark(listed, player, record, {0.5f, {4.0f, 0.1f, 255.0f}});
  CHECK(record.mark == 200 && record.kind == 0 && record.bodyVolume == 127);
}

}  // namespace

int main() {
  testClearRestarts();
  testOrderCars();
  testRankCars();
  testNeighbours();
  testCarsInTurn();
  testStatusSlots();
  testPlayerSnapshot();
  std::printf(g_failures ? "%d check(s) failed\n" : "car order stage tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
