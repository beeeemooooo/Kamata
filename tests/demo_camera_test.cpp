// The demo camera's pieces (src/sim/demo_camera.h, demo_camera_step.h; docs/behaviour/demo-camera.md) over hand-worked values: the range test, the binary search over a section's entries, the section a
// record picks from, the record's step (hold, start, play, pick again), the byte for the sound driver, and the stage's words (the cut flags, the random switch of the car, the wrong way, the refusals).
// The match against the game's own words is `v4_demo_camera_lockstep` over the whole first demo and `demo_v0` (the functions against the generated ones).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include "check.h"
#include "core/angle.h"
#include "core/atan_table.h"
#include "core/race_mode.h"
#include "sim/camera_pose.h"
#include "sim/cars_by_ref.h"
#include "sim/demo_camera.h"
#include "sim/demo_camera_step.h"
#include "sim/sim_fault.h"
#include "sim/view_run.h"

using namespace kamata;
using namespace kamata::sim;

int g_failures = 0;
ShakeState g_shake;   // the smoothed pair the shake keeps: the tests that play no shaking shot never move it

namespace {

template <class F>
bool throws(F f) {
  try {
    f();
  } catch (const SimFault&) {
    return true;
  }
  return false;
}
#define CHECK_THROWS(expr) CHECK(throws([&] { (void)(expr); }))

CameraConstants constants() {
  CameraConstants k;
  k.farDistance = 65535.0f;
  k.focal = 530.0f;
  k.laneScaleNegative = k.laneScalePositive = k.nodeSearchScale = k.nearRatio = 0.01f;
  k.demoDefaultSpan = 2.0f;
  k.demoTickScale = 1.0f;
  return k;
}

// A straight course of `count` nodes 100 apart along x (as the flyover's test makes it), a road 10 units wide.
Course straightCourse(std::int32_t count) {
  Course c;
  for (std::int32_t i = 0; i < count; ++i) {
    CourseNode n{};
    n.point = {100.0f * static_cast<float>(i), 7.0f, 0.0f, 0.0f};
    n.lanePoints[0].offset = {0, 0, -500};
    n.lanePoints[5].offset = {0, 0, 500};
    n.lanePoints[2].offset = {0, 0, -400};
    n.lanePoints[3].offset = {0, 0, 400};
    c.nodes.push_back(n);
  }
  return c;
}

DemoEntry entryOf(std::uint16_t first, std::uint16_t last, float margin, bool moving, float span = 0.0f) {
  DemoEntry e;
  e.firstNode = first;
  e.lastNode = last;
  e.shot.nodeHint = margin;
  e.shot.moving = moving;
  e.shot.from.eye = {1000.0f, -50.0f, 0.0f, 600.0f};
  e.shot.from.target = {1000.0f, -50.0f, 80.0f, 0.0f};
  e.shot.to = e.shot.from;
  e.span = span;
  return e;
}

// Three sections of entries on a course of 10 nodes, the entries going down the node numbers: 8 to 6, 5 to 3 and 2 to 0 (the first is a shot that moves, the others do not).
DemoPath path() {
  DemoPath p;
  for (auto& section : p.sections) section = {entryOf(8, 6, 0.5f, true, 2.0f), entryOf(5, 3, 0.5f, false), entryOf(2, 0, 0.5f, false)};
  return p;
}

void theRangeTestSaysWhereTheCarStands() {
  // The course runs forwards: the car enters the range 10 to 5 at node 5 and is past the margin 1.5 from fraction 6.5 on.
  CHECK(demoSpanOf(1.5f, 0.0f, 100, 10, 5, 7, true) == DemoSpan::PastMargin);
  CHECK(demoSpanOf(1.5f, 0.4f, 100, 10, 5, 6, true) == DemoSpan::BeforeMargin);   // 6.4 <= 6.5
  CHECK(demoSpanOf(1.5f, 0.5f, 100, 10, 5, 6, true) == DemoSpan::BeforeMargin);   // 6.5 <= 6.5: the comparison is not strict
  CHECK(demoSpanOf(1.5f, 0.6f, 100, 10, 5, 6, true) == DemoSpan::PastMargin);
  CHECK(demoSpanOf(1.5f, 0.0f, 100, 10, 5, 11, true) == DemoSpan::Outside && demoSpanOf(1.5f, 0.0f, 100, 10, 5, 4, true) == DemoSpan::Outside);
  CHECK(demoSpanOf(1.5f, 0.0f, 100, 10, 5, 10, true) == DemoSpan::PastMargin && demoSpanOf(1.5f, 0.0f, 100, 10, 5, 5, true) == DemoSpan::BeforeMargin);   // both ends are inside
  // The other way round: the car enters at node 10 and is past the margin below 8.5.
  CHECK(demoSpanOf(1.5f, 0.4f, 100, 10, 5, 8, false) == DemoSpan::PastMargin);    // 8.4 < 8.5
  CHECK(demoSpanOf(1.5f, 0.5f, 100, 10, 5, 8, false) == DemoSpan::BeforeMargin);  // 8.5 < 8.5 is false
  CHECK(demoSpanOf(1.5f, 0.0f, 100, 10, 5, 9, false) == DemoSpan::BeforeMargin);
  // A range that wraps the ring: 2 to 98 of 100 nodes holds 99, 0, 1 and 2 (taken as 102, 100, 101 and 102) and not 50.
  CHECK(demoSpanOf(0.5f, 0.0f, 100, 2, 98, 99, true) == DemoSpan::PastMargin);
  CHECK(demoSpanOf(0.5f, 0.0f, 100, 2, 98, 1, true) == DemoSpan::PastMargin);
  CHECK(demoSpanOf(0.5f, 0.0f, 100, 2, 98, 50, true) == DemoSpan::Outside);
  CHECK(demoSpanOf(0.5f, 0.0f, 100, 2, 98, 98, true) == DemoSpan::BeforeMargin);
}

void theSearchFindsTheEntryANodeIsIn() {
  const std::vector<DemoEntry> entries = {entryOf(90, 61, 0, false), entryOf(60, 31, 0, false), entryOf(30, 11, 0, false), entryOf(10, 0, 0, false)};
  CHECK(demoEntryAt(entries, 60) == 1 && demoEntryAt(entries, 61) == 0 && demoEntryAt(entries, 70) == 0 && demoEntryAt(entries, 90) == 0);
  CHECK(demoEntryAt(entries, 5) == 3 && demoEntryAt(entries, 10) == 3 && demoEntryAt(entries, 11) == 2 && demoEntryAt(entries, 0) == 3);
  CHECK(demoEntryAt(entries, 95) == 3);   // above every entry: the last, as the game's search wraps
  CHECK(demoEntryAt(std::vector<DemoEntry>{entryOf(5, 0, 0, false)}, 3) == 0);
}

void aRecordPicksFromTheSectionOfItsViewAndTheCarsLap() {
  CHECK(demoSectionOf(0, 1) == 2 && demoSectionOf(0, 2) == 3 && demoSectionOf(0, 3) == 2 && demoSectionOf(0, 0) == 2 && demoSectionOf(0, -4) == 2);
  CHECK(demoSectionOf(1, 1) == 1 && demoSectionOf(1, 2) == 1);
}

void aRecordHoldsStartsPlaysAndPicksAgain() {
  const DemoPath p = path();
  const CameraConstants k = constants();
  const DemoCourseWords course{10, true};
  DemoRecord record;
  // Node 7 is in the first entry (8 to 6; margin 0.5, so the car is past it above 6.5): the record picks it at once and the moving shot starts.
  stepDemoRecord(record, 0, {7, 0.0f, 1}, p, course, k);
  CHECK(record.picked && record.section == 2 && record.entry == 0 && record.state == kDemoRecordMoving && record.counter == 1);
  CHECK(record.eased == 0.5f);   // (1 * 1.0) / the entry's span 2.0, eased by 0 and 0
  stepDemoRecord(record, 0, {7, 0.0f, 1}, p, course, k);
  CHECK(!record.picked && record.counter == 2 && record.eased == 1.0f);
  stepDemoRecord(record, 0, {7, 0.0f, 1}, p, course, k);
  CHECK(record.counter == 3 && record.eased == 1.0f);   // held at 1 by the ease
  // The car leaves the range: the record picks again, holds, and clears its counter and parameter.
  stepDemoRecord(record, 0, {4, 0.0f, 1}, p, course, k);
  CHECK(record.picked && record.entry == 1 && record.state == kDemoRecordHolding && record.counter == 0 && record.eased == 0.0f);
  // The second entry does not move, so the car in it only holds it; the lap's parity moves the first record to section 3, and the second record is section 1's.
  stepDemoRecord(record, 0, {4, 0.9f, 1}, p, course, k);
  CHECK(!record.picked && record.state == kDemoRecordHolding && record.eased == 0.0f);
  stepDemoRecord(record, 0, {9, 0.0f, 2}, p, course, k);
  CHECK(record.picked && record.section == 3 && record.entry == 2);   // node 9 is above every entry: the last
  DemoRecord second;
  stepDemoRecord(second, 1, {1, 0.0f, 3}, p, course, k);
  CHECK(second.section == 1 && second.entry == 2);
  // A moving shot with no span of its own takes the default one.
  DemoPath q = p;
  q.sections[1][0].span = 0.0f;
  DemoRecord defaulted;
  stepDemoRecord(defaulted, 0, {7, 0.0f, 1}, q, course, k);
  CHECK(defaulted.eased == 0.5f);
  q.sections[1][0].span = 4.0f;
  DemoRecord slow;
  stepDemoRecord(slow, 0, {7, 0.0f, 1}, q, course, k);
  CHECK(slow.eased == 0.25f);
  // A section with no entries is refused.
  q.sections[1].clear();
  DemoRecord none;
  CHECK_THROWS(stepDemoRecord(none, 0, {7, 0.0f, 1}, q, course, k));
}

void theNoticeByteFollowsTheRecordsSwitchAndLevel() {
  ShotEffects fx;
  CHECK(demoShotNotice(fx, true, 9) == 9);   // no switch: the byte stays
  fx.notice = true;
  fx.noticeLevel = 0;
  CHECK(demoShotNotice(fx, false, 9) == 1);
  fx.noticeLevel = 1;
  CHECK(demoShotNotice(fx, false, 9) == 2);
  fx.noticeLevel = 2;
  CHECK(demoShotNotice(fx, false, 9) == 9);   // levels 2 and 3 are stored only at the tick the entry was picked
  CHECK(demoShotNotice(fx, true, 9) == 3);
  fx.noticeLevel = 3;
  CHECK(demoShotNotice(fx, true, 9) == 4);
}

DemoCar carOn(std::int32_t node, std::int32_t lap = 1) {
  DemoCar car;
  car.node = node;
  car.lap = lap;
  car.view.bodyPosition = {100.0f * static_cast<float>(node) * 16.0f, 0.0f, 0.0f, 1.0f};
  car.matrix = core::identity();
  car.movingAlong = 1;
  car.facingAlong = 1;
  return car;
}

DemoCameraInput inputOf(const std::vector<DemoCar>& cars) {
  DemoCameraInput in;
  in.raceMode = kamata::core::RaceMode::Demo;
  in.reverse = 1;
  in.positionScale = 16.0f;
  in.cars = cars;
  return in;
}

void theStageCutsAtTheFirstTickAndPosesTheShot() {
  const DemoPath p = path();
  const Course course = straightCourse(10);
  const CameraConstants k = constants();
  const std::vector<DemoCar> cars = {carOn(7), carOn(4), carOn(1)};
  DemoCameraState demo;
  CameraState camera;
  core::LibraryRandomStream random{1};
  stepDemoCameraStage(demo, camera, p, course, k, inputOf(cars), random, g_shake);
  CHECK(camera.posed && camera.hasOwnNode && camera.cut == 1 && camera.lampRefresh == 1 && demo.cutNotice == 1 && demo.timer == 1);
  CHECK(camera.focal == 600.0f && camera.nearDistance == 6.0f && camera.eye.x == 1000.0f && camera.farDistance == 65535.0f);   // the entry's shot, as the flyover's engine poses it
  CHECK(demo.records[0].picked && demo.records[1].picked && demo.node == 0 && camera.ownNode == 0);   // the search from the car's node (7) finds the eye at x = 62.5 in node 0
  CHECK(random.state == 1);   // no switch, no draw
  stepDemoCameraStage(demo, camera, p, course, k, inputOf(cars), random, g_shake);
  CHECK(camera.cut == 1 && camera.lampRefresh == 1 && demo.timer == 2);   // a quiet tick
  // A shot with a shake is shaken (shot_shake.h, D1132 paid): with the data words at zero the jitter is zero, so the pose is the shot's own and only the two draws show; with words the eye and the target move by the pair.
  DemoPath shaking = p;
  ShotEffects fx;
  fx.shake = true;
  shaking.sections[1][0].shot.effects = fx;
  DemoCameraState trial = demo;
  CameraState trialCamera = camera;
  core::LibraryRandomStream shakeStream{1};
  core::LibraryRandomStream twoDraws{1};
  static_cast<void>(twoDraws.value());
  static_cast<void>(twoDraws.value());
  stepDemoCameraStage(trial, trialCamera, shaking, course, k, inputOf(cars), shakeStream, g_shake);
  CHECK(trialCamera.posed && trialCamera.focal == camera.focal && trialCamera.eye.x == camera.eye.x && trialCamera.eye.y == camera.eye.y && trialCamera.eye.z == camera.eye.z);
  CHECK(shakeStream.state == twoDraws.state && shakeStream.state != 1);   // exactly two draws
  CameraConstants shaken = k;
  shaken.shakeRandomScale = 1.0f / 1024.0f;
  shaken.shakeDistanceScale = 0.5f;
  DemoCameraState moved = demo;
  CameraState movedCamera = camera;
  movedCamera.worldToView = core::identity();   // the matrix of the tick before: the pair is carried as it is
  core::LibraryRandomStream movedStream{1};
  ShakeState pair;
  stepDemoCameraStage(moved, movedCamera, shaking, course, shaken, inputOf(cars), movedStream, pair);
  CHECK(movedStream.state == twoDraws.state && (pair.x != 0.0f || pair.y != 0.0f));
  CHECK(movedCamera.eye.x != camera.eye.x || movedCamera.eye.y != camera.eye.y);
  // The shake's record is the shown one's only: the same shot in the view the stage does not show (record 0, mode 1 shows record 1) draws nothing.
  DemoPath shakingOther = p;
  shakingOther.sections[0][0].shot.effects = fx;
  DemoCameraState other = demo;
  CameraState otherCamera = camera;
  core::LibraryRandomStream untouchedByOther{1};
  stepDemoCameraStage(other, otherCamera, shakingOther, course, k, inputOf(cars), untouchedByOther, g_shake);
  CHECK(untouchedByOther.state == 1);
  // A refusal leaves everything as it was: the view button into view 2 without the table of the arctangent.
  DemoCameraInput press = inputOf(cars);
  press.pad.nextView = true;
  stepDemoCameraStage(demo, camera, p, course, k, press, random, g_shake);   // view 1
  CHECK(demo.mode == 1);
  // View 2 is ported (free_view_car.h) but needs the table of the arctangent, which `inputOf` does not give: refused, and the records stay as they were.
  const DemoCameraState before = demo;
  const CameraState beforeCamera = camera;
  CHECK_THROWS(stepDemoCameraStage(demo, camera, p, course, k, press, random, g_shake));
  CHECK(demo.mode == before.mode && demo.timer == before.timer && demo.car == before.car && demo.cutNotice == before.cutNotice && demo.freeCar.counter == before.freeCar.counter);
  CHECK(camera.cut == beforeCamera.cut && camera.lampRefresh == beforeCamera.lampRefresh && camera.focal == beforeCamera.focal && camera.eye.x == beforeCamera.eye.x && random.state == 1);
  // With the table (the game's, arctangent of i / 16383) the same press poses the camera from the car: the mode is 2, the far plane the view's own word and the near plane 1.
  std::vector<float> table(static_cast<std::size_t>(kamata::core::kAtanTableLastIndex) + 1);
  for (std::size_t i = 0; i < table.size(); ++i) table[i] = std::atan(static_cast<float>(i) / 16383.0f);
  CameraConstants withFree = k;
  withFree.freeCar.farDistance = 40000.0f;
  DemoCameraInput withTable = press;
  withTable.atanTable = table;
  stepDemoCameraStage(demo, camera, p, course, withFree, withTable, random, g_shake);
  CHECK(demo.mode == 2 && camera.farDistance == withFree.freeCar.farDistance && camera.nearDistance == 1.0f && camera.posed);
  CHECK(camera.focal == withFree.focal && random.state == 1);   // the driver's view poses the focal length (no refusal, no draw)
}

void theCarIsSwitchedAtRandomAfterTheTimer() {
  const DemoPath p = path();
  const Course course = straightCourse(10);
  const CameraConstants k = constants();
  // The first record has an entry (8 to 6) and the car is outside it: the record picks, and the timer is past the wait: the car changes by `value % (cars - 1) + 1` places.
  const std::vector<DemoCar> cars = {carOn(4), carOn(4), carOn(4), carOn(4), carOn(4)};
  DemoCameraState demo;
  demo.timer = 0x4B0;
  demo.records[0].state = kDemoRecordHolding;
  demo.records[0].section = 2;
  demo.records[0].entry = 0;
  demo.records[1].state = kDemoRecordHolding;
  demo.records[1].section = 1;
  demo.records[1].entry = 1;
  CameraState camera;
  camera.posed = true;
  core::LibraryRandomStream random{12345};
  core::LibraryRandomStream reference = random;
  const std::uint32_t draw = reference.value();
  stepDemoCameraStage(demo, camera, p, course, k, inputOf(cars), random, g_shake);
  CHECK(random.state == reference.state);   // exactly one draw
  CHECK(demo.car == static_cast<std::int32_t>((0 + draw % 4 + 1) % 5) && demo.timer == -0x3C && demo.disabled == 3 && camera.cut == 1 && camera.lampRefresh == 1);
  // While the shots are disabled the race camera's view from the car is the picture (the near plane is 1 and the far plane the constant), and the timer counts up.
  CHECK(camera.nearDistance == 1.0f && camera.farDistance == 65535.0f && camera.focal == 530.0f && !camera.depthOfField.roundTrips);
  stepDemoCameraStage(demo, camera, p, course, k, inputOf(cars), random, g_shake);
  CHECK(demo.timer == -0x3B && demo.disabled == 3 && camera.nearDistance == 1.0f);
  // Not in a demo: no switch whatever the timer, and the disabled bits are cleared.
  DemoCameraState other = demo;
  other.timer = 0x5000;
  other.records[0].state = kDemoRecordHolding;
  DemoCameraInput race = inputOf(cars);
  race.raceMode = kamata::core::RaceMode::GrandPrix;
  core::LibraryRandomStream untouched{7};
  stepDemoCameraStage(other, camera, p, course, k, race, untouched, g_shake);
  CHECK(untouched.state == 7 && other.disabled == 0);
}

void aCarGoingTheWrongWayHandsThePictureToTheRaceCamera() {
  const DemoPath p = path();
  const Course course = straightCourse(10);
  const CameraConstants k = constants();
  std::vector<DemoCar> cars = {carOn(7)};
  DemoCameraState demo;
  CameraState camera;
  core::LibraryRandomStream random{1};
  stepDemoCameraStage(demo, camera, p, course, k, inputOf(cars), random, g_shake);
  CHECK(!demo.wrongWay && camera.focal == 600.0f);
  cars[0].movingAlong = 0;   // against the course (forwards is 1) and facing along it
  cars[0].facingAlong = 0;
  stepDemoCameraStage(demo, camera, p, course, k, inputOf(cars), random, g_shake);
  CHECK(demo.wrongWay && camera.focal == 530.0f && camera.nearDistance == 1.0f && demo.node == 7);   // the car's own node, no search
  cars[0].movingAlong = 1;
  cars[0].facingAlong = 1;   // back along: the wrong way ends only when the record picks a new entry (here the car has left the range of the entry the record held)
  stepDemoCameraStage(demo, camera, p, course, k, inputOf(cars), random, g_shake);
  CHECK(demo.wrongWay);
  cars[0] = carOn(4);
  const std::uint32_t cuts = camera.cut;
  stepDemoCameraStage(demo, camera, p, course, k, inputOf(cars), random, g_shake);
  CHECK(!demo.wrongWay && camera.cut == cuts + 1 && camera.focal == 600.0f);   // a new entry is a cut, and its shot is the picture again
}

// The pad's switch of the followed car, in a free view (2) with the wrong way handing the picture to the race camera: back and on by one place, wrapping at 0 and at n - 1, the timer and the mask set and
// a cut counted; the on button wins when both are down; neither is read in a view with a shot (0) or outside the demo.
void thePadSwitchesTheCarInAFreeView() {
  const DemoPath p = path();
  const Course course = straightCourse(10);
  const CameraConstants k = constants();
  std::vector<DemoCar> cars(5, carOn(4));
  for (DemoCar& car : cars) {
    car.movingAlong = 0;
    car.facingAlong = 0;
  }   // against the course (forwards is 1) and facing along it: the wrong way, kept
  const auto press = [&](std::int32_t mode, std::int32_t from, bool previous, bool next, kamata::core::RaceMode raceMode = kamata::core::RaceMode::Demo) {
    DemoCameraState demo;
    demo.mode = mode;
    demo.car = from;
    demo.wrongWay = true;
    CameraState camera;
    camera.posed = true;
    core::LibraryRandomStream random{5};
    DemoCameraInput in = inputOf(cars);
    in.raceMode = raceMode;
    in.pad.previousCar = previous;
    in.pad.nextCar = next;
    stepDemoCameraStage(demo, camera, p, course, k, in, random, g_shake);
    CHECK(random.state == 5);   // the pad's switch draws nothing
    return std::pair<DemoCameraState, CameraState>{demo, camera};
  };
  auto [onDemo, onCamera] = press(2, 1, false, true);
  CHECK(onDemo.car == 2 && onDemo.timer == -6 && onDemo.disabled == 3 && onCamera.cut == 1 && onCamera.lampRefresh == 1 && onDemo.cutNotice == 1);
  CHECK(onDemo.mode == 2 && onDemo.wrongWay && onCamera.nearDistance == 1.0f);   // the race camera made the picture: no refusal of the free view
  CHECK(press(2, 4, false, true).first.car == 0);    // on from the last car wraps to the first
  CHECK(press(2, 2, true, false).first.car == 1);    // back
  CHECK(press(2, 0, true, false).first.car == 4);    // back from the first wraps to the last
  CHECK(press(2, 3, true, true).first.car == 4);     // both: the on button decides
  CHECK(press(0, 1, false, true).first.car == 1);    // a view with a shot ignores the pad's car buttons
  const auto outside = press(2, 1, false, true, kamata::core::RaceMode::GrandPrix);
  CHECK(outside.first.car == 1 && outside.first.disabled == 0);   // and a race that is not the demo ignores them
  // With one car the list wraps onto itself.
  cars.resize(1);
  CHECK(press(2, 0, false, true).first.car == 0);
}

// `stepDemoCamera`: the cars' words come from the simulation's records in the order of the race's list (the pool index is the ref less one), the footprint from the car's body in the data, the lap's parity picks
// the section, the fraction decides whether a moving shot starts, and the wrong way is read from the car's two words.
void theStageReadsTheSimulationsRecords() {
  auto state = std::make_unique<SimState>();
  auto data = std::make_unique<SimData>();
  std::memset(static_cast<void*>(state.get()), 0, sizeof(SimState));
  data->course = straightCourse(10);
  data->constants.positionScale = 16.0f;
  state->race.carCount = 2;
  state->race.raceMode = kamata::core::word(kamata::core::RaceMode::Demo);
  state->race.reverse = 1;
  state->race.allCars[0] = poolCarRef(4);
  state->race.allCars[1] = poolCarRef(7);
  Car& other = state->cars[4];   // the first of the list: not followed
  other.node = 1;
  other.lap = 1;
  Car& car = state->cars[7];     // the second: followed
  car.node = 6;
  car.carFraction = 0.75f;
  car.lap = 2;
  car.movingAlong = 1;
  car.facingAlong = 1;
  car.bodyPosition = {1000.0f, 20.0f, 30.0f, 1.0f};
  car.carPosition = {62.5f, 1.0f, 2.0f, 1.0f};
  car.angles = {0.1f, 0.2f, 0.3f, 0.0f};
  car.carMatrix = core::identity();
  data->carBodies[7].footprint[0].z = 2.5f;
  data->carBodies[7].footprint[2].z = -2.75f;
  data->carBodies[4].footprint[0].z = 99.0f;   // another car's: must not be read
  const DemoPath p = path();
  const CameraConstants k = constants();
  DemoCameraState demo;
  demo.car = 1;
  CameraState camera;
  core::LibraryRandomStream random{1};
  stepDemoCamera(demo, camera, p, k, *state, *data, DemoPad{}, random, g_shake);
  // Lap 2: the first record picks from section 3; node 6 is in its first entry (8 to 6) and 6.75 is past the margin 0.5 from the entry's end: the moving shot plays. The second record is section 1's.
  CHECK(demo.records[0].section == 3 && demo.records[0].entry == 0 && demo.records[0].state == kDemoRecordMoving);
  CHECK(demo.records[1].section == 1 && !demo.wrongWay && camera.focal == 600.0f && random.state == 1);
  car.carFraction = 0.25f;   // before the margin: the shot is held
  DemoCameraState held;
  held.car = 1;
  CameraState heldCamera;
  stepDemoCamera(held, heldCamera, p, k, *state, *data, DemoPad{}, random, g_shake);
  CHECK(held.records[0].state == kDemoRecordHolding);
  // The wrong way (moving 0 against the course, facing 0) gives the picture to the race camera: the eye is the driver's from the followed car's own words, and the node its own.
  car.movingAlong = 0;
  car.facingAlong = 0;
  DemoCameraState wrong;
  wrong.car = 1;
  CameraState wrongCamera;
  stepDemoCamera(wrong, wrongCamera, p, k, *state, *data, DemoPad{}, random, g_shake);
  const CameraPose expected = driverPose(car.bodyPosition, car.angles, 2.5f, 16.0f, k.driverDrop);
  CHECK(wrong.wrongWay && wrong.node == 6 && wrongCamera.eye.x == expected.eye.x && wrongCamera.eye.y == expected.eye.y && wrongCamera.eye.z == expected.eye.z);
  CHECK(wrongCamera.angles.x == expected.angles.x && wrongCamera.angles.y == expected.angles.y);
  // A race with no cars, or a list that names no car of the pool, is refused.
  state->race.carCount = 0;
  CHECK_THROWS(stepDemoCamera(wrong, wrongCamera, p, k, *state, *data, DemoPad{}, random, g_shake));
  state->race.carCount = 2;
  state->race.allCars[1] = 0;
  CHECK_THROWS(stepDemoCamera(wrong, wrongCamera, p, k, *state, *data, DemoPad{}, random, g_shake));
}

// A ring of `count` nodes on a circle of 500 units (the free view 3's walk to the car's segment needs a course of at least 40 nodes, as the V0's builder in tests/v4/camera_v0.cpp makes it): each node's
// first and last lane points are the road's two edges (10 units each side, in hundredths) and its segment's angle is the circle's heading.
Course ringCourse(std::int32_t count) {
  constexpr double kTurn = 6.283185307179586;
  Course c;
  for (std::int32_t i = 0; i < count; ++i) {
    const double angle = kTurn * i / count;
    CourseNode n{};
    n.point = {static_cast<float>(500.0 * std::cos(angle)), 0.0f, static_cast<float>(500.0 * std::sin(angle)), 1.0f};
    for (std::size_t lane = 0; lane < n.lanePoints.size(); ++lane) {
      const double across = 10.0 * (-1.0 + 0.4 * static_cast<double>(lane)) / 0.01;
      n.lanePoints[lane].offset = {static_cast<std::int32_t>(std::lround(std::cos(angle) * across)), 0, static_cast<std::int32_t>(std::lround(std::sin(angle) * across))};
    }
    c.nodes.push_back(n);
    CourseSegment s{};
    s.angle = static_cast<float>(std::atan2(-std::sin(angle), std::cos(angle)));
    c.segments.push_back(s);
  }
  return c;
}

// The free view 3's words at the game's values where they matter here: the cut's drift steps (+- pi / 1024, the word at load pi / 1024), the wheel base's scale, the wraps by one turn, the lane scales.
FreeTrackConstants freeTrackConstants() {
  const float pi = core::kPi;
  const TrackWrap turn{-pi, 2.0f * pi, pi, 2.0f * pi};
  FreeTrackConstants t;
  t.edgeScaleNegative = t.edgeScalePositive = 0.01f;
  t.focal = 530.0f;
  t.startSpread = pi;
  t.driftStepPositive = pi / 1024.0f;
  t.driftStepNegative = -pi / 1024.0f;
  t.driftStepAtLoad = pi / 1024.0f;
  t.distanceScale = 1.02f;
  t.driftWrap = t.headingWrap = t.aimedWrap = t.followWrap = t.smoothedWrap = t.pitchFollowWrap = t.pitchWrap = turn;
  t.headingTurnReverse = t.headingTurnForward = pi / 2.0f;
  t.followLimit = pi / 2.0f;
  t.followLimitNegative = -pi / 2.0f;
  t.lateralLow = -0.98f;
  t.lateralHigh = 0.98f;
  t.demoAimLift = 4.8f;
  t.pitchLimitNegative = -pi / 8.0f;
  t.pitchSnapIn = pi / 8.0f;
  t.pitchLimit = pi / 8.0f;
  t.quadLaneScale = 0.16f;
  return t;
}

// The free view 3 through `stepDemoCamera` (the view button from view 2, which is a cut): the cut sets the wheel base's distance (not less than 3), the idle counter 0x4B0 and flips the drift step from the
// word the run was made with (`makeViewRun`) to the cut's constant; the control scheme 4 is refused and leaves every record as it was.
void theViewButtonIntoTheTrackViewCutsAndSeedsTheDriftStep() {
  auto state = std::make_unique<SimState>();
  auto data = std::make_unique<SimData>();
  std::memset(static_cast<void*>(state.get()), 0, sizeof(SimState));
  data->course = ringCourse(48);
  data->atanTable.assign(static_cast<std::size_t>(core::kAtanTableLastIndex) + 1, 0.0f);
  for (std::size_t i = 0; i < data->atanTable.size(); ++i) data->atanTable[i] = std::atan(static_cast<float>(i) / 16383.0f);
  data->constants.positionScale = 16.0f;
  data->constants.locate = {0.01f, 0.0f};
  state->race.carCount = 1;
  state->race.raceMode = kamata::core::word(kamata::core::RaceMode::Demo);
  state->race.reverse = 1;
  state->race.allCars[0] = poolCarRef(3);
  Car& car = state->cars[3];
  car.node = 5;
  car.carFraction = 0.5f;
  car.lap = 1;
  car.movingAlong = 1;
  car.facingAlong = 1;
  car.carPosition = {500.0f * std::cos(0.7f), 1.0f, 500.0f * std::sin(0.7f), 1.0f};
  car.bodyPosition = {car.carPosition.x * 16.0f, -20.0f, car.carPosition.z * 16.0f, 1.0f};
  car.carMatrix = core::identity();
  CarBody& body = data->carBodies[3];
  body.wheelPoints[0].z = 2.0f;
  body.wheelPoints[2].z = -1.5f;

  ViewData view;
  view.camera.freeTrack = freeTrackConstants();
  view.camera.focal = 530.0f;
  view.camera.farDistance = 65535.0f;
  const ViewRun run = makeViewRun(view, {});
  CHECK(run.demo.freeTrack.driftStep == view.camera.freeTrack.driftStepAtLoad && run.demo.freeTrack.driftStep > 0.0f);   // what a race starts with

  const DemoPath p = path();
  DemoCameraState demo = run.demo;
  demo.mode = 2;   // the view button leads to view 3
  CameraState camera;
  core::LibraryRandomStream random{1};
  DemoPad pad;
  pad.nextView = true;
  stepDemoCamera(demo, camera, p, view.camera, *state, *data, pad, random, g_shake);
  const FreeViewTrackState& track = demo.freeTrack;
  const float wheelBase = (2.0f - -1.5f) * view.camera.freeTrack.distanceScale;
  CHECK(demo.mode == 3 && camera.cut == 1 && camera.focal == view.camera.freeTrack.focal);
  CHECK(wheelBase > 3.0f && track.distance == std::max(3.0f, wheelBase));
  CHECK(track.idle == 0x4B0);   // the demo's idle step moves the drift at once and does not count the wait down
  CHECK(track.driftStep == view.camera.freeTrack.driftStepNegative);   // the word at load was not below zero: the cut gives the other constant
  CHECK(random.state == 1);

  // A wheel base under the least distance is held to it, and the second cut (back into view 3 from view 2) flips the step again.
  body.wheelPoints[0].z = 1.0f;
  body.wheelPoints[2].z = 0.0f;
  demo.mode = 2;
  stepDemoCamera(demo, camera, p, view.camera, *state, *data, pad, random, g_shake);
  CHECK(demo.mode == 3 && demo.freeTrack.distance == 3.0f && demo.freeTrack.driftStep == view.camera.freeTrack.driftStepPositive);

  // The wheel (scheme 4) reads a word the pad record does not keep: refused, with the records as they were.
  demo.mode = 2;
  pad.free.scheme = 4;
  pad.free.unmodelledAxis = true;
  const DemoCameraState kept = demo;
  const CameraState keptCamera = camera;
  CHECK_THROWS(stepDemoCamera(demo, camera, p, view.camera, *state, *data, pad, random, g_shake));
  CHECK(std::memcmp(&demo.freeTrack, &kept.freeTrack, sizeof(FreeViewTrackState)) == 0 && demo.mode == kept.mode && demo.timer == kept.timer && demo.cutNotice == kept.cutNotice);
  CHECK(camera.cut == keptCamera.cut && camera.eye.x == keptCamera.eye.x && camera.eye.y == keptCamera.eye.y && camera.eye.z == keptCamera.eye.z && random.state == 1);
}

}  // namespace

int main() {
  theRangeTestSaysWhereTheCarStands();
  theSearchFindsTheEntryANodeIsIn();
  aRecordPicksFromTheSectionOfItsViewAndTheCarsLap();
  aRecordHoldsStartsPlaysAndPicksAgain();
  theNoticeByteFollowsTheRecordsSwitchAndLevel();
  theStageCutsAtTheFirstTickAndPosesTheShot();
  theCarIsSwitchedAtRandomAfterTheTimer();
  aCarGoingTheWrongWayHandsThePictureToTheRaceCamera();
  thePadSwitchesTheCarInAFreeView();
  theStageReadsTheSimulationsRecords();
  theViewButtonIntoTheTrackViewCutsAndSeedsTheDriftStep();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("demo camera: ok\n");
  return 0;
}
