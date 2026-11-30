#include "sim/demo_camera_step.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <string>

#include "core/atan_table.h"
#include "core/race_mode.h"
#include "sim/camera_pose.h"
#include "sim/cars_by_ref.h"
#include "sim/course_camera_point.h"
#include "sim/free_view_car.h"
#include "sim/free_view_track.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/shot_pose.h"

namespace kamata::sim {

namespace {

constexpr std::int32_t kFreeCarView = 2, kFreeTrackView = 3;   // the modes of the free views
constexpr std::int32_t kViews = 4;                // the mode word's range
constexpr std::int32_t kRandomSwitchTicks = 0x4AF;  // the timer a random switch of the car waits for
constexpr std::int32_t kPadSwitchTimer = -6, kRandomSwitchTimer = -0x3C;   // what the timer is set to by each, which holds the other off while it counts up to 0
constexpr std::uint32_t kBothShotsDisabled = 3;

// 0x2413D8's working set: everything it may change in a tick, so that a refusal leaves the caller's records as they were.
struct Tick {
  DemoCameraState demo;
  CameraState camera;
  core::LibraryRandomStream random;
  ShakeState shake;
  bool cut = false;       // the picture jumps (the game's `bVar9`)
  bool picked = false;    // the record the view shows picked a new entry this tick (`bVar2`)
};

const DemoCar& carAt(const DemoCameraInput& in, std::int32_t index) {
  if (index < 0 || static_cast<std::size_t>(index) >= in.cars.size()) throw SimFault("demo camera: the followed car is not one of the race's");
  return in.cars[static_cast<std::size_t>(index)];
}

// The place `index` brought into the list of `length` cars (the caller holds the length to at least 1, as the game's divisions are).
std::int32_t wrapCar(std::int32_t index, std::int32_t length) { return (index + length) % length; }

// 0x2413D8's first part: the view button, the two records, the cut flags, and the switch of the followed car by the pad (a free camera's) or by chance (the demo's).
const DemoCar* stepSelection(Tick& t, const DemoPath& path, const DemoCourseWords& course, const CameraConstants& constants, const DemoCameraInput& in) {
  DemoCameraState& demo = t.demo;
  const DemoCar* car = &carAt(in, demo.car);
  if (in.pad.nextView) {
    demo.mode = (demo.mode + 1) % kViews;
    t.cut = !demo.wrongWay;
  }
  const bool shots = demo.mode < 2;
  for (int index = 0; index < 2; ++index) stepDemoRecord(demo.records[static_cast<std::size_t>(index)], index, car->words(), path, course, constants);
  if (shots && demo.records[static_cast<std::size_t>(demo.mode)].picked) {
    t.cut = true;
    t.picked = true;
  }
  if (in.raceMode != core::RaceMode::Demo) {
    demo.disabled = 0;
    return car;
  }
  if (!(demo.timer >= 0 && !shots)) ++demo.timer;
  if (demo.disabled != 0 && demo.timer >= 0) {   // a record that picked a new entry shows its shot again
    if (demo.records[0].picked) demo.disabled &= ~1u;
    if (demo.records[1].picked) demo.disabled &= ~2u;
  }
  const std::int32_t count = static_cast<std::int32_t>(in.cars.size());
  if (!shots && (in.pad.previousCar || in.pad.nextCar)) {
    t.cut = true;
    demo.car = wrapCar(in.pad.nextCar ? demo.car + 1 : demo.car - 1, std::max(count, 1));
    demo.timer = kPadSwitchTimer;
    demo.disabled = kBothShotsDisabled;
    car = &carAt(in, demo.car);
  }
  if (t.picked && demo.timer > kRandomSwitchTicks) {
    t.cut = true;
    const std::int32_t others = std::max(count - 1, 1);
    const std::int32_t draw = static_cast<std::int32_t>(t.random.value());
    demo.timer = kRandomSwitchTimer;
    demo.disabled = kBothShotsDisabled;
    demo.car = wrapCar(demo.car + draw % others + 1, std::max(count, 1));
    car = &carAt(in, demo.car);
  }
  return car;
}

// 0x2413D8's middle: whether the car is going the wrong way round the course, which hands the picture to the race camera.
void stepWrongWay(Tick& t, const DemoCar& car, std::int32_t reverse) {
  const bool shots = t.demo.mode < 2;
  const std::int32_t moving = static_cast<std::int16_t>(car.movingAlong);
  if (!t.demo.wrongWay) {
    if (moving != reverse && moving == car.facingAlong) {
      t.demo.wrongWay = true;
      if (shots) t.cut = true;
    }
  } else if (moving == reverse && moving == car.facingAlong && (!shots || t.demo.records[static_cast<std::size_t>(t.demo.mode)].picked)) {
    t.demo.wrongWay = false;
  }
}

void poseFromShot(Tick& t, const DemoPath& path, const Course& course, const CameraConstants& constants, const DemoCar& car) {
  const DemoRecord& record = t.demo.records[static_cast<std::size_t>(t.demo.mode)];
  const PathShot& shot = demoEntryOf(path, record).shot;
  // A shot with the shake bit (`0x242C88`) is shaken as the flyover's is (shot_shake.h): two draws of the library's stream, the pair smoothed, the eye and the target moved, by the matrix the tick before posed.
  const ShotShake shaking{t.random, t.shake, t.camera.worldToView};
  const ShotPose posed = poseOfShot(shot, record.eased, car.intro(), course, constants, &shaking);
  if (shot.effects) t.demo.shotNotice = demoShotNotice(*shot.effects, record.picked, t.demo.shotNotice);
  storeShotPose(t.camera, posed.pose);
  t.camera.depthOfField = posed.depthOfField;
}

// The one refusal of the free views' scheme 4 (both views read the pad's axis word 0x3683FE, which the simulation's pad record does not keep); `stepFreeViewAngle` and `stepFreeViewTrack` rely on it.
void refuseUnmodelledAxis(const FreeViewPad& pad, const char* view) {
  if (pad.unmodelledAxis && schemeOf(pad) == FreeViewScheme::Axis) throw SimFault(std::string("demo camera: the free ") + view + " with the control scheme 4 reads a word (0x3683FE) the pad record does not keep");
}

// 0x200F60 for the followed car: the free view 2.
void poseFromFreeCar(Tick& t, const CameraConstants& constants, const DemoCar& car, const DemoCameraInput& in) {
  refuseUnmodelledAxis(in.pad.free, "view 2");
  // Checked at every tick on purpose: the stage is a pure function of its input (it holds no table of its own), and the check is one integer comparison.
  if (in.atanTable.size() != static_cast<std::size_t>(core::kAtanTableLastIndex) + 1) throw SimFault("demo camera: the free view 2 needs the table of the arctangent");
  FreeViewCarInput free;
  free.camera.positionScale = in.positionScale;
  free.camera.car = car.view;
  free.carMatrix = car.matrix;
  free.carSlot = t.demo.car;
  free.frameWord = in.frameWord;
  free.timeStep = in.timeStep;
  free.pad = in.pad.free;
  const auto table = [&in](std::int32_t index) { return in.atanTable[static_cast<std::size_t>(index)]; };
  stepFreeViewCar(t.demo.freeCar, t.camera, free, constants, table);
  t.camera.worldToView = worldToView(t.camera.angles, t.camera.eye);
  t.camera.depthOfField = {};
}

// 0x21EFA8 for the followed car: the free view 3. `cut` is any cut of the tick: the view's switch, or a pad switch of the followed car. The drift step starts as the executable's word (`makeViewRun`).
void poseFromFreeTrack(Tick& t, const CameraConstants& constants, const Course& course, const DemoCar& car, const DemoCameraInput& in) {
  refuseUnmodelledAxis(in.pad.free, "view 3");
  FreeViewTrackInput track;
  track.bodyPosition = car.view.bodyPosition;
  track.carPosition = car.view.carPosition;
  track.node = car.node;
  track.fraction = car.fraction;
  track.wheelFrontZ = car.wheelFrontZ;
  track.wheelRearZ = car.wheelRearZ;
  track.demo = in.raceMode == core::RaceMode::Demo;
  track.reverse = in.reverse != 0;
  track.timeStep = in.timeStep;
  track.pad = in.pad.free;
  track.cut = t.cut;
  stepFreeViewTrack(t.demo.freeTrack, t.camera, track, constants, course, in.locate);
  t.camera.worldToView = worldToView(t.camera.angles, t.camera.eye);
  t.camera.depthOfField = {};
}

// The condition 0x2413D8 tests before the view's switch: the view's own picture (a shot, or a free view) is made and not the race camera's from the car; the wrong way hands the picture to the race camera.
bool demoOwnViewShows(const DemoCameraState& demo) { return !demo.wrongWay && ((demo.disabled >> demo.mode) & 1u) == 0; }

// 0x200518 for the followed car with the view from the car: what the race camera does, for the car the demo follows.
void poseFromCar(Tick& t, const CameraConstants& constants, const DemoCar& car, float positionScale) {
  CameraInput race;
  race.positionScale = positionScale;
  race.car = car.view;
  stepDriverView(t.camera, race, constants);   // the original passes the constant 0, not the race's mode word
  t.camera.worldToView = worldToView(t.camera.angles, t.camera.eye);
  t.camera.depthOfField = {};
}

}  // namespace

// What 0x241C08 answers (as 0), which decides the node: a shot's own view shows. False for the mode 2, though its own view shows: the game's 0x241C08 answers 1 for the mode 2, so the node is the car's own.
bool demoShotShows(const DemoCameraState& demo) { return demoOwnViewShows(demo) && demo.mode != kFreeCarView; }

void stepDemoCameraStage(DemoCameraState& demo, CameraState& camera, const DemoPath& path, const Course& course, const CameraConstants& constants, const DemoCameraInput& in,
                         core::LibraryRandomStream& random, ShakeState& shake) {
  if (course.count() <= 0) throw SimFault("demo camera: a course with no nodes");
  Tick t{demo, camera, random, shake};
  const DemoCourseWords courseWords{course.count(), in.reverse != 0};
  const DemoCar* car = stepSelection(t, path, courseWords, constants, in);
  stepWrongWay(t, *car, in.reverse);
  if (t.cut) {
    t.demo.cutNotice = 1;
    ++t.camera.lampRefresh;   // 0x229020(0): the light trails' rings are refreshed at a cut
  }
  const bool own = demoOwnViewShows(t.demo);   // the view's own picture (a shot, or a free view) and not the race camera's from the car
  if (own && t.demo.mode == kFreeCarView) poseFromFreeCar(t, constants, *car, in);
  else if (own && t.demo.mode == kFreeTrackView) poseFromFreeTrack(t, constants, course, *car, in);
  else if (own) poseFromShot(t, path, course, constants, *car);
  else poseFromCar(t, constants, *car, in.positionScale);
  const bool shot = demoShotShows(t.demo);
  // 0x241BB8's word: the node the draw is made for: searched from the eye (world units) while a shot is shown, the car's own otherwise.
  t.demo.node = shot ? courseCameraNode(course, constants, core::scale(t.camera.eye, kEyeToCourseUnits), car->node) : car->node;
  if (!t.camera.posed) t.camera.farDistance = constants.farDistance;   // assumed: a shot's tick does not write the far plane; the game has the race camera's constant from the load (65,535 at tick 4601, observed)
  if (t.cut || !t.camera.posed) ++t.camera.cut;
  t.camera.posed = true;
  t.camera.hasOwnNode = true;   // ours: the picture is made for `ownNode`, not for the viewed car's node (the demo has no player's car; docs/behaviour/demo-camera.md 4)
  t.camera.ownNode = t.demo.node;
  demo = t.demo;
  camera = t.camera;
  random = t.random;
  shake = t.shake;
}

void stepDemoCamera(DemoCameraState& demo, CameraState& camera, const DemoPath& path, const CameraConstants& constants, const SimState& state, const SimData& data, const DemoPad& pad,
                    core::LibraryRandomStream& random, ShakeState& shake) {
  const Race& race = state.race;
  const std::size_t count = race.carCount < 0 ? 0 : static_cast<std::size_t>(race.carCount);
  if (count == 0 || count > std::size(race.allCars)) throw SimFault("demo camera: the race has no cars to follow");
  std::array<DemoCar, kMaxRaceCars> cars;
  for (std::size_t place = 0; place < count; ++place) {
    const std::size_t index = poolIndexChecked(race.allCars[place], "demo camera: the race's list names no car of the pool");
    const Car& car = state.cars[index];
    const CarBody& body = data.carBodies[index];
    DemoCar& made = cars[place];
    made.view = {.bodyPosition = car.bodyPosition, .carPosition = car.carPosition, .angles = car.angles, .velocity = car.velocity, .footprintFront = body.footprint[0].z, .footprintRear = body.footprint[2].z, .node = car.node};
    made.wheelFrontZ = body.wheelPoints[0].z;
    made.wheelRearZ = body.wheelPoints[2].z;
    made.matrix = car.carMatrix;
    made.node = static_cast<std::int32_t>(car.node);
    made.fraction = car.carFraction;
    made.lap = static_cast<std::int32_t>(car.lap);
    made.movingAlong = car.movingAlong;
    made.facingAlong = static_cast<std::int32_t>(car.facingAlong);
  }
  DemoCameraInput in;
  in.raceMode = raceModeOf(race);
  in.reverse = static_cast<std::int32_t>(race.reverse);
  in.positionScale = data.constants.positionScale;
  in.pad = pad;
  in.frameWord = state.words.frameWord;
  in.timeStep = data.constants.timeStep;
  in.atanTable = data.atanTable;
  in.locate = data.constants.locate;
  in.cars = std::span<const DemoCar>(cars.data(), count);
  stepDemoCameraStage(demo, camera, path, data.course, constants, in, random, shake);
}

}  // namespace kamata::sim
