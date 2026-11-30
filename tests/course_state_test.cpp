// The node, segment and push kernels of src/sim: hand-worked values. They protect the branches and the signs; the arithmetic is the V0
// test (tests/v1/v0_ports.cpp, bit for bit) and the lockstep. These run without the game.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <vector>

#include "check.h"
#include "core/angle.h"
#include "sim/course_aim.h"
#include "sim/excursion.h"
#include "sim/lateral_push.h"
#include "sim/node_state.h"
#include "sim/approach.h"
#include "sim/car_frame.h"
#include "sim/car_ground.h"
#include "sim/cornering_push.h"
#include "sim/road_alignment.h"
#include "sim/wheel_placement.h"
#include "sim/segment.h"
#include "sim/segment_change.h"
#include "sim/segment_search.h"
#include "sim/wheel.h"
#include "sim/car_update.h"
#include "sim/countdown_beep.h"
#include "sim/wheel_rumble.h"
#include "sim/wheel_spread.h"

using namespace kamata;
using namespace kamata::sim;

int g_failures = 0;

namespace {

bool near(float a, float b, float tolerance = 2e-3f) { return std::fabs(a - b) <= tolerance; }
float arctangentTable(std::int32_t index) { return std::atan(static_cast<float>(index) / 16383.0f); }

void testNodeBits() {
  CHECK(nodeBitsFromFlags(2, 1u << 30) == 7 && nodeBitsFromFlags(2, 0) == 7 && nodeBitsFromFlags(0, 1u << 30) == 3 && nodeBitsFromFlags(1, 0) == 0);
  CHECK(nodeBitsFromSearches(-1, -1) == 0 && nodeBitsFromSearches(5, -1) == 1 && nodeBitsFromSearches(-1, 3) == 2 && nodeBitsFromSearches(0, 0) == 3);
}

void testDetour() {
  DetourInputs in{};
  in.bits = 1;
  in.across = 0.5f;
  in.speedFloor = 10.0f;
  in.speed = 5.0f;
  in.node = 7;
  in.courseSub = 2;  // the bits from the flags: 7
  in.nodeCount = 300;
  const auto searches = [] { return 3u; };
  DetourResult r = stepDetour(in, searches);
  CHECK(r.bits == 7 && r.hold == (((500 & 0xFF) * 0x3C) >> 8) && r.phase == 0 && r.anchor == 0);  // the bits changed: the hold comes from the key
  in.bits = 7;
  in.hold = 11;
  r = stepDetour(in, searches);
  CHECK(r.hold == 11);  // unchanged bits leave the hold alone
  in.courseSub = 0;
  in.bits = 0;
  in.carClass = kSpecialCarClass;
  r = stepDetour(in, searches);
  CHECK(r.bits == 4 && r.hold == 0);  // the special class sets bit 2 on top and clears the hold
  in.carClass = 0;
  // fast: a search word with the bit for the variant starts a detour at this node
  in.speed = 50.0f;
  r = stepDetour(in, searches);
  CHECK(r.phase == kDetourRunning && r.anchor == 7);
  in.movingAlong = 1;
  CHECK(stepDetour(in, [] { return 1u; }).phase == 0);  // the other variant asks for bit 1
  CHECK(stepDetour(in, [] { return 2u; }).phase == kDetourRunning);
  // a running detour ends once the car is 101 nodes or more from the anchor, either way round (the ring is 300: 100 is 100, 101 is 101)
  in.movingAlong = 0;
  in.speed = 5.0f;
  in.phase = kDetourRunning;
  in.anchor = 7 - 100;
  CHECK(stepDetour(in, searches).phase == kDetourRunning);
  in.anchor = 7 - 101;
  CHECK(stepDetour(in, searches).phase == 0);
  in.anchor = 7 + 101;
  CHECK(stepDetour(in, searches).phase == 0);
  in.anchor = 7 + 100;
  CHECK(stepDetour(in, searches).phase == kDetourRunning);
}

void testExcursionMark() {
  const MarkConstants kMark{4.0f, 0.1f, 255.0f};
  CHECK(markExcursion(0.0f, true, kMark).kind == 0 && markExcursion(1.0f, false, kMark).kind == 0);
  ExcursionMark m = markExcursion(8.0f, true, kMark);  // clamped to the limit: a fraction of 1
  CHECK(m.kind == 2 && m.amount == 255 && m.extent == 0x4000);
  m = markExcursion(-0.2f, true, kMark);  // 0.05 is under the floor: 0.1
  CHECK(m.kind == 2 && m.amount == 25);
}

void testSegment() {
  const SegmentRecord segment{0.0f, 10.0f, 0.0f, 2.0f, 3.0f, 4.0f, 5.0f};
  SegmentCoordinates c = segmentCoordinates({0, 0, 0, 0}, {4.0f, 0.0f, 1.5f, 0.0f}, segment, true);
  CHECK(near(c.local.x, 4.0f) && near(c.local.z, 1.5f) && near(c.fraction, 0.4f) && near(c.alongFromStart, 4.0f));
  CHECK(near(c.width, 3.0f) && near(c.acrossOverWidth, 0.5f) && near(c.room, 5.0f) && near(c.acrossOverRoom, 0.3f));
  CHECK(near(c.roomLeft, 3.0f - 1.5f) && c.laneFraction > 0.0f);
  c = segmentCoordinates({0, 0, 0, 0}, {4.0f, 0.0f, 1.5f, 0.0f}, segment, false);
  CHECK(near(c.alongFromStart, 6.0f));  // the course runs the other way: counted from the far end
  c = segmentCoordinates({0, 0, 0, 0}, {4.0f, 0.0f, -1.5f, 0.0f}, segment, true);
  CHECK(near(c.width, 2.0f) && near(c.room, 4.0f) && near(c.acrossOverWidth, -0.75f));  // the other side
  CHECK(segmentCoordinates({0, 0, 0, 0}, {-2.0f, 0.0f, 0.0f, 0.0f}, segment, true).local.x == 0.0f);
  c = segmentCoordinates({0, 0, 0, 0}, {20.0f, 0.0f, 0.0f, 0.0f}, segment, true);
  CHECK(near(c.local.x, 10.0f) && near(c.fraction, 1.0f));
  // the length changes with the z (a taper of 0.5 a unit)
  const SegmentRecord tapered{0.0f, 10.0f, 0.5f, 2.0f, 3.0f, 4.0f, 5.0f};
  CHECK(near(segmentCoordinates({0, 0, 0, 0}, {0.0f, 0.0f, 2.0f, 0.0f}, tapered, true).length, 11.0f));
}

void testTrackKey() {
  TrackKeyInputs in{1000, 2.5f, 1200, 40, KeyWrap::None, 0.5f, 0.25f};
  TrackKey k = advanceTrackKey(in);
  CHECK(k.key == 1250 && k.wrapped == (1250 + 40) % 40 && k.rate == (50.0f * 0.5f) / 0.25f);
  in.wrapMode = KeyWrap::Forwards;  // wrapped forwards: a lap step of 2000 per node is added
  CHECK(advanceTrackKey(in).rate == (static_cast<float>(40 * 2000 + 50) * 0.5f) / 0.25f);
  in.wrapMode = KeyWrap::Backwards;
  CHECK(advanceTrackKey(in).rate == (static_cast<float>(50 - 40 * 2000) * 0.5f) / 0.25f);
}

void testLateralPush() {
  LateralPushInputs in{};
  in.slip = -0.5f;
  in.factor = 2.0f;
  in.speed = 30.0f;
  in.directionX = 0.0f;
  in.directionZ = 1.0f;
  in.frame = core::identity();
  in.constants = {0.9f, 1.5f, 0.8f, 1.0f, 1.0f, 3.0f, 0.5f, 0.1f};
  LateralPush p = lateralPush(in, arctangentTable);
  CHECK(!p.large && near(p.result.z, -1.25f, 5e-3f) && near(p.result.x, 0.0f, 5e-3f));  // the push is the car's factor times the folded slip's share of the limit
  in.slip = 0.85f;  // over the small limit: the large push, factor times its two constants
  p = lateralPush(in, arctangentTable);
  CHECK(p.large && near(-p.result.z, 2.0f * 3.0f * 0.5f, 5e-3f));
  in.slip = 1.0f;  // over the fold limit: folded to 1.5 - 1.0 = 0.5, which is under the small limit
  CHECK(near(-lateralPush(in, arctangentTable).result.z, 2.0f * 1.0f * (0.5f / 0.8f) * 1.0f, 5e-3f));
  in.speed = 5.0f;  // slow: the push shrinks by the speed times a constant
  p = lateralPush(in, arctangentTable);
  CHECK(near(-p.result.z, 2.0f * 1.0f * (0.5f / 0.8f) * 1.0f * (5.0f * 0.1f), 5e-3f));
  in.directionX = 1.0f;  // the push turns with the car's direction
  in.directionZ = 0.0f;
  p = lateralPush(in, arctangentTable);
  CHECK(near(p.angle, -1.5707964f, 5e-3f) && std::fabs(p.result.x) > 0.1f);
}

void testAimAhead() {
  CHECK(aimNodes(3, true, 10).from == 7 && aimNodes(3, true, 10).to == 8 && aimNodes(8, true, 10).from == 2 && aimNodes(1, false, 10).from == 7);
  AimAheadInputs in{};
  in.span.fromPoint = {0.0f, 0.0f, 0.0f, 0.0f};
  in.span.toPoint = {0.0f, 0.0f, 10.0f, 0.0f};
  in.span.fraction = 0.5f;
  in.fromRoom = {4.0f, 6.0f};
  in.toRoom = {8.0f, 10.0f};
  in.car.matrix = core::identity();
  AimAhead a = aimAhead(in, arctangentTable);
  CHECK(near(a.angle, 1.5707964f, 5e-3f));  // straight ahead on z: atan2(z, x) with x = 0
  // a positive side takes the positive room (6 and 10, 8 halfway, less the margin 2: 6), a negative one the negative room (4 and 8: 4)
  in.span.fromAngle = in.span.toAngle = 1.5707964f;  // sin = 1, cos = 0: the aim moves by -width in x
  in.side = 1.0f;
  a = aimAhead(in, arctangentTable);
  CHECK(near(a.angle, std::atan2(5.0f, -6.0f), 5e-3f));
  in.side = -1.0f;
  a = aimAhead(in, arctangentTable);
  CHECK(near(a.angle, std::atan2(5.0f, 4.0f), 5e-3f));
  in.laneMode = true;
  in.lane = {1.0f, 5.0f};  // a width under the margin counts as none; over it, less the margin
  in.shiftScale = 1.0f;
  in.fromShift = {10, 0, 0};  // the lane's shifts move the points: (10, 0, 0) and (0, 0, 10) meet halfway at (5, 0, 5)
  in.side = -1.0f;
  a = aimAhead(in, arctangentTable);
  CHECK(near(a.angle, 0.7853982f, 5e-3f));
  in.side = 1.0f;
  a = aimAhead(in, arctangentTable);
  CHECK(near(a.angle, std::atan2(5.0f, 2.0f), 5e-3f));  // the width 5 - 2 = 3 moves x by -3
  in.span.fromAngle = 1000.0f;
  CHECK(std::isfinite(aimAhead(in, arctangentTable).angle));  // the long reduction reduces the sine's argument
}

void testWrapBy() {
  const WrapBounds bounds{3.0f, 6.0f, -3.0f, 5.0f};
  CHECK(wrapBy(4.0f, bounds) == -2.0f && wrapBy(-4.0f, bounds) == 1.0f && wrapBy(1.0f, bounds) == 1.0f && wrapBy(3.0f, bounds) == 3.0f);
}

void testFollowAim() {
  FollowInputs in{};
  in.aimed = 0.5f;
  in.wheelsDown = 4;
  in.turnLimitHigh = 0.2f;
  in.turnLimitLow = -0.2f;
  in.timeStep = 1.0f / 60.0f;
  in.constants = {.trackedWrap = {3.0f, 6.0f, -3.0f, 6.0f}, .aheadOffset = 0.0f, .aheadWrap = {3.0f, 6.0f, -3.0f, 6.0f},
                  .rateDivisor = 2.0f, .rateWrap = {3.0f, 6.0f, -3.0f, 6.0f}, .slowDivisor = 4.0f};
  FollowResult r = followAim(in, arctangentTable);
  CHECK(near(r.slip, 0.2f * 30.0f / 60.0f, 1e-5f));  // the wanted turn is limited to 0.2
  CHECK(near(r.tracked, r.slip, 1e-6f));  // three wheels or more: the tracked angle follows the slip
  in.tracked = 3.0f;
  in.slip = 0.5f;
  r = followAim(in, arctangentTable);
  CHECK(r.tracked > -3.2f && r.tracked < 3.2f);  // the sum is wrapped once into the range
  in.wheelsDown = 2;
  in.tracked = 1.0f;
  r = followAim(in, arctangentTable);
  CHECK(r.tracked == 1.0f && near(r.targetRate, core::angleDifference(1.0f, in.target) / 60.0f, 1e-6f));  // in the air it stays, and the rate has no divisor
}

void testSegmentSearch() {
  // Nodes 10 apart on x with edges 5 to each side on z: a point is in a segment when it is 0 to 10 along it.
  const auto node = [](std::int32_t index) {
    return SearchNode{{10.0f * static_cast<float>(index), 0.0f, 0.0f, 0.0f}, {0, 0, -5}, {0, 0, 5}};
  };
  const core::Vec4 point{25.0f, 0.0f, 1.0f, 0.0f};
  SegmentSearch s = searchSegment(0, 8, point, 1.0f, 0.0f, node);
  CHECK(s.found && s.node == 2 && s.next == 3 && s.steps == 3);  // from 0: 0, 1, 7 (two back), 2 (three forward)
  s = searchSegment(2, 8, point, 1.0f, 0.0f, node);
  CHECK(s.found && s.node == 2 && s.steps == 0 && near(s.crossFirst, -50.0f, 1e-3f) && near(s.crossSecond, -50.0f, 1e-3f));
  CHECK(!searchSegment(0, 8, {1000.0f, 0.0f, 0.0f, 0.0f}, 1.0f, 0.0f, [](std::int32_t index) {
    return SearchNode{{static_cast<float>(index), 0.0f, 0.0f, 0.0f}, {0, 0, -5}, {0, 0, 5}};
  }).found);  // a point beyond the end of every segment: the search gives up
  // The give-up path from a middle node: every node is looked at once, none outside the ring.
  std::vector<std::int32_t> looked;
  s = searchSegment(3, 8, {1000.0f, 0.0f, 0.0f, 0.0f}, 1.0f, 0.0f, [&looked](std::int32_t index) {
    looked.push_back(index);
    return SearchNode{{static_cast<float>(index), 0.0f, 0.0f, 0.0f}, {0, 0, -5}, {0, 0, 5}};
  });
  CHECK(!s.found && s.steps == 7);
  std::vector<bool> seen(8, false);
  for (const std::int32_t index : looked) {
    CHECK(index >= 0 && index < 8);
    if (index >= 0 && index < 8) seen[static_cast<std::size_t>(index)] = true;
  }
  CHECK(std::count(seen.begin(), seen.end(), true) == 8);
}

void testSegmentChange() {
  const auto lengthOf = [](std::int32_t index) { return 100 * (index + 1); };
  SegmentChangeInputs in{.previous = 2, .found = 5, .ringSize = 8, .ascending = true, .key = 1000, .lastKey = 1000, .travelled = 0, .modulus = 100};
  std::optional<SegmentChange> c = changeSegment(in, lengthOf);
  CHECK(c && c->key == 2200 && c->lastKey == 2200 && c->travelled == 1200 && c->wrap == KeyWrap::None);  // forwards: the lengths of 2, 3 and 4
  in.previous = 5;
  in.found = 2;
  c = changeSegment(in, lengthOf);
  CHECK(c->key == 1000 - 1200);  // the course runs forwards and the car went back: it loses the lengths of 4, 3 and 2
  in.ascending = false;
  c = changeSegment(in, lengthOf);
  CHECK(c->key == 1000 + 1500);  // the course runs the other way: going to a lower segment gains the lengths of 5, 4 and 3
  in.previous = 2;
  in.found = 5;
  c = changeSegment(in, lengthOf);
  CHECK(c->key == 1000 - 1500);  // and a higher one loses those of 3, 4 and 5
  in.ascending = true;
  in.found = 2;  // no change: only the key is judged
  in.key = 1050;
  c = changeSegment(in, lengthOf);
  CHECK(c->key == 1050 && c->lastKey == 1000 && c->travelled == 0);  // a move under 100 adds nothing and leaves the last key
  in.travelled = 1999999999;
  in.key = 1200;
  c = changeSegment(in, lengthOf);
  CHECK(c->travelled == kTravelledLimit);  // the total stops at 2,000,000,000
  in.modulus = 1;  // a lap of 2000
  in.lastKey = in.key = 2500;
  c = changeSegment(in, lengthOf);
  CHECK(c->key == 500 && c->wrap == KeyWrap::Forwards && c->lastKey == 2500);
  in.lastKey = in.key = -2500;
  c = changeSegment(in, lengthOf);
  CHECK(c->key == -500 && c->wrap == KeyWrap::Backwards);
  in.found = 2 + 100;  // not on the ring
  CHECK(!changeSegment(in, lengthOf));
}

void testApproach() {
  // The own car and the listed cars reach nothing: the gap along the track is 0.5 (extentGap, less the weight).
  ApproachInputs in{};
  in.extent = {0.0f, 0.0f};
  in.weightScale = 1.0f;
  in.timeStep = 1.0f;
  in.speed = 10.0f;
  in.speedScale = 1.0f;
  in.leadStart = 5.0f;
  in.soonestStart = 10.0f;
  // A listed car the distance to which falls from 5 to 1 in a tick (closing at 4): its time is (weight - 0.5) / 4.
  const auto closingCar = [](std::int32_t weight, float lateral, bool flag) {
    return ListedCar{.extent = {0.0f, 0.0f}, .weight = weight, .position = {0.6f, 0.0f, 0.8f, 0.0f}, .lastPosition = {3.0f, 0.0f, 4.0f, 0.0f},
                     .hasFlag = flag, .lateral = lateral};
  };
  in.listed = 0;
  CHECK(!approachCars(in).hadCars && approachCars(in).lead == 5.0f);
  in.listed = 2;
  in.cars[0] = closingCar(2, 9.0f, false);  // time 0.375
  in.cars[1] = closingCar(3, 3.0f, false);  // time 0.625
  Approach a = approachCars(in);
  CHECK(a.hadCars && a.count == 2 && near(a.lead, 0.625f, 1e-5f));  // the last car without a flag sets the lead
  CHECK(a.values[0] == 3.0f && a.values[1] == 9.0f);              // the values are kept sorted
  in.cars[1].hasFlag = true;
  a = approachCars(in);
  CHECK(near(a.lead, 0.375f, 1e-5f) && a.count == 2);  // a car with a flag does not set the lead, but is kept
  in.listed = 3;
  in.cars[1].hasFlag = false;
  in.cars[2] = closingCar(1, 7.0f, false);  // 0.125 is sooner than both: it takes the place of the later of them
  a = approachCars(in);
  CHECK(a.count == 2 && a.values[0] == 7.0f && a.values[1] == 9.0f);
  in.listed = 1;
  in.extent = {0.5f, 0.0f};  // the gap is now 1.0
  in.cars[0] = closingCar(7, 1.0f, false);  // 6 / 4 = 1.5 is not under the cutoff
  a = approachCars(in);
  CHECK(a.count == 0 && near(a.lead, 1.5f, 1e-5f));
  // A car moving away has no time; its gap 1 is under 10, so the lead is the speed it goes away at, negated.
  in.cars[0] = closingCar(2, 1.0f, false);
  std::swap(in.cars[0].position, in.cars[0].lastPosition);
  a = approachCars(in);
  CHECK(a.count == 0 && near(a.lead, -4.0f, 1e-5f));
}

void testCarFrame() {
  const SlopeAngles a = slopeAngles(1.0f, -1.0f, 0.0f, arctangentTable);
  CHECK(near(a.bearing, 0.0f, 5e-3f) && near(a.incline, 0.7853982f, 5e-3f));  // across -1, along 0: the bearing is 0; height 1 over length 1: an eighth of a turn
  CHECK(deepestSinking({1.0f, -2.0f, 3.0f, -1.0f}) == 2.0f && deepestSinking({-1.0f, -3.0f, 5.0f, 5.0f}) == 3.0f && deepestSinking({1.0f, 2.0f, 3.0f, 4.0f}) == 0.0f);
  WheelContacts c = wheelContacts({false, true, false, false}, 0);
  CHECK(c.firstPair && !c.secondPair && !c.driven);
  CHECK(!wheelContacts({false, true, false, false}, kModeBitSecondPair).driven && wheelContacts({false, true, false, false}, kModeBitFirstPair).driven);
  c = wheelContacts({false, false, true, false}, kModeBitSecondPair | kModeBitFirstPair);
  CHECK(!c.firstPair && c.secondPair && c.driven);
  const SlopeAngles flat{0.0f, 0.0f};
  const core::XZFrames frames = slopeFrames(flat);
  CHECK(near(frames.to.row[0].x, 1.0f, 1e-4f) && near(frames.from.row[1].y, 1.0f, 1e-4f));
  LiftInputs lift{.angles = flat,
                  .toSlope = frames.to,
                  .carAngle = 0.0f,
                  .wheelHeights = {1.0f, 2.0f, 3.0f, 4.0f},
                  .up = {0.0f, 1.0f, 0.0f, 0.0f},
                  .position = {1.0f, 1.0f, 1.0f, 0.0f},
                  .velocity = {1.0f, 2.0f, 3.0f, 0.0f}};
  CHECK(!liftCar(lift));  // no wheel under the ground: nothing moves
  lift.wheelHeights = {1.0f, -2.0f, 3.0f, -1.0f};
  const std::optional<LiftedCar> lifted = liftCar(lift);
  CHECK(lifted && near(lifted->position.y, 3.0f, 1e-4f) && near(lifted->position.x, 1.0f, 1e-4f));  // up by the sinking, 2
  CHECK(lifted && near(lifted->velocity.x, 1.0f, 1e-3f) && near(lifted->velocity.y, 0.0f, 1e-3f) && near(lifted->velocity.z, 3.0f, 1e-3f));  // and the velocity loses its y
  const SlopeAngles tilted{0.5f, 0.25f};  // a slope: the velocity is taken out of its y in the slope's frame, not in the car's
  lift.angles = tilted;
  lift.toSlope = slopeFrames(tilted).to;
  const std::optional<LiftedCar> onSlope = liftCar(lift);
  CHECK(onSlope && std::fabs(onSlope->velocity.y - 2.0f) > 0.05f);
}

void testCorneringPush() {
  CorneringInputs in{};
  in.velocity = {1.0f, 0.0f, 1.0f, 0.0f};
  in.toFrame = core::identity();
  in.frame = core::identity();
  in.factor = 1.0f;
  in.speed = 20.0f;
  in.limitTune = 180.0f;
  in.pushTune = 1.0f;
  in.slideTune = 1.0f;
  in.constants = {.foldAt = 1.5f, .foldFrom = 3.1f, .tuneScale = 1.0f, .smallScale = 2.0f, .largeScale = 3.0f, .slowScale = 0.5f, .slideScale = 10.0f};
  CorneringPush p = corneringPush(in, arctangentTable);
  CHECK(!p.large && near(p.angle, -0.7853982f, 5e-3f) && near(p.result.x, -1.5707964f, 1e-2f) && near(p.result.z, 0.0f, 1e-2f));  // a small push, negated for a negative angle, along x
  const float unheld = p.result.z;
  in.constants.slideScale = 0.5f;  // the sideways part is held under factor * 0.5, the second limit being the same
  in.slideTune = 0.5f;             // and softened over half of it
  p = corneringPush(in, arctangentTable);
  CHECK(p.result.x < -0.1f && std::isfinite(p.result.z) && p.result.z != unheld);  // the held and softened sideways part changes what is pushed across
  in.limitTune = 18.0f;  // a limit of 0.1 turns the same bearing into the flat push
  in.slideTune = 1.0f;
  in.constants.slideScale = 10.0f;
  p = corneringPush(in, arctangentTable);
  CHECK(p.large && near(p.result.x, -3.0f, 1e-4f));
  in.speed = 4.0f;  // a slow car pushes less, by its speed times the constant
  p = corneringPush(in, arctangentTable);
  CHECK(near(p.result.x, -3.0f * (4.0f * 0.5f), 1e-4f));
  in.speed = 20.0f;
  in.velocity = {0.0f, 0.0f, 0.0f, 0.0f};  // a velocity of nothing has no bearing worth a cosine: the push is still made
  CHECK(std::isfinite(corneringPush(in, arctangentTable).angle));
}

void testRoadAlignment() {
  RoadAlignmentInputs in{};
  in.directionFirst = 1.0f;
  in.directionSecond = 1.0f;
  in.velocity = {1.0f, 0.0f, 1.0f, 0.0f};
  in.toFrame = core::identity();
  in.roadAngle = 0.7f;
  in.carAngle = 0.0f;
  in.constants = {.movingLimit = 0.2f, .angleOffset = 0.0f, .angleWrap = {3.0f, 6.0f, -3.0f, 6.0f}, .facingLimit = 0.5f};
  RoadAlignment a = roadAlignment(in, arctangentTable);
  CHECK(near(a.heading, 0.7853982f, 5e-3f) && near(a.travel, 0.7853982f, 5e-3f) && a.movingAlong && !a.facingAlong);  // travelling about along the road, the car is not facing it
  in.carAngle = 0.5f;
  a = roadAlignment(in, arctangentTable);
  CHECK(a.facingAlong);  // 0.5 is within 0.5 of 0.7
  in.carAngle = 3.5f;    // over the wrap: 3.5 loses a turn and is far from the road's angle
  CHECK(!roadAlignment(in, arctangentTable).facingAlong);
  in.roadAngle = -1.5f;
  CHECK(!roadAlignment(in, arctangentTable).movingAlong);
  CHECK(core::sizeByNegation(-2.0f) == 2.0f && core::sizeByNegation(2.0f) == 2.0f);
}

void testWheelOnCourse() {
  const core::Vec4 point = wheelLookupPoint(core::identity(), {1.0f, 2.0f, 3.0f, 1.0f}, 0.5f);
  CHECK(point.x == 1.0f && point.y == 2.5f && point.z == 3.0f);
  const WheelOnCourse onCourse = wheelOnCourse(core::identity(), {0.0f, 1.0f, 0.0f, 0.0f}, arctangentTable);
  CHECK(near(onCourse.slope.angles.incline, 0.0f, 5e-3f) && near(onCourse.slope.length, 1.0f, 1e-5f));
}

void testCarGround() {
  const WheelRoughness roughness{2.0f, 1.0f, 0.5f};
  WheelRoughnessInputs in{.touching = false, .kind = kRoughOnce, .surface = 2, .height = 4.0f, .random = {12345u, 65536.0f}, .roughness = roughness};
  RoughWheel r = roughenWheel(in);
  CHECK(!r.lowered && r.random.state == 12345u && r.height == 4.0f);  // a wheel in the air is left alone, with no draw
  in.touching = true;
  const RandomFractionStep first = nextRandomFraction(12345u, 65536.0f), second = nextRandomFraction(first.state, 65536.0f);
  r = roughenWheel(in);
  CHECK(r.lowered && r.random.state == second.state && r.height == 4.0f - second.fraction * 1.0f);  // two draws, the second scaled
  in.kind = kRoughTwice;
  r = roughenWheel(in);
  CHECK(r.height == 4.0f - (second.fraction * 1.0f + second.fraction * 1.0f));  // and doubled for the second kind
  in.kind = kRoughOnly;
  in.surface = kSmoothSurface;
  r = roughenWheel(in);
  CHECK(!r.lowered && r.random.state == 12345u);  // the kind 3 on the smooth surface: no draw
  in.surface = 2;
  r = roughenWheel(in);
  CHECK(r.lowered && r.height == 4.0f - second.fraction * 0.5f);
  in.kind = 0;
  CHECK(!roughenWheel(in).lowered);
  const WheelPush push = wheelPush(1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 0.5f);  // (1 + 2 * 3) + 4 * -5
  CHECK(push.push == -13.0f && push.scaled == -6.5f && wheelRideValue(1.0f, 2.0f, 3.0f, 4.0f) == 24.0f);
  CHECK(wheelsRoughen(30.0f, 30.0f) && !wheelsRoughen(29.0f, 30.0f));
  const std::array<core::Vec4, kWheelCount> square{core::Vec4{-1.0f, 7.0f, -1.0f, 1.0f}, {1.0f, 7.0f, -1.0f, 1.0f}, {-1.0f, 7.0f, 1.0f, 1.0f}, {1.0f, 7.0f, 1.0f, 1.0f}};
  const GroundFrame g = groundFrame(square, {2.0f, 2.0f, 2.0f, 2.0f}, 0.0f, 0.0f, arctangentTable);
  CHECK(near(g.normal.y, 1.0f, 1e-5f) && near(g.normal.x, 0.0f, 1e-5f) && near(g.carNormal.y, 1.0f, 1e-3f));  // a level square: the normal is up
  CHECK(near(g.slope.angles.incline, 0.0f, 5e-3f) && near(g.slope.length, 1.0f, 1e-3f));
}

SpreadInputs levelSpread(const std::array<bool, kWheelCount>& touching) {
  SpreadInputs in{};
  in.direction = {0.0f, 1.0f, 0.0f, 0.0f};
  in.wheelVectors = {core::Vec4{1.0f, 0.0f, 1.0f, 0.0f}, {-1.0f, 0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, -1.0f, 0.0f}, {-1.0f, 0.0f, -1.0f, 0.0f}};
  in.touching = touching;
  in.frameTo = {core::identity(), core::identity(), core::identity(), core::identity()};
  in.frameFrom = in.frameTo;
  in.factor = 2.0f;
  return in;
}

void testWheelSpread() {
  // the direction is along the y lane and the factor is 2, so a wheel's force y is minus twice its share
  const auto share = [](const WheelSpread& spread, std::size_t wheel) { return -spread.forces[wheel].force.y / 2.0f; };
  // a symmetric car: every pair and side takes half, every wheel a quarter, times minus the factor
  WheelSpread s = spreadOverWheels(levelSpread({true, true, true, true}), arctangentTable);
  CHECK(near(s.slope.length, 1.0f, 1e-5f) && share(s, 0) == 0.25f && share(s, 3) == 0.25f);
  CHECK(near(s.forces[0].force.y, -0.5f, 1e-6f) && near(s.forces[2].kept.y, -0.5f, 1e-6f));
  // a wheel in the air gives its share to its neighbour in the pair, and keeps nothing
  s = spreadOverWheels(levelSpread({false, true, true, true}), arctangentTable);
  CHECK(share(s, 0) == 0.0f && share(s, 1) == 0.5f && s.forces[0].kept.y == 0.0f);
  // a pair in the air gives its share to the other pair
  s = spreadOverWheels(levelSpread({false, false, true, true}), arctangentTable);
  CHECK(share(s, 0) == 0.0f && share(s, 1) == 0.0f && share(s, 2) == 0.5f && share(s, 3) == 0.5f);
  s = spreadOverWheels(levelSpread({true, true, false, false}), arctangentTable);
  CHECK(share(s, 1) == 0.5f && share(s, 2) == 0.0f && share(s, 3) == 0.0f);
  // no wheel touching: the front pair's answer stays (the rear is not looked at), so the rear pair has everything and its last wheel takes it
  s = spreadOverWheels(levelSpread({false, false, false, false}), arctangentTable);
  CHECK(share(s, 0) == 0.0f && share(s, 1) == 0.0f && share(s, 3) == 1.0f && share(s, 2) == 0.0f && s.forces[3].kept.y == 0.0f);
}

void testWheelRumble() {
  CHECK(rumbleActive(2, 4) && rumbleActive(3, 0) && !rumbleActive(1, 0) && !rumbleActive(4, 0) && !rumbleActive(2, 5));
  CHECK(pairMean(1.0f, 3.0f) == 2.0f && smallerMean(1.0f, 2.0f) == 1.0f && smallerMean(2.0f, 1.0f) == 1.0f && smallerMean(1.0f, 1.0f) == 1.0f);
  const RumbleLimits limits{0.5f, 0.25f, 2.0f};
  CHECK(!rumbleStrength(0.5f, limits));  // at the engage limit: not under it
  // -(mean + offset) = 0.75 under the cap: 0.75 * 200 / 2 = 75
  CHECK(rumbleStrength(-1.0f, limits) == 75u);
  // kept at the cap: -(-4 + 0.25) = 3.75 -> 2: 200
  CHECK(rumbleStrength(-4.0f, limits) == 200u);
  // a mean above minus the offset gives a negative strength, which the conversion makes zero
  CHECK(rumbleStrength(0.0f, limits) == 0u);
  CHECK(rumbleRaises(74, 75) && !rumbleRaises(75, 75));
}

void testCountdownBeep() {
  CHECK(countdownRuns(core::RaceMode::TimeAttack, 1) && !countdownRuns(core::RaceMode::FreeRun, 1) && !countdownRuns(core::RaceMode::TimeAttack, 0));
  CHECK(countdownAdvances(2, 2, 1, 3) && !countdownAdvances(2, 3, 1, 3) && !countdownAdvances(2, 2, 2, 3) && !countdownAdvances(2, 2, 1, 4));
  CHECK(countdownAdvances(-1, -1, 0, 0));  // the halfword is sign extended before it is compared with the word
  CHECK(countdownLooksForBeep(core::RaceMode::TimeAttack, 0, 3) && !countdownLooksForBeep(core::RaceMode::TwoPlayers, 0, 3) && !countdownLooksForBeep(core::RaceMode::TimeAttack, 1, 3) && !countdownLooksForBeep(core::RaceMode::TimeAttack, 0, 2));
  std::optional<Beep> beep = countdownBeep(300, 0);
  CHECK(beep && beep->sound == kBeepFirst && beep->flag == 1);
  beep = countdownBeep(900, 1);
  CHECK(beep && beep->sound == kBeepSecond && beep->flag == 0);
  CHECK(!countdownBeep(299, 0) && !countdownBeep(0, 0));
  CHECK(!countdownBeep(-300, 0));   // the remainder of a negative slot is negative
  CHECK(!countdownBeep(-900, 0));   // and a quotient below zero stops it first
}

void testCarUpdate() {
  CHECK(computerDriven(2) && computerDriven(3) && !computerDriven(1) && !computerDriven(-1));
  CHECK(playerStepRuns(0) && playerStepRuns(3) && !playerStepRuns(-1));
  CHECK(wrapCursor(2, 4) == 2 && wrapCursor(3, 4) == 3 && wrapCursor(4, 4) == 0 && wrapCursor(0, 0) == 0);
}

}  // namespace

int main() {
  testWheelRumble();
  testCountdownBeep();
  testCarUpdate();
  testWheelSpread();
  testNodeBits();
  testDetour();
  testExcursionMark();
  testSegment();
  testTrackKey();
  testLateralPush();
  testSegmentSearch();
  testSegmentChange();
  testApproach();
  testCarFrame();
  testCorneringPush();
  testRoadAlignment();
  testWheelOnCourse();
  testCarGround();
  testAimAhead();
  testWrapBy();
  testFollowAim();
  std::printf(g_failures ? "%d check(s) failed\n" : "course state tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
