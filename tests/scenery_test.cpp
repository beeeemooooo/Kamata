// The scenery objects' pool and step (src/sim/scenery.h, docs/behaviour/scenery-objects.md 3) over made-up events, skeletons and tracks: the rules of 3.2 (timed starts by lap code, ranged starts and stops, the
// nibble of the course, the modes, a full pool), the keyframes (conversion and wrap, the flagged bones' translations, the base, parent chains), the extra motions of 3.4, the end of an animation, the pause and the
// reset, and the light of 2.2. No byte of the game is in it; the real data is read by scenery_disc_test.cpp.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

#include "check.h"
#include "core/library_random.h"
#include "core/rotation.h"
#include "sim/draw_select_light.h"
#include "sim/scenery.h"
#include "sim/scenery_input.h"
#include "sim/sim_fault.h"

using namespace kamata;
using namespace kamata::sim;

int g_failures = 0;

namespace {

constexpr float kPi = 3.1415927f, kTwoPi = 6.2831855f;

bool near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance; }

// The angle a keyframe word stands for, in the game's order (3.3 step 1).
float angleOf(std::uint16_t word) {
  const float f = static_cast<float>(word);
  float r = (f + f) * kPi * 1.5258789e-05f;
  if (kPi < r) r -= kTwoPi;
  return r;
}

SceneryEvent timed(std::int32_t type, std::int32_t animation, std::array<std::int32_t, 4> nodesByLapCode, std::int32_t courses = 0x0FFF) {
  SceneryEvent e;
  e.courses = courses;
  e.nodes = {nodesByLapCode[0], -1, nodesByLapCode[1], -1, nodesByLapCode[2], -1, nodesByLapCode[3], -1};
  e.type = type;
  e.animation = animation;
  e.lightNodes = {10, 20, 30};
  return e;
}

SceneryEvent ranged(std::int32_t type, std::int32_t animation, std::array<std::int32_t, 6> ranges, std::int32_t courses = 0x0FFF) {
  SceneryEvent e;
  e.courses = courses;
  e.nodes = {ranges[0], ranges[1], ranges[2], ranges[3], ranges[4], ranges[5], -1, -1};
  e.type = type;
  e.animation = animation;
  e.lightNodes = {10, 20, 30};
  e.ranged = true;
  return e;
}

ScenerySkeleton skeleton(std::vector<std::int32_t> parents, std::vector<bool> translated) {
  ScenerySkeleton s;
  for (std::size_t k = 0; k < parents.size(); ++k) s.bones.push_back({parents[k], translated[k], {0.0f, 0.0f, 0.0f, 1.0f}});
  return s;
}

// The data every test starts from: the skeletons of the helicopter (type 0: three bones, the body translated), of the traffic types (5, 10 and 11: one bone), of the bird (type 2: three bones) and an
// animation of `frames` frames of one rotation triple and one translation triple.
SceneryData baseData(unsigned frames = 3) {
  SceneryData d;
  d.constants = {kPi, kTwoPi, 0.62831855f, 0.015707964f, 0.10471976f};
  d.angleStart = 1.0f;
  d.skeletons[0] = skeleton({-1, 0, 0}, {true, false, false});
  d.skeletons[2] = skeleton({-1, 0, 0}, {true, false, false});
  d.skeletons[3] = skeleton({-1}, {true});
  SceneryAnimation a;
  a.rotation = {1, frames, {}};
  a.translation = {1, frames, {1.0f, 2.0f, 3.0f}, 0.5f, {}};
  for (unsigned f = 0; f < frames; ++f) {
    for (std::uint16_t w : {std::uint16_t(1000 * (f + 1)), std::uint16_t(2000), std::uint16_t(3000)}) a.rotation.words.push_back(w);
    for (std::int16_t w : {std::int16_t(10 * (f + 1)), std::int16_t(-20), std::int16_t(30)}) a.translation.words.push_back(w);
  }
  d.animations.push_back(a);
  return d;
}

SceneryInput at(std::int32_t node, std::int32_t lap = 1, std::int32_t sub = 0) {
  SceneryInput in;
  in.node = node;
  in.lap = lap;
  in.lapThreshold = 3;
  in.courseSub = sub;
  in.randomState = 12345;
  return in;
}

bool aliveCount(const SceneryPool& pool, std::size_t expected) {
  std::size_t n = 0;
  for (const SceneryObject& o : pool.objects) n += o.alive ? 1 : 0;
  return n == expected;
}

void timedStartsAndTheLapCode() {
  SceneryData d = baseData();
  d.events = {timed(5, 0, {100, 200, 300, 400})};
  const auto startsAt = [&](std::int32_t node, std::int32_t lap) {
    SceneryPool pool;
    stepScenery(pool, d, at(node, lap));
    return pool.objects[0].alive;
  };
  CHECK(startsAt(200, 1) && !startsAt(100, 1) && !startsAt(201, 1));   // lap 1 is code 1: only the node that equals word 3
  CHECK(startsAt(100, 0) && !startsAt(200, 0));                        // lap 0 is code 0
  CHECK(startsAt(300, 2) && startsAt(300, 7) && !startsAt(200, 2));    // any other lap is code 2
  CHECK(startsAt(400, 3) && !startsAt(200, 3));                        // the lap that equals the threshold (3) is code 3
  SceneryInput lastLap = at(200, 1);
  lastLap.lapThreshold = 1;
  SceneryPool pool;
  stepScenery(pool, d, lastLap);
  CHECK(!pool.objects[0].alive);                                       // lap 1 on a one-lap race is code 3 (word 7 = 400)
  // The object is what the event says.
  SceneryPool started;
  stepScenery(started, d, at(200, 1, 1));
  CHECK(started.objects[0].alive && started.objects[0].type == 5 && started.objects[0].event == 0 && !started.objects[0].ranged && started.objects[0].lightNode == 20 && started.active[0] && started.slot[0] == 0);
}

void theNibbleOfTheCourse() {
  SceneryData d = baseData();
  d.events = {timed(5, 0, {100, 100, 100, 100}, 0x0010)};   // exists on course 1 only
  for (std::int32_t sub = 0; sub < 3; ++sub) {
    SceneryPool pool;
    stepScenery(pool, d, at(100, 0, sub));
    CHECK(pool.objects[0].alive == (sub == 1));
  }
  d.events[0].courses = static_cast<std::int16_t>(0xF010);   // a negative halfword: the nibble of course 1 is still 1
  SceneryPool negative;
  stepScenery(negative, d, at(100, 0, 1));
  CHECK(negative.objects[0].alive);
}

void rangedStartAndStop() {
  SceneryData d = baseData();
  d.events = {ranged(5, 0, {10, 20, -1, -1, 50, 60})};
  SceneryPool pool;
  stepScenery(pool, d, at(9));
  CHECK(!pool.objects[0].alive);
  stepScenery(pool, d, at(10));
  CHECK(pool.objects[0].alive && pool.objects[0].ranged);
  stepScenery(pool, d, at(55));   // in the third range
  CHECK(pool.objects[0].alive && pool.active[0]);
  stepScenery(pool, d, at(61));   // out of every range: the object is freed and the event can start again
  CHECK(!pool.objects[0].alive && !pool.active[0]);
  stepScenery(pool, d, at(20));
  CHECK(pool.objects[0].alive);
  // A range with `from` of -1 holds no node, and one with a `to` of -1 holds every node from `from` up (the compare is unsigned).
  d.events = {ranged(5, 0, {-1, 100, -1, -1, -1, -1}), ranged(5, 0, {30, -1, -1, -1, -1, -1})};
  SceneryPool second;
  stepScenery(second, d, at(0));
  CHECK(aliveCount(second, 0));
  stepScenery(second, d, at(5000));
  CHECK(aliveCount(second, 1) && second.objects[0].event == 1);
}

void theModes() {
  SceneryData d = baseData();
  d.events = {timed(5, 0, {100, 100, 100, 100}), ranged(5, 0, {0, 200, -1, -1, -1, -1}), timed(10, 0, {1, 1, 1, 1}), timed(11, 0, {2, 2, 2, 2})};
  d.skeletons[3] = skeleton({-1}, {true});
  SceneryInput in = at(100, 0);
  in.raceMode = core::RaceMode::FreeRun;   // the timed events do not start in modes 3 and 4
  SceneryPool pool;
  stepScenery(pool, d, in);
  CHECK(aliveCount(pool, 1) && pool.objects[0].event == 1);
  in.raceMode = core::RaceMode::NinetyNineTrial;
  SceneryPool four;
  stepScenery(four, d, in);
  CHECK(aliveCount(four, 1) && four.objects[0].event == 1);
  in.raceMode = core::RaceMode::TwoPlayers;   // only the types 10 and 11 start, and at once, wherever the car is
  SceneryPool six;
  stepScenery(six, d, in);
  CHECK(aliveCount(six, 2) && six.objects[0].type == 10 && six.objects[1].type == 11);
  // The demo (mode 8) takes the lap modulo 4 as its lap code (the caller gives the node): lap 5 starts what lap 1 does, lap 4 what lap 0 does.
  for (const std::int32_t lap : {4, 5}) {
    sim::SceneryInput eightIn = in, plainIn = in;
    eightIn.raceMode = core::RaceMode::Demo, eightIn.lap = lap;
    plainIn.raceMode = core::RaceMode::GrandPrix, plainIn.lap = lap - 4;
    SceneryPool eight, plain;
    stepScenery(eight, d, eightIn);
    stepScenery(plain, d, plainIn);
    for (std::size_t slot = 0; slot < sim::kSceneryPool; ++slot) CHECK(eight.objects[slot].alive == plain.objects[slot].alive && eight.objects[slot].event == plain.objects[slot].event);
  }
  SceneryPool noEvents;
  stepScenery(noEvents, SceneryData{}, in);   // a course with no events does nothing, in any mode
  CHECK(aliveCount(noEvents, 0));
  // A start on a course the events have no light node for is refused.
  bool refused = false;
  try {
    SceneryPool pool3;
    d.events[0].courses = 0x7FFF;
    stepScenery(pool3, d, at(100, 0, 3));
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
}

void aFullPoolStartsNothing() {
  SceneryData d = baseData();
  d.events = {ranged(5, 0, {0, 100, -1, -1, -1, -1})};
  SceneryPool pool;
  for (SceneryObject& o : pool.objects) o.alive = true;   // slots taken by objects of events that are gone
  stepScenery(pool, d, at(5));
  CHECK(!pool.active[0]);   // the event stays inactive and asks again
  pool.objects[17].alive = false;
  stepScenery(pool, d, at(5));
  CHECK(pool.active[0] && pool.slot[0] == 17 && pool.objects[17].event == 0 && pool.objects[17].alive);
}

void theResetClearsThePool() {
  SceneryData d = baseData();
  d.events = {ranged(5, 0, {0, 100, -1, -1, -1, -1})};
  SceneryPool pool;
  stepScenery(pool, d, at(5));
  CHECK(aliveCount(pool, 1));
  SceneryInput in = at(500);
  in.reset = true;
  stepScenery(pool, d, in);
  CHECK(aliveCount(pool, 0) && !pool.active[0]);
  SceneryPool empty;
  empty.objects[3].alive = true;
  empty.active[3] = true;
  stepScenery(empty, SceneryData{}, in);   // the reset comes before the table's emptiness is looked at
  CHECK(aliveCount(empty, 0) && !empty.active[3]);
}

void keyframesAndBones() {
  SceneryData d = baseData();
  d.skeletons[3] = skeleton({-1}, {true});
  d.events = {timed(5, 0, {0, 0, 0, 0})};
  SceneryPool pool;
  stepScenery(pool, d, at(0, 0));
  const SceneryObject& o = pool.objects[0];
  // Frame 0: the rotation words (1000, 2000, 3000) as angles, the translation triple (10, -20, 30) times the scale 0.5 and the base (1, 2, 3) added to bone 0.
  CHECK(o.bones[0].rotation.x == angleOf(1000) && o.bones[0].rotation.y == angleOf(2000) && o.bones[0].rotation.z == angleOf(3000));
  CHECK(o.bones[0].translation.x == 5.0f + 1.0f && o.bones[0].translation.y == -10.0f + 2.0f && o.bones[0].translation.z == 15.0f + 3.0f && o.bones[0].translation.w == 1.0f);
  CHECK(o.frame == 1 && o.boneCount == 1 && !o.lit);   // the bone count the draw picks a part's bone by; the light is made after the step
  stepScenery(pool, d, at(0, 0));
  CHECK(o.bones[0].rotation.x == angleOf(2000) && o.bones[0].translation.x == 10.0f + 1.0f);   // the base is added to the new translation, not on top of the old
  // Words above half a turn are lowered by a full turn.
  d.animations[0].rotation.words[0] = 40000;
  d.animations[0].rotation.words[1] = 65535;
  SceneryPool wrapped;
  stepScenery(wrapped, d, at(0, 0));
  CHECK(wrapped.objects[0].bones[0].rotation.x < 0.0f && wrapped.objects[0].bones[0].rotation.x == angleOf(40000) && near(wrapped.objects[0].bones[0].rotation.x, 80000.0f * kPi / 65536.0f - kTwoPi));
  CHECK(near(wrapped.objects[0].bones[0].rotation.y, -0.0001f, 1e-3f));
}

void flaggedBonesTakeTheTranslationsInOrder() {
  SceneryData d = baseData();
  d.skeletons[3] = skeleton({-1, 0, 1}, {true, false, true});
  d.skeletons[3].bones[1].rest = {7.0f, 8.0f, 9.0f, 1.0f};
  d.animations[0].rotation = {3, 1, {100, 200, 300, 400, 500, 600, 700, 800, 900}};
  d.animations[0].translation = {2, 1, {0.0f, 0.0f, 0.0f}, 2.0f, {1, 2, 3, 4, 5, 6}};
  d.events = {timed(5, 0, {0, 0, 0, 0})};
  SceneryPool pool;
  stepScenery(pool, d, at(0, 0));
  const SceneryObject& o = pool.objects[0];
  CHECK(o.bones[0].translation.x == 2.0f && o.bones[0].translation.z == 6.0f);                                             // the first triple
  CHECK(o.bones[1].translation.x == 7.0f && o.bones[1].translation.y == 8.0f && o.bones[1].translation.z == 9.0f);         // not flagged: the rest pose
  CHECK(o.bones[2].translation.x == 8.0f && o.bones[2].translation.y == 10.0f && o.bones[2].translation.z == 12.0f);       // the second triple
  CHECK(o.bones[2].rotation.y == angleOf(800));                                                                            // the rotation triples are one a bone
  // A bone past the rotation track's bones keeps its rotation (zero from the bind).
  d.animations[0].rotation = {1, 1, {100, 200, 300}};
  SceneryPool short_;
  stepScenery(short_, d, at(0, 0));
  CHECK(short_.objects[0].bones[0].rotation.x == angleOf(100) && short_.objects[0].bones[1].rotation.x == 0.0f && short_.objects[0].bones[2].rotation.z == 0.0f);
}

void worldMatricesFollowTheParents() {
  SceneryData d = baseData();
  // Bone 0 turned a quarter about z at (100, 0, 0); bone 1, its child, at (1, 0, 0) in its parent's frame; bone 2, the child of bone 1, at (0, 2, 0).
  d.skeletons[3] = skeleton({-1, 0, 1}, {true, true, true});
  d.animations[0].rotation = {3, 1, {0, 0, 16384, 0, 0, 0, 0, 0, 0}};
  d.animations[0].translation = {3, 1, {0.0f, 0.0f, 0.0f}, 1.0f, {100, 0, 0, 1, 0, 0, 0, 2, 0}};
  d.events = {timed(5, 0, {0, 0, 0, 0})};
  SceneryPool pool;
  stepScenery(pool, d, at(0, 0));
  const SceneryObject& o = pool.objects[0];
  CHECK(near(o.bones[0].world.row[3].x, 100.0f) && near(o.bones[0].world.row[3].y, 0.0f));
  // The quarter turn about z takes the child's (1, 0, 0) to (0, 1, 0): its world translation is the parent's plus that.
  CHECK(near(o.bones[1].world.row[3].x, 100.0f) && near(o.bones[1].world.row[3].y, 1.0f) && near(o.bones[1].world.row[3].z, 0.0f));
  // The grandchild's (0, 2, 0) is taken by the same turn to (-2, 0, 0).
  CHECK(near(o.bones[2].world.row[3].x, 98.0f) && near(o.bones[2].world.row[3].y, 1.0f));
  CHECK(near(o.bones[1].world.row[0].x, 0.0f) && near(o.bones[1].world.row[0].y, 1.0f));   // the child's x axis is the parent's turned y
  // A bone with no parent is not moved by another: with every parent -1 the worlds are the locals.
  d.skeletons[3] = skeleton({-1, -1, -1}, {true, true, true});
  SceneryPool flat;
  stepScenery(flat, d, at(0, 0));
  CHECK(near(flat.objects[0].bones[1].world.row[3].x, 1.0f) && near(flat.objects[0].bones[2].world.row[3].y, 2.0f));
}

void theRotorsAndTheSharedAngle() {
  SceneryData d = baseData(20);
  d.skeletons[3] = skeleton({-1}, {true});
  d.events = {timed(0, 0, {0, 0, 0, 0}), timed(10, 0, {0, 0, 0, 0}), timed(10, 0, {0, 0, 0, 0}), timed(11, 0, {0, 0, 0, 0})};
  SceneryPool pool;
  SceneryInput in = at(0, 0);
  stepScenery(pool, d, in);
  // Objects are stepped in type order, then slot order: the helicopter (slot 0), the two of type 10 (slots 1 and 2), the one of type 11 (slot 3).
  const SceneryObject& helicopter = pool.objects[0];
  CHECK(near(helicopter.bones[1].rotation.y, 0.62831855f, 1e-6f) && helicopter.bones[1].rotation.x == 0.0f && helicopter.bones[1].rotation.z == 0.0f);
  CHECK(near(helicopter.bones[2].rotation.x, 0.62831855f, 1e-6f) && helicopter.bones[2].rotation.y == 0.0f);
  // The angle starts at the data's 1.0, falls for each object of type 10, then grows for the type 11.
  const float afterFirst = 1.0f - 0.015707964f, afterSecond = afterFirst - 0.015707964f, afterThird = afterSecond + 0.10471976f;
  CHECK(pool.objects[1].bones[0].rotation.y == afterFirst && pool.objects[2].bones[0].rotation.y == afterSecond && pool.objects[3].bones[0].rotation.y == afterThird && pool.angle == afterThird);
  CHECK(pool.objects[1].bones[0].rotation.x == 0.0f && pool.objects[1].bones[0].rotation.z == 0.0f);
  // The rotors carry their angles from field to field and come back at a half turn; the angle is taken from the data once.
  for (int i = 0; i < 5; ++i) stepScenery(pool, d, in);   // six fields in all: 6 x 0.628 is past a half turn
  CHECK(near(helicopter.bones[1].rotation.y, 6.0f * 0.62831855f - kTwoPi, 1e-4f) && helicopter.bones[1].rotation.y < 0.0f);
  SceneryInput other = in;
  other.randomState = 99;
  stepScenery(pool, d, other);
  CHECK(pool.random.state == 12345);   // seeded at the first step only
}

void theBirdsBeatTheirWings() {
  SceneryData d = baseData(8);
  d.events = {timed(2, 0, {0, 0, 0, 0}), timed(9, 0, {0, 0, 0, 0})};
  // The two sets of beats: the accented track holds two frames, the plain one three; bones 1 and 2 take triples 1 and 2 of the beat's frame.
  for (SceneryData::WingBeat& beat : d.wingBeats) {
    beat.accent = {3, 2, {0, 0, 0, 10, 11, 12, 20, 21, 22, 0, 0, 0, 30, 31, 32, 40, 41, 42}};
    beat.plain = {3, 3, {0, 0, 0, 50, 51, 52, 60, 61, 62, 0, 0, 0, 70, 71, 72, 80, 81, 82, 0, 0, 0, 90, 91, 92, 100, 101, 102}};
  }
  d.skeletons[4] = skeleton({-1, 0, 0}, {true, false, false});
  SceneryPool pool;
  SceneryInput in = at(0, 0);
  core::LibraryRandomStream expected{in.randomState};
  stepScenery(pool, d, in);
  const std::uint32_t firstPick = expected.value() % 15;
  const bool accentedFirst = firstPick == 0 || firstPick == 4 || firstPick == 8;   // type 2: indexes 0, 4 and 8 are the accented entry
  const std::uint32_t secondPick = expected.value() % 15;
  const bool accentedSecond = secondPick == 3 || secondPick == 7 || secondPick == 11;   // type 9: indexes 3, 7 and 11
  const SceneryObject& first = pool.objects[0];
  const SceneryObject& second = pool.objects[1];
  CHECK(first.wingPlain == !accentedFirst && second.wingPlain == !accentedSecond);
  const auto word = [&](bool accented, std::uint16_t ifAccented, std::uint16_t ifPlain) { return accented ? ifAccented : ifPlain; };
  CHECK(first.bones[1].rotation.x == angleOf(word(accentedFirst, 10, 50)) && first.bones[2].rotation.x == angleOf(word(accentedFirst, 20, 60)) && first.wingFrame == 1);
  stepScenery(pool, d, in);   // the second frame of the beat: no draw of the random stream
  CHECK(first.bones[1].rotation.x == angleOf(word(accentedFirst, 30, 70)) && first.bones[2].rotation.x == angleOf(word(accentedFirst, 40, 80)));
  CHECK(pool.random.state == expected.state);
  // An accented beat has two frames and comes back to 0 now; a plain one has three. The field after, the objects at frame 0 pick again.
  CHECK(first.wingFrame == (accentedFirst ? 0 : 2) && second.wingFrame == (accentedSecond ? 0 : 2));
  stepScenery(pool, d, in);
  for (int draws = (accentedFirst ? 1 : 0) + (accentedSecond ? 1 : 0); draws > 0; --draws) (void)expected.value();
  CHECK(pool.random.state == expected.state);
  // Bone 0 is not a wing: it follows the animation.
  CHECK(first.bones[0].rotation.x == angleOf(3000));
}

void aTimedObjectEndsWithItsAnimation() {
  SceneryData d = baseData(2);
  d.events = {timed(5, 0, {50, 50, 50, 50})};
  SceneryPool pool;
  stepScenery(pool, d, at(50, 0));
  CHECK(pool.objects[0].alive && pool.objects[0].frame == 1 && pool.active[0]);
  stepScenery(pool, d, at(50, 0));
  CHECK(!pool.objects[0].alive && !pool.active[0]);   // its second frame was its last: the slot is free and the event can start again
  stepScenery(pool, d, at(50, 0));
  CHECK(pool.objects[0].alive && pool.objects[0].frame == 1);
}

void aRangedObjectLoopsAndAPauseHoldsEverything() {
  SceneryData d = baseData(2);
  d.events = {ranged(5, 0, {0, 100, -1, -1, -1, -1})};
  SceneryPool pool;
  stepScenery(pool, d, at(5));
  CHECK(pool.objects[0].alive && pool.objects[0].frame == 1);
  stepScenery(pool, d, at(5));
  CHECK(pool.objects[0].alive && pool.objects[0].frame == 0);   // looped
  SceneryInput held = at(5);
  held.paused = true;
  stepScenery(pool, d, held);
  CHECK(pool.objects[0].frame == 0);
  stepScenery(pool, d, at(5));
  CHECK(pool.objects[0].frame == 1);
  // A timed object whose step the pause skips does not end either, and the events still run.
  d.events = {timed(5, 0, {50, 50, 50, 50})};
  d.animations[0] = baseData(1).animations[0];
  SceneryPool timedPool;
  stepScenery(timedPool, d, at(50, 0));   // a one-frame animation ends the field it starts in
  CHECK(!timedPool.objects[0].alive);
  SceneryPool heldPool;
  SceneryInput holding = at(50, 0);
  holding.paused = true;
  stepScenery(heldPool, d, holding);
  CHECK(heldPool.objects[0].alive && heldPool.objects[0].frame == 0);
}

// 3.1: the words the step reads: car 0's node and lap (not the viewer's), the hub's words, the pause word, and the flyover's counter being 1 as the reset.
void theInputComesFromTheState() {
  auto state = std::make_unique<SimState>();
  state->cars[0].node = 7;
  state->cars[0].lap = 2;
  state->race.lapThreshold = 3;
  state->race.raceMode = 4;
  state->race.courseSub = 1;
  state->libraryRandom = 99;
  SceneryInput in = sceneryInputOf(*state);
  CHECK(in.node == 7 && in.lap == 2 && in.lapThreshold == 3 && in.raceMode == core::RaceMode::NinetyNineTrial && in.courseSub == 1 && in.randomState == 99 && !in.reset && !in.paused);
  state->race.padsHeld = 1;
  state->intro.counter = 1;
  in = sceneryInputOf(*state);
  CHECK(in.reset && in.paused);
  state->intro.counter = 2;
  CHECK(!sceneryInputOf(*state).reset);
}

// 3.3 step 5: the game applies the object's own root (rotation zero, translation zero) to every bone's world matrix; the step leaves it out because it is the identity, exactly, in the game's sine polynomial.
void theRootOfAnObjectIsTheIdentity() {
  core::Mat4 root = core::identity();
  root = core::rotateRows(core::rotationZ(0.0f), root);
  root = core::rotateRows(core::rotationY(0.0f), root);
  root = core::rotateRows(core::rotationX(0.0f), root);
  root = core::translated(root, {0.0f, 0.0f, 0.0f, 1.0f});
  const core::Mat4 identity = core::identity();
  bool same = true;
  for (int r = 0; r < 4; ++r) same = same && root.row[r].x == identity.row[r].x && root.row[r].y == identity.row[r].y && root.row[r].z == identity.row[r].z && root.row[r].w == identity.row[r].w;
  CHECK(same);
}

void theLightOfAnObject() {
  LightData light;
  light.nodeCount = 4;
  const auto matrix = [](float v) { return core::Mat4{{{v, v, v, v}, {v, v, v, v}, {v, v, v, v}, {v, v, v, v}}}; };
  light.directions = {matrix(10.0f), matrix(20.0f)};
  light.colours = {matrix(1.0f), matrix(3.0f)};
  light.runsA = {0, 4};
  light.runsB = {1, 4};
  light.stations[2] = {0xF8, 0x01};   // nodes 0 and 1: 8 and 15 sixteenths... (low nibble first: node 0 is 8, node 1 is 15, node 2 is 1, node 3 is 0)
  const SceneryLight lit = sceneryLight(light, 1);
  const float w = 15.0f / 15.0f;
  CHECK(lit.directions.row[0].x == 10.0f * (1.0f - w) + 20.0f * w && lit.colours.row[3].w == 1.0f * (1.0f - w) + 3.0f * w);
  const SceneryLight half = sceneryLight(light, 0);
  const float h = 8.0f / 15.0f;
  CHECK(half.directions.row[1].z == 10.0f * (1.0f - h) + 20.0f * h);
  bool refused = false;
  try {
    (void)sceneryLight(light, 4);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
}

// The light of the live objects (2.2), made after the step: `sceneryLight` at each object's own node, none for a course with no light, a node outside the light refused.
void theObjectsAreLitAfterTheStep() {
  LightData light;
  light.nodeCount = 40;
  const auto matrix = [](float v) { return core::Mat4{{{v, v, v, v}, {v, v, v, v}, {v, v, v, v}, {v, v, v, v}}}; };
  light.directions = {matrix(10.0f), matrix(20.0f)};
  light.colours = {matrix(1.0f), matrix(3.0f)};
  light.runsA = {0, 40};
  light.runsB = {1, 40};
  light.stations[2].assign(20, 0xFF);   // nibbles of 15 at every node: the weight is one
  SceneryData d = baseData();
  d.events = {timed(5, 0, {0, 0, 0, 0}), timed(10, 0, {0, 0, 0, 0})};
  SceneryPool pool;
  stepScenery(pool, d, at(0, 0, 1));   // course sub 1: the light nodes 20 of both events
  lightScenery(pool, LightData{});     // a course with no light leaves the objects unlit
  CHECK(!pool.objects[0].lit && !pool.objects[1].lit);
  lightScenery(pool, light);
  CHECK(pool.objects[0].lit && pool.objects[1].lit && !pool.objects[2].lit);
  CHECK(pool.objects[0].lightNode == 20 && pool.objects[0].light.directions.row[0].x == 20.0f && pool.objects[1].light.colours.row[2].y == 3.0f);
  pool.objects[1].lightNode = 40;
  bool refused = false;
  try {
    lightScenery(pool, light);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
}

}  // namespace

// The calls a step makes on the positional sound (scenery-objects.md 7): every live object's word after its step, word 3 after word 2, and a stop when a timed object ends (after that field's call)
// or a ranged one leaves its ranges; the types with no word (5: traffic) make none.
struct SoundCallLog final : ScenerySoundCalls {
  std::vector<std::pair<char, std::int32_t>> calls;
  void emit(std::int32_t word, const core::Vec4&) override { calls.emplace_back('e', word); }
  void stop(std::int32_t word) override { calls.emplace_back('s', word); }
};

void theStepCallsTheSound() {
  using Calls = std::vector<std::pair<char, std::int32_t>>;
  SceneryData d = baseData(2);
  d.events = {timed(3, 0, {50, 50, 50, 50})};   // type 3: word 2 (and 3)
  SceneryPool pool;
  SoundCallLog log;
  stepScenery(pool, d, at(50, 0), log);
  CHECK((log.calls == Calls{{'e', 2}, {'e', 3}}));
  log.calls.clear();
  stepScenery(pool, d, at(50, 0), log);   // the last frame: the sound of the field, then the stop
  CHECK(!pool.objects[0].alive && (log.calls == Calls{{'e', 2}, {'e', 3}, {'s', 2}, {'s', 3}}));
  // A ranged helicopter (word 0): a stop when it leaves its ranges, no call after.
  d.events = {ranged(0, 0, {0, 100, -1, -1, -1, -1})};
  SceneryPool ranged0;
  SoundCallLog rangedLog;
  stepScenery(ranged0, d, at(5), rangedLog);
  stepScenery(ranged0, d, at(200), rangedLog);
  CHECK((rangedLog.calls == Calls{{'e', 0}, {'s', 0}}));
  // Held pads: no step, but the sound is still called.
  SceneryPool heldPool;
  SoundCallLog heldLog;
  SceneryInput holding = at(5);
  holding.paused = true;
  stepScenery(heldPool, d, holding, heldLog);
  CHECK((heldLog.calls == Calls{{'e', 0}}));
  // Traffic (type 5) has no word.
  d.events = {ranged(5, 0, {0, 100, -1, -1, -1, -1})};
  SceneryPool traffic;
  SoundCallLog trafficLog;
  stepScenery(traffic, d, at(5), trafficLog);
  stepScenery(traffic, d, at(200), trafficLog);
  CHECK(trafficLog.calls.empty());
}

int main() {
  timedStartsAndTheLapCode();
  theStepCallsTheSound();
  theNibbleOfTheCourse();
  rangedStartAndStop();
  theModes();
  aFullPoolStartsNothing();
  theResetClearsThePool();
  keyframesAndBones();
  flaggedBonesTakeTheTranslationsInOrder();
  worldMatricesFollowTheParents();
  theRotorsAndTheSharedAngle();
  theBirdsBeatTheirWings();
  aTimedObjectEndsWithItsAnimation();
  aRangedObjectLoopsAndAPauseHoldsEverything();
  theInputComesFromTheState();
  theRootOfAnObjectIsTheIdentity();
  theLightOfAnObject();
  theObjectsAreLitAfterTheStep();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
