// The kernels of the per-car and per-player state of the race in src/sim: the ranking and the neighbours of the cars, the wheel
// particle requests, the player flags, the quad frame, the voice fade, the status slots and the three small decision kernels of the
// driver and the engine (the sparks' trigger, the pulse restart, the clutch load). The comparison with the game's own code is the V0 test
// (tests/v1/v0_ports.cpp) and the lockstep; these run without the game.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/bubble_sort.h"
#include "sim/clutch_load.h"
#include "sim/car_order.h"
#include "sim/neighbours.h"
#include "sim/player_flags.h"
#include "sim/pulse_restart.h"
#include "sim/quad_frame.h"
#include "sim/status_slot_stage.h"
#include "sim/race.h"
#include "sim/spark_trigger.h"
#include "sim/status_slot.h"
#include "sim/trail_fade.h"
#include "sim/trail_levels.h"
#include "sim/wheel_particles.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

void testBubbleSort() {
  std::array<int, 5> items{4, 1, 3, 1, 2};
  bubbleSort(items, 5, [](int here, int before) { return here < before; });
  CHECK(items[0] == 1 && items[1] == 1 && items[2] == 2 && items[3] == 3 && items[4] == 4);
  std::array<int, 3> sorted{1, 2, 3};
  bubbleSort(sorted, 3, [](int here, int before) { return here < before; });
  CHECK(sorted[0] == 1 && sorted[1] == 2 && sorted[2] == 3);
  std::array<int, 2> pair{9, 5};
  bubbleSort(pair, 2, [](int here, int before) { return here < before; });
  CHECK(pair[0] == 5 && pair[1] == 9);
  // a count of one or none touches nothing
  bubbleSort(pair, 1, [](int, int) { return true; });
  bubbleSort(pair, 0, [](int, int) { return true; });
  CHECK(pair[0] == 5 && pair[1] == 9);
}

void testRankCars() {
  RaceKeys keys{};
  keys[0] = 5; keys[1] = 9; keys[2] = 5; keys[3] = 1;
  const RaceList order = rankCars(keys, 4);
  // descending score, ties in the list's order
  CHECK(order[0] == 1 && order[1] == 0 && order[2] == 2 && order[3] == 3);
}

void testNeighbours() {
  RaceKeys keys{};
  keys[0] = 10; keys[1] = 12; keys[2] = 7; keys[3] = 38; keys[4] = 10;
  // ring of 40; the car is list index 0 (key 10): gaps 2, -3, 28 -> short way -12, 0
  const Neighbours n = findNeighbours(keys, 5, 0, 40);
  // gaps that are not negative go to the first list, negative ones to the second; the rest of each list is empty with the half size
  CHECK(n.ahead.cars[0] == 4 && n.ahead.cars[1] == 1 && n.ahead.cars[2] == kNoCar && n.ahead.gaps[2] == 20);
  CHECK(n.behind.cars[0] == 2 && n.behind.cars[1] == 3 && n.behind.cars[2] == kNoCar && n.behind.gaps[2] == -20);
  // a gap of exactly half the ring goes the negative way
  RaceKeys half{};
  half[0] = 0; half[1] = 20;
  const Neighbours h = findNeighbours(half, 2, 0, 40);
  CHECK(h.behind.gaps[0] == -20 && h.behind.cars[0] == 1);
  // more than seven on one side: only the nearest seven are kept
  RaceKeys many{};
  for (std::int32_t i = 1; i < 10; ++i) many[static_cast<std::size_t>(i)] = i;
  const Neighbours m = findNeighbours(many, 10, 0, 100);
  CHECK(m.ahead.cars[6] == 7 && m.ahead.gaps[6] == 7);
  CHECK(m.behind.cars[0] == kNoCar);
}

void testWheelParticleAsks() {
  WheelParticleAskInputs in{};
  in.speed = 30.0f;
  in.firstSpeedFloor = 10.0f;
  in.secondSpeedFloor = 20.0f;
  in.contact = {1, 0, 1, 2};
  in.atLimit = {1, 1, 0, 1};
  in.variant = 0;
  in.pulseMode = 1;
  WheelParticleAsks a = askWheelParticles(in);
  // the first round asks for wheel 0 (contact exactly 1 and the limit set); the second round asks for the rear wheels at their limit
  CHECK(a.count == 2 && a.wheels[0] == 0 && a.wheels[1] == 3);
  in.variant = 1;
  CHECK(askWheelParticles(in).count == 1);
  in.variant = 0;
  in.speed = 15.0f;  // over the first floor, under the second
  CHECK(askWheelParticles(in).count == 1);
  in.speed = 5.0f;
  CHECK(askWheelParticles(in).count == 0);
  in.speed = 30.0f;
  in.contact = {1, 1, 1, 1};
  in.atLimit = {1, 1, 1, 1};
  a = askWheelParticles(in);  // a rear wheel can ask twice, and the order is the round's
  CHECK(a.count == 6 && a.wheels[4] == 2 && a.wheels[5] == 3 && a.wheels[2] == 2);
}

void testPlayerFlags() {
  PlayerFlagsInputs in{};
  in.inputBits = 6;
  in.hold = 2;
  in.level = 2.0f;
  in.speed = 30.0f;
  in.wheelsDown = 4;
  in.mode = 1;
  in.levelThreshold = 1.0f;
  in.speedThreshold = 20.0f;
  in.following = 0;
  in.ramp = 0x10;
  PlayerFlagsResult r = stepPlayerFlags(in);
  // the first flag differs from the bit and the hold counter is running: the counter falls, the flag waits
  CHECK(!r.following && r.hold == 1 && r.bitFlag == 1 && r.levelFlag == 1);
  CHECK(r.ramp == 0x20);  // loud: the ramp climbs by 16
  in.hold = 0;
  r = stepPlayerFlags(in);
  CHECK(r.following && *r.following == 2 && r.hold == 0);
  in.following = 2;  // equal: the hold counter resets
  in.hold = 5;
  CHECK(stepPlayerFlags(in).hold == 0 && !stepPlayerFlags(in).following);
  // the ramp stops at the ceiling of the mode: 0xC0, 0xFF or 0x80
  in.ramp = 0xB8;
  CHECK(stepPlayerFlags(in).ramp == 0xC0);
  in.mode = 2;
  in.ramp = 0xF8;
  CHECK(stepPlayerFlags(in).ramp == 0xFF);
  in.mode = 7;
  in.ramp = 0x78;
  CHECK(stepPlayerFlags(in).ramp == 0x80);
  // not loud (no wheels down): the ramp falls by 8 and floors at zero
  in.wheelsDown = 0;
  in.ramp = 0x20;
  CHECK(stepPlayerFlags(in).ramp == 0x18);
  in.ramp = 7;
  CHECK(stepPlayerFlags(in).ramp == 0);
  in.wheelsDown = 4;
  in.level = 0.5f;  // the level flag drops, and with it the ramp climbing
  r = stepPlayerFlags(in);
  CHECK(r.levelFlag == 0 && r.ramp == 0);
}

void testQuadFrame() {
  QuadFrameInputs in{};
  in.corners = {{{0, 0, 0}, {10, 0, 0}, {0, 0, 10}, {10, 0, 10}}};
  in.fourthLane = 0;
  in.firstOffset = {1.0f, 0.0f, 0.0f, 0.0f};
  in.secondOffset = {0.0f, 2.0f, 0.0f, 0.0f};
  in.scale = 0.5f;
  const QuadFrame f = makeQuadFrame(in);
  // each corner is scaled and moved by the offset of its table
  CHECK(f.points[0].x == 1.0f && f.points[1].x == 6.0f && f.points[2].z == 5.0f && f.points[3].x == 5.0f && f.points[3].y == 2.0f);
  // the edges are corner 2 less corner 1 and corner 3 less corner 0, and the normal is the unit cross product of them
  CHECK(f.firstEdge.x == -6.0f && f.firstEdge.y == 2.0f && f.firstEdge.z == 5.0f);
  CHECK(f.secondEdge.x == 4.0f && f.secondEdge.y == 2.0f && f.secondEdge.z == 5.0f);
  const float length = f.normal.x * f.normal.x + f.normal.y * f.normal.y + f.normal.z * f.normal.z;
  CHECK(length > 0.999f && length < 1.001f && f.normal.y > 0.9f);
}

void testTrailFade() {
  FadedChannel g = fadeChannel({100, 9, 8, 10, 0, 200, 137, 136});
  // a level falls by 9; a result that is zero, or negative as a signed byte, becomes zero (200 - 9 = 191 is negative as a byte)
  CHECK(g.levels[0] == 91 && g.levels[1] == 0 && g.levels[2] == 0 && g.levels[3] == 1 && g.levels[4] == 0 && g.levels[5] == 0);
  CHECK(g.levels[6] == 0 && g.levels[7] == 127 && !g.finished);
  g = fadeChannel({9, 9, 9, 9, 9, 9, 9, 9});
  CHECK(g.finished && g.levels[0] == 0);
  std::array<std::int8_t, kStatusSlotsMax> status{};
  CHECK(statusSlotsListed(status) == kStatusSlotsMax);
  status[3] = -1;
  CHECK(statusSlotsListed(status) == 3);
  status[0] = -128;
  CHECK(statusSlotsListed(status) == 0);
  CHECK(nextTrailCounter(0) == 1 && nextTrailCounter(14) == 15 && nextTrailCounter(15) == 0 && nextTrailCounter(40) == 0);
}

// The trail bank's levels (0x229290, docs/behaviour/render-trails.md 1.3): the front lamps' level goes with the car's front facing the camera, the tail's and the centre's with its rear; each is held to 0 to 127.
void testTrailLevels() {
  PlayerStatus status{};
  status.slotFirst = 255;
  status.slotThird = 48;
  status.slotFourth = 100;
  const auto front = trailLevelsOf(status, 0.5f, 0.5f);     // ((255 * 0.5) * 0.5) * 0.5 = 31.875 cut to 31; the tail and centre levels are negative: 0
  CHECK(front[0] == 31 && front[1] == 0 && front[2] == 0);
  const auto rear = trailLevelsOf(status, -0.5f, 0.5f);     // k = 0.25: tail 96 * 0.25 = 24, centre 50 * 0.25 = 12.5 cut to 12; the front level is negative: 0
  CHECK(rear[0] == 0 && rear[1] == 24 && rear[2] == 12);
  const auto bright = trailLevelsOf(status, 1000.0f, 0.0f);
  CHECK(bright[0] == kTrailLevelMax);
  CHECK(trailLevelByte(-0.0f) == 0 && trailLevelByte(127.0f) == 127 && trailLevelByte(127.5f) == kTrailLevelMax && trailLevelByte(-1.0f) == 0 && trailLevelByte(0.99f) == 0);
  PlayerStatus off{};   // lamps off: no level whatever the facing
  const auto dark = trailLevelsOf(off, -0.5f, 0.5f);
  CHECK(dark[0] == 0 && dark[1] == 0 && dark[2] == 0);
  Projection projection;
  projection.focal = 530.0f;
  projection.nearDistance = 1.0f;
  projection.farDistance = 65535.0f;
  projection.depthMin = 1.0f;
  projection.depthMax = 16777215.0f;
  const float pull = trailPull(projection, 12000.0f);
  CHECK(pull > 0.72f && pull < 0.73f && trailPull(projection, 0.0f) == 1.0f);
}

void testStatusSlot() {
  PlayerStatus slot{};
  slot.following = 0;
  slot.bitFlag = 1;
  slot.slotFirst = 0x40;
  slot.slotSecond = 0x50;
  slot.slotThird = 0x40;
  slot.slotFourth = 0x40;
  slot.slotFifth = 0x10;
  slot.slotSixth = 0x80;
  slot.slotCounter = 5;
  slot.slotAmount = 2.0f;
  PlayerStatus s = slot;
  stepStatusSlot(s, 4.0f);
  CHECK(s.slotFirst == 0x20 && s.slotSecond == 0x30 && s.slotThird == 0x20 && s.slotFourth == 0x20 && s.slotFifth == 0x30);  // mode 0, free: all fall by a step, the fifth rises
  CHECK(s.slotCounter == 0 && s.slotSixth == 0x40 && s.slotAmount == 2.0f);  // not pulsing: the counter is cleared and the sixth falls by the pulse step
  slot.slotFirst = 0;
  slot.following = 1;
  s = slot;
  stepStatusSlot(s, 4.0f);
  CHECK(s.slotFirst == 0 && s.slotAmount == 2.0f - 4.0f * kStatusAmountShare && s.slotSecond == 0x70);  // mode 1 at a first level of 0 lowers the amount, and the second rises
  slot.following = 2;
  s = slot;
  stepStatusSlot(s, 4.0f);
  CHECK(s.slotAmount == 2.0f + 4.0f * kStatusAmountShare && s.slotFirst == 0 && s.slotSecond == 0x70);
  slot.slotAmount = 5.0f;  // over the ceiling: the amount is cut to it, and the first level rises
  s = slot;
  stepStatusSlot(s, 4.0f);
  CHECK(s.slotAmount == 4.0f && s.slotFirst == 0x20);
  slot.levelFlag = 1;
  s = slot;
  stepStatusSlot(s, 4.0f);
  CHECK(s.slotThird == 0x60 && s.slotFourth == 0x60);  // held: both rise
  slot.levelFlag = 0;
  slot.catchUp = 1;
  slot.slotCounter = 7;
  s = slot;
  stepStatusSlot(s, 4.0f);
  CHECK(s.slotCounter == 8 && s.slotSixth == 0xC0);  // bit 3 of the counter set: the sixth rises
  CHECK(statusLevelTowardRest(0x10) == 0x30 && statusLevelTowardRest(0x20) == 0x30 && statusLevelTowardRest(0x30) == 0x30 && statusLevelTowardRest(0x40) == 0x30 &&
        statusLevelTowardRest(0x80) == 0x60);
  CHECK(clampStatusLevel(-5) == 0 && clampStatusLevel(300) == 255 && clampStatusLevel(255) == 255 && clampStatusLevel(0x100) == 255);
  slot.following = 3;  // another mode leaves the first, second levels and the amount alone, and brings the third toward rest
  slot.slotThird = 0x80;
  s = slot;
  stepStatusSlot(s, 4.0f);
  CHECK(s.slotFirst == 0 && s.slotSecond == 0x50 && s.slotThird == 0x60 && s.slotFourth == 0x20);
}

void testSparkTrigger() {
  CHECK(sparkWaitAfterTick(3) == 2 && sparkWaitAfterTick(0) == 0 && sparkWaitAfterTick(-1) == -1);
  CHECK(sparkBurstAllowed(2, 0, 11.0f, 10.0f) && !sparkBurstAllowed(1, 0, 11.0f, 10.0f) && !sparkBurstAllowed(2, 1, 11.0f, 10.0f) &&
        !sparkBurstAllowed(2, 0, 10.0f, 10.0f));
  CHECK(sparkListenerNear(3, 64) && sparkListenerNear(-7, 64) && !sparkListenerNear(-9, 64) && !sparkListenerNear(8, 64));  // under an eighth of the ring, either way
  const SparkBurstArguments burst = sparkBurstArguments({1.0f, 2.0f, 3.0f, 1.0f}, {1.0f, 2.0f, 3.0f, 0.0f}, 2.0f);
  CHECK(burst.origin.y == 2.0f + 2.0f * kSparkLift && burst.origin.x == 1.0f && burst.direction.x == -1.0f && burst.direction.z == -3.0f);
}

void testPulseRestart() {
  CHECK(pulseRestartKind(0, 0.0f, -1.0f, 0) == PulseRestartKind::FromDraws && pulseRestartKind(0, 0.0f, 0.0f, 3) == PulseRestartKind::FromSetup);
  CHECK(pulseRestartKind(1, 0.0f, 0.0f, 0) == PulseRestartKind::None && pulseRestartKind(0, 0.5f, 0.0f, 0) == PulseRestartKind::None &&
        pulseRestartKind(0, 0.0f, 0.5f, 0) == PulseRestartKind::None);
  // Two draws of the game's random fraction with a divisor of 1: the target is the first about its middle, scaled, the hold the second plus one.
  const RandomFractionStep a = nextRandomFraction(12345u, 1.0f), b = nextRandomFraction(a.state, 1.0f);
  const PulseRestartTarget t = pulseRestartFromDraws(12345u, 1.0f, 2.0f, 0.25f);
  CHECK(t.randomState == b.state && t.target == (a.fraction - 0.5f) * 2.0f && t.offset == t.target - 0.25f && t.hold == b.fraction + 1.0f);
}

void testClutchLoad() {
  ClutchLoadInputs in{};
  in.driven = true;
  in.torque = 10.0f;
  in.clutchTorque = 2.0f;
  in.remaining = 0.0f;
  in.limit = 30.0f;
  in.share = 2.0f;
  in.timeStep = 0.5f;
  in.straightScale = 10.0f;
  in.straightDivisor = 4.0f;
  in.squaredScale = 8.0f;
  in.squaredDivisor = 2.0f;
  ClutchLoad c = clutchLoad(in);
  CHECK(c.driven && c.torque == 12.0f && !c.assisted && c.remaining == 0.0f);  // no time remains: only the clutch's torque
  in.driven = false;
  CHECK(!clutchLoad(in).driven && clutchLoad(in).torque == 10.0f);  // wheels not driven: nothing is added
  in.driven = true;
  in.remaining = 3.0f;
  c = clutchLoad(in);
  CHECK(c.assisted && c.torque == 12.0f + ((((3.0f / 30.0f) * 2.0f) * 10.0f) / 4.0f) && c.remaining == 2.5f);  // the straight share, up to 60
  in.limit = 120.0f;
  c = clutchLoad(in);
  CHECK(c.torque == 12.0f + ((((3.0f / 120.0f) * (3.0f / 120.0f)) * 2.0f * 8.0f) / 2.0f));  // over it, the square of the ratio
  in.remaining = 0.25f;
  CHECK(clutchLoad(in).remaining == 0.0f);  // the time stops at zero
  CHECK(levelStartsAtOne(0.0f, 2, 0.0f) && !levelStartsAtOne(0.5f, 2, 0.0f) && !levelStartsAtOne(0.0f, 1, 0.0f) && !levelStartsAtOne(0.0f, 2, 1.0f));
}

}  // namespace

int main() {
  testBubbleSort();
  testRankCars();
  testNeighbours();
  testWheelParticleAsks();
  testPlayerFlags();
  testQuadFrame();
  testTrailFade();
  testTrailLevels();
  testStatusSlot();
  testSparkTrigger();
  testPulseRestart();
  testClutchLoad();
  std::printf(g_failures ? "%d check(s) failed\n" : "race state tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
