// The flyover camera's kernels (src/sim/intro_camera.h, course_camera_point.h, intro_camera_step.h; docs/behaviour/intro-camera.md) over hand-worked values: the shot a counter is in and how far
// through it, the ease, the five kinds of point, the blend of two keyframes, the pose and the node search, and the stage's words (cut, refresh, refusals). The match against the game's own
// words is `v4_camera_lockstep` over the intro ticks (the points of the kinds 0 and 2) and `v0_intro` (all five kinds, the node search and the pose against the generated functions).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "check.h"
#include "sim/intro_camera.h"
#include "sim/intro_camera_step.h"
#include "sim/intro_effects.h"
#include "sim/sim_fault.h"

using namespace kamata;
using namespace kamata::sim;

int g_failures = 0;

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

IntroEntry shotOf(std::int32_t duration, std::int32_t end) {
  IntroEntry s;
  s.duration = duration;
  s.endFrame = end;
  return s;
}

// Five shots of the lengths the owner's race's file has: 170, 154, 112, 116 and 168 ticks.
IntroPath fiveShots() {
  IntroPath p;
  std::int32_t end = 0;
  for (const std::int32_t d : {170, 154, 112, 116, 168}) {
    end += d;
    p.shots.push_back(shotOf(d, end));
  }
  return p;
}

// A straight course of `count` nodes 100 apart along x, each with a road 10 units wide (lane points 0 and 5 at -500 and 500 across, the sides at -400 and 400 on the third and fourth).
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

CameraConstants constants() {
  CameraConstants k;
  k.farDistance = 65535.0f;
  k.laneScaleNegative = k.laneScalePositive = k.nodeSearchScale = k.nearRatio = 0.01f;
  return k;
}

void theShotACounterIsInAndHowFarThroughIt() {
  const IntroPath p = fiveShots();
  CHECK(introShotAt(p, 0) == 0 && introShotAt(p, 169) == 0 && introShotAt(p, 170) == 1 && introShotAt(p, 323) == 1 && introShotAt(p, 324) == 2);
  CHECK(introShotAt(p, 719) == 4 && introShotAt(p, 720) == 4 && introShotAt(p, 5000) == 4);   // past the end: the last
  CHECK(introShotAt(p, -5) == 0);
  // The parameter: the ticks since the shot began over its length less one; 1 from the end frame on.
  CHECK(introShotParameter(p.shots[0], 0) == 0.0f && introShotParameter(p.shots[0], 169) == 1.0f && introShotParameter(p.shots[0], 170) == 1.0f);
  CHECK(introShotParameter(p.shots[1], 170) == 0.0f && introShotParameter(p.shots[1], 246) == 76.0f / 153.0f);
  CHECK(introShotParameter(p.shots[1], 100) == 0.0f);   // before the shot: held at 0
  CHECK(introShotParameter(shotOf(1, 5), 4) == 0.0f);   // a shot of one tick: the length is held at 1
  CHECK(introShotParameter(shotOf(0, 5), 4) == 0.0f);
  CHECK_THROWS(introShotAt(IntroPath{}, 0));
}

void theEaseIsACubicCutToTheUnitInterval() {
  CHECK(introEase(0.0f, 0.0f, 0.0f) == 0.0f && introEase(1.0f, 0.0f, 0.0f) == 1.0f);
  CHECK(introEase(-0.5f, 0.0f, 0.0f) == 0.0f && introEase(1.5f, 0.0f, 0.0f) == 1.0f);
  CHECK(std::fabs(introEase(0.25f, 0.0f, 0.0f) - 0.25f) < 1e-6f);   // with both shaping words 0 it is the parameter (to rounding)
  // With the words at 1: a = 2, b = 3: t^3 + (1 - t)^2 t 2 + t^2 (1 - t) 3 at 0.5 = 0.125 + 0.25 + 0.375.
  CHECK(introEase(0.5f, 1.0f, 1.0f) == 0.75f);
  CHECK(introEase(0.5f, -5.0f, 0.0f) < 0.5f);
}

IntroCar aCar() {
  IntroCar car;
  car.position = {10.0f, 20.0f, 30.0f, 1.0f};
  car.matrix = core::identity();
  car.node = 1;
  car.fraction = 0.5f;
  return car;
}

void theFiveKindsOfPoint() {
  const Course course = straightCourse(4);
  const CameraConstants k = constants();
  const IntroCar car = aCar();
  const core::Vec4 key{1.0f, 2.0f, 3.0f, 99.0f};
  const core::Vec4 car0 = introPoint(IntroPointKind::Car, key, car, course, k);
  CHECK(car0.x == 11.0f && car0.y == 22.0f && car0.z == 33.0f);
  const core::Vec4 abs = introPoint(IntroPointKind::Absolute, key, car, course, k);
  CHECK(abs.x == 1.0f && abs.y == 2.0f && abs.z == 3.0f && abs.w == 99.0f);
  // The car turned: a matrix that swaps x and z and doubles y; the translation row is ignored (w is 0), then the car's position is added to x, y and z.
  IntroCar turned = car;
  turned.matrix = {{{0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 2.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 0.0f}, {500.0f, 500.0f, 500.0f, 1.0f}}};
  const core::Vec4 t = introPoint(IntroPointKind::CarTurned, key, turned, course, k);
  CHECK(t.x == 3.0f + 10.0f && t.y == 4.0f + 20.0f && t.z == 1.0f + 30.0f);
  // A place on the course: node 1.5 is half way from node 1 to node 2 (x 150), the offset 4 on the positive side is 4 * 400 * 0.01 = 16 across; brought to the eye's units (16 times), the key's height added.
  const core::Vec4 course3 = introPoint(IntroPointKind::Course, {1.5f, 100.0f, 4.0f, 0.0f}, car, course, k);
  CHECK(course3.x == 150.0f * 16.0f && course3.z == 256.0f && course3.y == 7.0f * 16.0f + 100.0f && course3.w == 0.0f);
  // The same place counted from the car's node (1) and fraction (0.5) with the key's node as an offset of 0 ...
  const core::Vec4 ofCar = introPoint(IntroPointKind::CourseOfCar, {0.0f, 100.0f, 4.0f, 0.0f}, car, course, k);
  CHECK(ofCar.x == course3.x && ofCar.y == course3.y && ofCar.z == course3.z);
  // ... and a negative offset takes the negative side's lane point and scale.
  const core::Vec4 negative = introPoint(IntroPointKind::Course, {1.0f, 0.0f, -4.0f, 0.0f}, car, course, k);
  CHECK(negative.z == -256.0f && negative.x == 100.0f * 16.0f);
  // A node number past the ring wraps (node 5 of 4 is node 1), and so does a negative one (-1 is node 3).
  CHECK(introPoint(IntroPointKind::Course, {5.0f, 0.0f, 0.0f, 0.0f}, car, course, k).x == 100.0f * 16.0f);
  CHECK(introPoint(IntroPointKind::Course, {-1.0f, 0.0f, 0.0f, 0.0f}, car, course, k).x == 300.0f * 16.0f);
  CHECK_THROWS(introPoint(IntroPointKind::Course, {1.0f, 0.0f, 0.0f, 0.0f}, car, Course{}, k));
}

IntroKeyframe key(IntroPointKind kind, core::Vec4 eye, core::Vec4 target) { return {kind, kind, eye, target}; }

void aShotBlendsItsKeyframesOrIsItsFirst() {
  const Course course = straightCourse(4);
  const CameraConstants k = constants();
  const IntroCar car = aCar();
  PathShot shot;
  shot.from = key(IntroPointKind::Absolute, {0.0f, 0.0f, 0.0f, 500.0f}, {0.0f, 0.0f, 10.0f, 0.5f});
  shot.to = key(IntroPointKind::Absolute, {100.0f, 40.0f, 0.0f, 1000.0f}, {0.0f, 0.0f, 20.0f, 1.5f});
  // Not moving: the first keyframe, copied, the second ignored.
  const IntroView still = introShotView(shot, 0.5f, car, course, k);
  CHECK(still.eye.x == 0.0f && still.target.z == 10.0f && still.focal == 500.0f && still.roll == 0.5f);
  // Moving: half way by the eased parameter (the ease at 0.5 with both words 0 is 0.5 to rounding; the words at 0.5 are exact here).
  shot.moving = true;
  const IntroView half = introShotView(shot, 0.5f, car, course, k);
  CHECK(std::fabs(half.eye.x - 50.0f) < 1e-3f && std::fabs(half.eye.y - 20.0f) < 1e-3f && std::fabs(half.target.z - 15.0f) < 1e-3f);
  CHECK(std::fabs(half.focal - 750.0f) < 1e-2f && std::fabs(half.roll - 1.0f) < 1e-5f);
  // At 0 and 1 the ends, to the rounding of the two products.
  CHECK(introShotView(shot, 0.0f, car, course, k).eye.x == 0.0f && introShotView(shot, 1.0f, car, course, k).eye.x == 100.0f && introShotView(shot, 1.0f, car, course, k).focal == 1000.0f);
  // Both ends course places: the (node, height, offset) triples are blended first and resolved once: node 0 to node 2 at the half is node 1, not the blend of two resolved places (the same here, on a straight road).
  PathShot places;
  places.moving = true;
  places.from = key(IntroPointKind::Course, {0.0f, 0.0f, 0.0f, 500.0f}, {0.0f, 0.0f, 0.0f, 0.0f});
  places.to = key(IntroPointKind::Course, {2.0f, 10.0f, 0.0f, 500.0f}, {0.0f, 0.0f, 0.0f, 0.0f});
  const IntroView onTheRoad = introShotView(places, 0.5f, car, course, k);
  CHECK(onTheRoad.eye.x == 100.0f * 16.0f && onTheRoad.eye.y == 7.0f * 16.0f + 5.0f);
  // Mixed kinds: each end resolved, then blended: the car's position (10) and the absolute 110 at the half is 60.
  PathShot mixed;
  mixed.moving = true;
  mixed.from = {IntroPointKind::Car, IntroPointKind::Absolute, {0.0f, 0.0f, 0.0f, 500.0f}, {0.0f, 0.0f, 0.0f, 0.0f}};
  mixed.to = {IntroPointKind::Absolute, IntroPointKind::Absolute, {110.0f, 0.0f, 0.0f, 500.0f}, {0.0f, 0.0f, 0.0f, 0.0f}};
  CHECK(std::fabs(introShotView(mixed, 0.5f, car, course, k).eye.x - 60.0f) < 1e-3f);
}

void thePoseLooksFromTheEyeToTheTarget() {
  IntroView v;
  v.eye = {0.0f, 0.0f, 0.0f, 1.0f};
  v.target = {0.0f, 0.0f, 10.0f, 1.0f};
  v.focal = 1000.0f;
  v.roll = 0.25f;
  IntroPose p = introPoseOf(v, 0.01f);
  CHECK(p.pitch == 0.0f && p.yaw == 0.0f && p.roll == 0.25f && p.focal == 1000.0f && p.nearDistance == 10.0f);
  v.target = {10.0f, 0.0f, 0.0f, 1.0f};   // along +x: a heading of a quarter turn
  CHECK(std::fabs(introPoseOf(v, 0.01f).yaw - 1.5707964f) < 1e-6f);
  v.target = {0.0f, 10.0f, 10.0f, 1.0f};  // the game's y runs down: a target lower than the eye gives a pitch up, which the angle negates
  CHECK(std::fabs(introPoseOf(v, 0.01f).pitch + 0.7853982f) < 1e-6f);
}

void theHintIsTruncatedAndHeldToTheCourse() {
  PathShot s;
  s.nodeHint = 12.9f;
  CHECK(introNodeHint(s, 100) == 12);
  s.nodeHint = -3.5f;
  CHECK(introNodeHint(s, 100) == 0);
  s.nodeHint = 5000.0f;
  CHECK(introNodeHint(s, 100) == 99);
}

void theNodeSearchWalksOutwardFromTheHint() {
  const Course course = straightCourse(6);
  const CameraConstants k = constants();
  CHECK(courseCameraNode(course, k, {50.0f, 0.0f, 0.0f, 0.0f}, 0) == 0);
  CHECK(courseCameraNode(course, k, {250.0f, 0.0f, 0.0f, 0.0f}, 0) == 2);   // found after the hint, the next, the one before, the next but one
  CHECK(courseCameraNode(course, k, {250.0f, 0.0f, 0.0f, 0.0f}, 2) == 2);
  CHECK(courseCameraNode(course, k, {250.0f, 0.0f, 0.0f, 0.0f}, 4) == 2);   // from either side
  CHECK(courseCameraNode(course, k, {350.0f, 0.0f, 0.0f, 0.0f}, 0) == 3);
  CHECK_THROWS(courseCameraNode(Course{}, k, {0.0f, 0.0f, 0.0f, 0.0f}, 0));
}

CameraState aPosedCamera() {
  CameraState c;
  c.posed = true;
  return c;
}

void theStageSetsTheCameraWordsAndCountsTheCuts() {
  const Course course = straightCourse(6);
  const CameraConstants k = constants();
  IntroPath path;
  PathShot shot;
  shot.moving = true;
  shot.from = key(IntroPointKind::Absolute, {250.0f * 16.0f, -50.0f, 0.0f, 600.0f}, {250.0f * 16.0f, -50.0f, 80.0f, 0.0f});
  shot.to = shot.from;
  shot.nodeHint = 2.0f;
  path.shots.push_back({100, 100, shot});
  IntroCameraInput in;
  in.car = aCar();
  CameraState camera;   // unposed: the first pose is a cut
  core::LibraryRandomStream random{1};
  ShakeState shake;
  stepIntroCameraStage(camera, path, course, k, in, random, shake);
  CHECK(camera.posed && camera.hasOwnNode && camera.cut == 1 && camera.lampRefresh == 1);   // the flyover's first tick is a shot's first
  CHECK(camera.focal == 600.0f && camera.nearDistance == 6.0f && camera.farDistance == 65535.0f);
  CHECK(camera.eye.x == 4000.0f && camera.eye.y == -50.0f && camera.eye.w == 0.0f && camera.angles.w == 0.0f);   // the lanes the pose does not write stay
  CHECK(camera.ownNode == 2);
  // The sound's listener (0x2169E0's branch of the first mode): the eye in world units, the angles negated, no speed.
  CHECK(camera.listener.position.x == 250.0f && camera.listener.position.y == -50.0f / 16.0f && camera.listener.position.w == 0.0f);
  CHECK(camera.listener.direction.x == -camera.angles.x && camera.listener.direction.y == -camera.angles.y && camera.listener.direction.z == -camera.angles.z);
  CHECK(camera.listener.velocity.x == 0.0f && camera.listener.velocity.y == 0.0f && camera.listener.velocity.z == 0.0f && camera.listener.velocity.w == 1.0f);
  in.poseCounter = 50;   // inside the shot: neither a cut nor a refresh
  stepIntroCameraStage(camera, path, course, k, in, random, shake);
  CHECK(camera.cut == 1 && camera.lampRefresh == 1);
  in.poseCounter = 0;    // a shot's first tick again
  stepIntroCameraStage(camera, path, course, k, in, random, shake);
  CHECK(camera.cut == 2 && camera.lampRefresh == 2);
  // A shot with no shake draws nothing; a stage that throws leaves the camera, the stream and the pair as they were.
  CHECK(random.state == 1 && shake.x == 0.0f && shake.y == 0.0f);
  const CameraState before = camera;
  CHECK_THROWS(stepIntroCameraStage(camera, path, Course{}, k, in, random, shake));
  CHECK(camera.cut == before.cut && camera.ownNode == before.ownNode && random.state == 1);
  ShotEffects effects;
  effects.autoFocal = true;
  effects.focalPerDistance = 0.0f;
  effects.focalMin = 123.0f;
  effects.focalMax = 456.0f;
  path.shots[0].shot.effects = effects;
  stepIntroCameraStage(camera, path, course, k, in, random, shake);
  CHECK(camera.focal == 123.0f);   // the distance times 0, held to the minimum: the record sets the focal length the pose takes
  // The race's first pose after the flyover is a cut, as the first pose of a race with no flyover is.
  CameraState racing = aPosedCamera();
  racing.hasOwnNode = true;
  CHECK(racing.cut == 0);
}

bool near(float a, float b) { return std::fabs(a - b) <= 1e-4f * std::fmax(1.0f, std::fabs(b)); }

// The shake (shot_shake.h, 0x242C88): two draws of the library's stream a tick, a pair smoothed against the last tick's by 1/32, the pair turned by the inverse of the last pose's matrix and added to the eye,
// and times the eye's distance to the target, the data word and the level plus one added to the target. The expected values are worked here from the recurrence itself, with the matrix the identity.
// 0x2CA360 (core/matrix_inverse.h): a rotation (a quarter turn about y) with a translation is undone: a point carried by the matrix and then by its inverse is back, and the translation row is the old one's, negated, through the transposed rows.
void theInverseOfAFrameUndoesItsTranslation() {
  core::Mat4 m = core::identity();
  m.row[0] = {0.0f, 0.0f, -1.0f, 0.0f};
  m.row[2] = {1.0f, 0.0f, 0.0f, 0.0f};
  m.row[3] = {5.0f, 6.0f, 7.0f, 1.0f};
  const core::Mat4 inverse = core::inverseOfFrame(m);
  CHECK(inverse.row[0].z == 1.0f && inverse.row[2].x == -1.0f && inverse.row[3].x == 7.0f && inverse.row[3].y == -6.0f && inverse.row[3].z == -5.0f && inverse.row[3].w == 1.0f);
  const core::Vec4 p{1.0f, 2.0f, 3.0f, 1.0f};
  const core::Vec4 back = core::transform(inverse, core::transform(m, p));
  CHECK(back.x == p.x && back.y == p.y && back.z == p.z);
}

void theShakeJittersTheEyeAndTheTarget() {
  const Course course = straightCourse(6);
  CameraConstants k = constants();
  k.shakeRandomScale = 1.0f / 1048576.0f;
  k.shakeDistanceScale = 0.5f;
  const core::Vec4 eye{4000.0f, -50.0f, 0.0f, 600.0f}, target{4000.0f, -50.0f, 80.0f, 0.0f};   // 80 apart
  IntroPath path;
  PathShot shot;
  shot.from = key(IntroPointKind::Absolute, eye, target);
  shot.to = shot.from;
  shot.nodeHint = 2.0f;
  ShotEffects effects;
  effects.shake = true;
  effects.shakeLevel = 3;
  shot.effects = effects;
  path.shots.push_back({100, 100, shot});
  IntroCameraInput in;
  in.car = aCar();
  CameraState camera;
  camera.worldToView = core::identity();
  core::LibraryRandomStream random{1}, expected{1};
  ShakeState shake;
  const auto draw = [&expected] { return static_cast<float>(static_cast<std::int32_t>(expected.value() + 0xC0000001u)) / 1048576.0f; };
  float pairX = 0.0f, pairY = 0.0f;
  for (int tick = 0; tick < 3; ++tick) {
    const float x = draw(), y = draw();
    pairX = x * 0.03125f + pairX * (1.0f - 0.03125f);
    pairY = y * 0.03125f + pairY * (1.0f - 0.03125f);
    in.poseCounter = tick;
    camera.worldToView = core::identity();   // the matrix of the tick before (each tick's pose stores its own, so it is put back)
    stepIntroCameraStage(camera, path, course, k, in, random, shake);
    CHECK(random.state == expected.state);   // two draws a tick, whatever the level
    CHECK(shake.x == pairX && shake.y == pairY);
    CHECK(camera.eye.x == 4000.0f + pairX && camera.eye.y == -50.0f + pairY && camera.eye.z == 0.0f);   // the eye by the turned pair as it is
    // The target by it times the distance, the word and the level plus one: the pose's pitch and yaw are the angles to that point (atan2 of the offsets, in the pose's own order), so they are compared by value.
    const float scale = (80.0f * 0.5f) * 4.0f;
    const core::Vec4 shakenTarget{4000.0f + pairX * scale, -50.0f + pairY * scale, 80.0f, 1.0f}, shakenEye{4000.0f + pairX, -50.0f + pairY, 0.0f, 600.0f};
    const IntroPose pose = introPoseOf({shakenEye, shakenTarget, 600.0f, 0.0f}, k.nearRatio);
    CHECK(camera.angles.x == pose.pitch && camera.angles.y == pose.yaw);
  }
  // Level 0 scales by 1 (the branch skips the multiplication: the same float), and a shot with no shake bit draws nothing.
  path.shots[0].shot.effects->shakeLevel = 0;
  CameraState again;
  again.worldToView = core::identity();
  core::LibraryRandomStream one{1};
  ShakeState fresh;
  stepIntroCameraStage(again, path, course, k, in, one, fresh);
  CHECK(one.state != 1 && fresh.x != 0.0f);
  path.shots[0].shot.effects->shake = false;
  core::LibraryRandomStream none{1};
  ShakeState untouched;
  stepIntroCameraStage(again, path, course, k, in, none, untouched);
  CHECK(none.state == 1 && untouched.x == 0.0f && untouched.y == 0.0f);
}

// The effects record (docs/behaviour/depth-of-field.md 2; 0x2429D0): the focal length it may set, and the depth of field's rectangle under the two switches.
void theEffectsRecordSetsTheFocalLengthAndTheDepthOfFieldsRectangle() {
  CameraConstants k;
  k.dofDistanceScale = 2.0f;
  k.dofFocalScale = 1.0f;
  k.dofNearRatio = 0.01f;
  k.dofFar = 65535.0f;
  const auto viewAt = [](float focal) {
    IntroView view;
    view.eye = {0.0f, 0.0f, 0.0f, 1.0f};
    view.target = {3.0f, 4.0f, 0.0f, 1.0f};   // the eye is 5 from the target
    view.focal = focal;
    return view;
  };
  CHECK(introDistance(viewAt(1.0f).eye, viewAt(1.0f).target) == 5.0f);

  ShotEffects fx;
  fx.autoFocal = true;
  fx.focalPerDistance = 100.0f;
  fx.focalMin = 50.0f;
  fx.focalMax = 400.0f;
  IntroView view = viewAt(530.0f);
  const float distance = introDistance(view.eye, view.target);
  CHECK(introDepthOfField(fx, view.focal, distance, k).roundTrips == 0);   // the depth of field's own switch is off
  CHECK(introFocalLength(fx, view.focal, distance) == 400.0f);             // 500, held to the maximum
  fx.focalPerDistance = 10.0f;
  CHECK(introFocalLength(fx, view.focal, distance) == 50.0f);
  fx.focalPerDistance = 20.0f;
  CHECK(introFocalLength(fx, view.focal, distance) == 100.0f);
  fx.focalMin = 500.0f;   // the minimum is applied first, then the maximum: a minimum above the maximum ends at the maximum
  fx.focalMax = 200.0f;
  CHECK(introFocalLength(fx, view.focal, distance) == 200.0f);
  fx.autoFocal = false;
  CHECK(introFocalLength(fx, 530.0f, distance) == 530.0f);   // no switch: the shot's own

  // The rectangle as the file has it: no switch moves it; the projection's near plane is the focal length times the ratio.
  ShotEffects dof;
  dof.depthOfField = true;
  dof.roundTrips = 2;
  dof.rect = {1.0f, 2.0f, 3.0f, 4.0f};
  view = viewAt(5.0f);
  DepthOfFieldRecord record = introDepthOfField(dof, view.focal, distance, k);
  CHECK(record.roundTrips == 2 && record.rect[0] == 1.0f && record.rect[1] == 2.0f && record.rect[2] == 3.0f && record.rect[3] == 4.0f);
  CHECK(near(record.projectionNear, 0.05f) && record.projectionFar == 65535.0f);
  // The add switch moves the two starts out by the distance (5), the lengths stay.
  dof.addDistance = true;
  record = introDepthOfField(dof, view.focal, distance, k);
  CHECK(record.rect[0] == 6.0f && record.rect[1] == 7.0f && record.rect[2] == 3.0f && record.rect[3] == 4.0f);
  // The scaled switch (it wins over the add): with the distance 5, the focal length 5 and the constants 2 and 1 the ratio is 2 for the starts, so they scale by 4; the lengths scale by the ratio at
  // the distance out to their band's start (5 + 4 = 9 for the far one: 3.6, and 5 + 8 = 13 for the near one: 5.2), then the starts move out by the distance.
  dof.scaled = true;
  dof.rect = {1.0f, 2.0f, 1.0f, 1.0f};
  record = introDepthOfField(dof, view.focal, distance, k);
  CHECK(near(record.rect[0], 4.0f + 5.0f) && near(record.rect[1], 8.0f + 5.0f) && near(record.rect[2], 3.6f * 3.6f) && near(record.rect[3], 5.2f * 5.2f));
  // No round trips switch, no record.
  dof.depthOfField = false;
  CHECK(introDepthOfField(dof, view.focal, distance, k).roundTrips == 0);
}

}  // namespace

int main() {
  theShotACounterIsInAndHowFarThroughIt();
  theEaseIsACubicCutToTheUnitInterval();
  theFiveKindsOfPoint();
  aShotBlendsItsKeyframesOrIsItsFirst();
  thePoseLooksFromTheEyeToTheTarget();
  theHintIsTruncatedAndHeldToTheCourse();
  theNodeSearchWalksOutwardFromTheHint();
  theStageSetsTheCameraWordsAndCountsTheCuts();
  theEffectsRecordSetsTheFocalLengthAndTheDepthOfFieldsRectangle();
  theInverseOfAFrameUndoesItsTranslation();
  theShakeJittersTheEyeAndTheTarget();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("intro camera: ok\n");
  return 0;
}
