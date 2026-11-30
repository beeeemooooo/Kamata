// The kernels of a player's sound record and of the calls about a player's race (sim/node_crossing.h, sim/player_sound.h, sim/race_calls.h): the
// crossing of a node, the marks, the surface mask, the restart byte, the strength byte, the ratio, the lift fraction and each call. Hand-worked
// values and the branches; the comparison with the game's own code is the V0 test and the lockstep.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/race_mode.h"
#include "sim/node_crossing.h"
#include "sim/player_sound.h"
#include "sim/race_calls.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

bool approx(float a, float b) { return std::fabs(a - b) < 1e-5f; }

void testCrossing() {
  CHECK(absoluteDistance(-5) == 5 && absoluteDistance(5) == 5);
  CHECK(crossedNode(20, 18, 22, true, 40));    // behind it, then ahead, going forwards
  CHECK(!crossedNode(20, 18, 22, false, 40));  // the other direction wants the opposite order
  CHECK(crossedNode(20, 22, 18, false, 40) && !crossedNode(20, 22, 18, true, 40));
  CHECK(!crossedNode(20, 5, 22, true, 40) && !crossedNode(20, 18, 35, true, 40));  // too far from it
  CHECK(!crossedNode(20, 10, 22, true, 40) && crossedNode(20, 11, 22, true, 40));  // a quarter of the ring is too far, less is not
  CHECK(crossedNode(1, 39, 3, true, 40));      // across the start of the ring
  CHECK(!crossedNode(20, 18, 18, true, 40) && !crossedNode(20, 22, 22, true, 40));
  CHECK(!crossedNode(20, 18, 19, true, 40));   // both still behind it
}

void testMarks() {
  PlayerMarkInputs in{};
  in.overRevScale = 255.0f;
  in.excursion = {3.0f, 0.1f, 200.0f};
  in.pulseMode = kMarkOverRevMode;
  PlayerMark m = playerMark(in);
  CHECK(m.written && m.kind == kMarkNone && !m.hasAmount);  // no countdown
  in.overRevRemaining = 2.0f;
  in.slipRate = -500.0f;
  m = playerMark(in);
  CHECK(m.written && m.kind == kMarkOverRev && m.hasAmount && m.amount == 127 && m.extent == 0x4000);
  in.slipRate = -996.0f;  // the whole mark is a slip of 1000
  CHECK(playerMark(in).amount == 253);
  in.slipRate = -2000.0f;
  CHECK(playerMark(in).amount == 255);
  in.slipRate = 50.0f;  // a positive slip is below zero: nothing
  CHECK(playerMark(in).amount == 0);
  in.pulseMode = kMarkExcursionMode;
  in.lateral = -1.5f;
  m = playerMark(in);
  CHECK(m.written && !m.hasAmount && m.kind == kMarkNone);  // not allowed
  in.excursionAllowed = true;
  m = playerMark(in);
  CHECK(m.kind == kMarkExcursion && m.hasAmount && m.amount == 100 && m.extent == 0x4000);
  in.lateral = 10.0f;
  CHECK(playerMark(in).amount == 200);
  in.lateral = 0.1f;  // under the floor
  CHECK(playerMark(in).amount == 20);
  in.pulseMode = 2;
  CHECK(!playerMark(in).written);
}

void testSurface() {
  const std::array<std::int32_t, 4> none{0, 0, 0, 0}, mixed{1, 0, 2, 3}, other{6, 6, -1, 9};
  CHECK(surfaceMask(0, mixed, 6) == 0x0A);
  CHECK(surfaceMask(4, none, 6) == 0);
  // wheel 0 touches 1, wheel 2 touches 2, wheel 3 touches 3 (bit 2 with the race word 6, bits 0 and 1 otherwise)
  CHECK(surfaceMask(4, mixed, 6) == (0x10 | 0x20 | 0x01 | 0x02 | 0x04));
  CHECK(surfaceMask(4, mixed, 5) == (0x10 | 0x20 | 0x01 | 0x02));
  CHECK(surfaceMask(1, other, 6) == 0x30);  // contact words of other values set only the side bits
}

void testRestartAndLift() {
  const auto restart = [](std::uint32_t word, bool shifted = false) { return restartByte(false, 3, word, false, shifted); };
  CHECK(!restartByte(true, 3, 1, true, false) && !restartByte(false, 5, 1, true, false) && restartByte(false, 4, 1, false, false) == 0);  // the gate
  CHECK(restartByte(false, 3, 0, true, false) == 99 && !restartByte(false, 3, 0, false, false));
  CHECK(restart(1) == 0 && restart(1, true) == 1);  // bit 0
  CHECK(restart(2) == 1 && restart(4) == 2 && restart(0x24) == 2 && restart(0x20) == 5);  // the lowest set bit, odd or even
  CHECK(restart(0x80000000u) == 31 && restart(0x48, true) == 4);
  CHECK(!strengthByte(0) && strengthByte(0x1FF) == 0xFF && strengthByte(0x40) == 0x40);
  CHECK(approx(liftFraction(0.0f, 0.5f, false), 1.0f) && approx(liftFraction(3.0f, 0.5f, false), 0.4f) && approx(liftFraction(5.0f, 0.5f, false), 0.0f));
  CHECK(approx(liftFraction(3.0f, -0.5f, false), -0.4f) && approx(liftFraction(3.0f, -0.5f, true), 0.4f) && approx(liftFraction(3.0f, 0.5f, true), -0.4f));
  CHECK(!recordRatio(kamata::core::RaceMode::TwoPlayers, 6.0f, 3.0f) && approx(*recordRatio(kamata::core::RaceMode::Duel, 6.0f, 3.0f), 2.0f));
}

RaceCallInputs playing() {
  RaceCallInputs in{};
  in.gameMode = 3;
  in.place = in.lastPlace = 4;
  in.gap = 5000;
  in.lap = 2;
  in.standing = in.otherStanding = 3;
  in.lapsTotal = 4;
  in.nodeCount = 40;
  in.ascending = true;
  return in;
}

void testPlaceCalls() {
  RaceCallState before{};
  RaceCallInputs in = playing();
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  // second place with a small gap: called once
  in.place = in.lastPlace = 2;
  in.gap = 2400;
  RaceCalls c = placeAndHalfwayCalls(in, before);
  CHECK(c.count == 1 && c.ids[0] == kSoundSecondPlaceNear && c.state.secondPlaceCalled == 1 && c.state.steadyTicks == 1);
  in.gap = 2600;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  in.gap = 2400;
  before.secondPlaceCalled = 1;
  CHECK(placeAndHalfwayCalls(in, before).count == 0 && placeAndHalfwayCalls(in, before).state.secondPlaceCalled == 1);
  in.place = in.lastPlace = 5;  // the call is forgotten at the fifth place
  CHECK(placeAndHalfwayCalls(in, before).state.secondPlaceCalled == 0);
  // first place in the last lap
  before = {};
  in = playing();
  in.place = in.lastPlace = 1;
  in.gap = 100;
  in.lap = in.lapsTotal;
  c = placeAndHalfwayCalls(in, before);
  CHECK(c.count == 1 && c.ids[0] == kSoundFirstPlaceNear && c.state.firstPlaceCalled == 1);
  in.lap = 1;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  before.firstPlaceCalled = 1;
  in.place = in.lastPlace = 3;
  CHECK(placeAndHalfwayCalls(in, before).state.firstPlaceCalled == 0);
  in.place = in.lastPlace = 2;
  CHECK(placeAndHalfwayCalls(in, before).state.firstPlaceCalled == 1);
  // gaining and losing places, by the parity of the place
  before = {};
  in = playing();
  in.place = 2;
  in.lastPlace = 4;
  CHECK(placeAndHalfwayCalls(in, before).count == 1 && placeAndHalfwayCalls(in, before).ids[0] == kSoundGainedEven);
  in.place = 3;
  CHECK(placeAndHalfwayCalls(in, before).ids[0] == kSoundGainedOdd);
  in.place = 4;
  in.lastPlace = 5;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);  // only the places under four are called
  in.place = 3;
  in.lastPlace = 1;
  CHECK(placeAndHalfwayCalls(in, before).ids[0] == kSoundLostOdd);
  in.place = 6;
  CHECK(placeAndHalfwayCalls(in, before).ids[0] == kSoundLostEven);
  // the steady count
  before.steadyTicks = 7;
  in = playing();
  CHECK(placeAndHalfwayCalls(in, before).state.steadyTicks == 8);
  in.otherStanding = 9;  // a standing that differs: reset, then the same place adds one
  CHECK(placeAndHalfwayCalls(in, before).state.steadyTicks == 1);
  in.otherStanding = in.standing;
  in.lastPlace = 5;
  CHECK(placeAndHalfwayCalls(in, before).state.steadyTicks == 0);
  // the gate: a race past its start, a game not in play, or silence
  before = {};
  in = playing();
  in.place = 2;
  in.gap = 100;
  in.raceMode = kamata::core::RaceMode::Duel;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  in.raceMode = kamata::core::RaceMode::GrandPrix;
  in.gameMode = 2;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  in.gameMode = 3;
  in.silenced = true;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
}

void testHalfway() {
  RaceCallInputs in = playing();
  in.lap = 1;
  in.firstNode = 18;  // the halfway node is 20
  in.secondNode = 22;
  RaceCallState before{};
  RaceCalls c = placeAndHalfwayCalls(in, before);
  CHECK(c.count == 1 && c.ids[0] == kSoundHalfwayFirst && c.state.halfwayStage == 1);
  in.lap = 2;  // only in the first lap
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  in.lap = 1;
  in.secondNode = 19;  // not past it yet
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  in.secondNode = 22;
  in.nodeCount = 0;
  CHECK(placeAndHalfwayCalls(in, before).trapped);
  // the second call: past half the laps (3 of 4), first standing, the place kept for 0x259 ticks (this tick counts)
  in = playing();
  before = {};
  before.halfwayStage = 1;
  before.steadyTicks = 0x258;
  in.lap = 3;
  in.standing = in.otherStanding = 1;
  c = placeAndHalfwayCalls(in, before);
  CHECK(c.count == 1 && c.ids[0] == kSoundHalfwaySecond && c.state.halfwayStage == 2);
  before.steadyTicks = 0x257;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  in.lap = 2;
  before.steadyTicks = 0x300;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  in.lap = 3;
  in.standing = in.otherStanding = 2;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
  before.halfwayStage = 2;
  in.standing = in.otherStanding = 1;
  CHECK(placeAndHalfwayCalls(in, before).count == 0);
}

RaceCallInputs finalReady() {
  RaceCallInputs in = playing();
  in.finishedLaps = 2;
  in.lapsTotal = 3;
  in.standing = 2;
  in.otherStanding = 2;
  in.firstNode = 38;  // the node is the start node less 200 round a ring of 40: the start node itself
  in.secondNode = 2;
  return in;
}

void testFinalCall() {
  RaceCallInputs in = finalReady();
  FinalCall f = finalCall(in);
  CHECK(f.request && !f.ramp && !f.trapped);
  in.rampWanted = true;
  CHECK(finalCall(in).ramp);
  RaceCallInputs bad = in;
  bad.raceMode = kamata::core::RaceMode::FreeRun;
  CHECK(!finalCall(bad).request);
  bad = in;
  bad.gameMode = 2;
  CHECK(!finalCall(bad).request);
  bad = in;
  bad.silenced = true;
  CHECK(!finalCall(bad).request);
  bad = in;
  bad.finalCrossingCalled = 1;
  CHECK(!finalCall(bad).request);
  bad = in;
  bad.finishedLaps = 1;
  CHECK(!finalCall(bad).request);
  bad = in;
  bad.standing = 1;
  CHECK(!finalCall(bad).request);
  bad = in;
  bad.secondNode = 30;
  CHECK(!finalCall(bad).request);
  bad = in;
  bad.nodeCount = 0;
  CHECK(finalCall(bad).trapped && !finalCall(bad).request);
  // a start node of 5: the node is 5
  bad = in;
  bad.startNode = 5;
  bad.firstNode = 3;
  bad.secondNode = 7;
  CHECK(finalCall(bad).request);
  // a ring shorter than 200: the node is the start node 200 behind it round the ring (200 mod 8 = 0 steps)
  bad = in;
  bad.nodeCount = 8;
  bad.startNode = 3;
  bad.firstNode = 2;
  bad.secondNode = 4;
  CHECK(finalCall(bad).request);
  // the other direction looks 200 nodes the other way round and wants the opposite order of the car's nodes
  bad = in;
  bad.ascending = false;
  bad.firstNode = 2;
  bad.secondNode = 38;
  CHECK(finalCall(bad).request);
  bad.firstNode = 38;
  bad.secondNode = 2;
  CHECK(!finalCall(bad).request);
}

}  // namespace

int main() {
  testCrossing();
  testMarks();
  testSurface();
  testRestartAndLift();
  testPlaceCalls();
  testHalfway();
  testFinalCall();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("race call kernel tests passed\n");
  return 0;
}
