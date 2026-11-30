// The view contract (src/view, docs/behaviour/view.md): the interpolation of two ticks' facts and the hash of one. What each test protects is
// stated at it. The reference arithmetic here (acos, sin, doubles) is the test's; the code under test uses none of it.
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <functional>
#include <vector>

#include "check.h"
#include "core/rotation.h"
#include "view/interpolate.h"
#include "view/detail/quaternion.h"
#include "view/view_hash.h"

using namespace kamata::view;
using kamata::core::Mat4;
using kamata::core::Vec4;

int g_failures = 0;

namespace {

constexpr float kPi = 3.14159265358979f;

Mat4 identityPose() { return kamata::core::identity(); }

// A pose turned about the y axis by the game's own rotation (core/rotation.h: no host sine, so the golden hash's inputs are the same everywhere).
Mat4 yawPose(float angle, float x, float y, float z) {
  Mat4 m = kamata::core::rotationY(angle);
  m.row[3] = {x, y, z, 1.0f};
  return m;
}

bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

ViewFacts makeFacts(float step) {
  ViewFacts f{};
  f.camera.pose = yawPose(0.30f + step * 0.02f, 10.0f + step, 2.0f, -5.0f + step);
  f.camera.verticalFieldOfView = 0.6f + step * 0.001f;
  f.camera.horizontalFieldOfView = 0.9f + step * 0.001f;
  f.camera.nearDistance = 0.5f;
  f.camera.farDistance = 900.0f;
  f.camera.mode = 1;
  f.camera.cut = 3;
  f.carCount = 3;
  for (int i = 0; i < 3; ++i) {
    CarFacts& car = f.cars[static_cast<std::size_t>(i)];
    car.pose = yawPose(0.1f * static_cast<float>(i) + step * 0.03f, 20.0f * static_cast<float>(i) + step, 0.0f, 100.0f + step);
    for (int w = 0; w < kWheelsPerCar; ++w) {
      WheelFacts& wheel = car.wheels[static_cast<std::size_t>(w)];
      wheel.anchor = {w < 2 ? -0.8f : 0.8f, -0.3f + step * 0.001f, w % 2 == 0 ? 1.3f : -1.3f, 1.0f};
      wheel.spin = 1.0f + step * 0.5f;
      wheel.spinStep = 0.5f;
      wheel.yaw = w < 2 ? 0.05f * step : 0.0f;
      wheel.camber = 0.02f * static_cast<float>(w);
    }
    car.model = static_cast<std::uint8_t>(i);
    car.detail = 1;
    car.visible = true;
    car.cut = 7;
    car.reflection = {.fade = 64 + static_cast<std::int32_t>(step), .angle = 0.5f + step * 0.01f, .vOffset = 0x883 + static_cast<std::int32_t>(step), .uOffset = 0x1F00 - static_cast<std::int32_t>(step), .mode = ReflectionMode::Open, .decal = true};
  }
  f.course.blockCount = 2;
  f.course.blocks[0] = {11, 0};
  f.course.blocks[1] = {12, 1};
  f.light.count = 1;
  f.light.directional[0] = {{0.0f, 1.0f, 0.0f, 0.0f}, {1.0f, 0.9f, 0.8f}};
  f.light.ambient = {0.2f, 0.2f, 0.3f};
  f.fog = {100.0f, 800.0f, {0.5f, 0.6f, 0.7f}};
  f.hud.kind = 1;
  f.hud.lapRowCount = 3;
  f.hud.raceMode = kamata::core::RaceMode::NinetyNineTrial;
  f.hud.manual = 1;
  f.hud.gear = 3;
  f.hud.place = 4;
  f.hud.lap = 2;
  f.hud.lapThreshold = 3;
  f.hud.shownSpeed = 150;
  f.hud.revs = 6153;
  f.hud.lit = true;
  f.hud.bestLap = 59765;
  f.hud.total = 2773;
  f.hud.countdown = -1;
  f.hud.lapRows = {2773, 0, -1, 7, 8};
  f.hud.banner = {2, 90000, 17};
  f.hud.message = true;
  f.hud.results = 14;
  f.hud.startClock = 50;
  f.sceneCut = 1;
  f.sparks.count = 2;
  f.sparks.bursts[0] = {.age = 3, .origin = {10.0f, 2.0f, -4.0f, 1.0f}, .direction = {0.0f, 0.0f, 1.0f, 0.0f}, .libraryRandomBefore = 12345};
  f.sparks.bursts[1] = {.age = 9, .origin = {-1.0f, 5.0f, 8.0f, 1.0f}, .direction = {1.0f, 0.0f, 0.0f, 0.0f}, .libraryRandomBefore = 777};
  f.sparks.bursts[2].age = 40;   // past the count: the hash must not see it
  f.scenery.count = 2;
  for (int i = 0; i < 2; ++i) {
    SceneryObjectFacts& object = f.scenery.objects[static_cast<std::size_t>(i)];
    object.slot = static_cast<std::uint8_t>(3 + 4 * i);
    object.type = static_cast<std::uint8_t>(i == 0 ? 5 : 0);
    object.partCount = static_cast<std::uint8_t>(1 + 2 * i);
    object.generation = static_cast<CutGeneration>(8 + i);
    object.light.count = 1;
    object.light.directional[0] = {{0.0f, 1.0f, 0.0f, 0.0f}, {0.5f, 0.6f, 0.7f}};
    object.light.ambient = {0.1f, 0.2f, 0.3f};
    for (int part = 0; part < object.partCount; ++part) object.parts[static_cast<std::size_t>(part)] = yawPose(0.2f * static_cast<float>(part) + step * 0.04f, 300.0f + 50.0f * static_cast<float>(part) + step * 5.0f, -1.0f, 40.0f * static_cast<float>(i));
  }
  f.scenery.objects[2].parts[0].row[3].x = 31.0f;   // past the count: the hash must not see it
  f.scenery.objects[1].lampCount = 2;               // the second object (the helicopter) shows two lamps, and a third past the count
  for (int lamp = 0; lamp < 3; ++lamp) {
    SceneryLampFacts& l = f.scenery.objects[1].lamps[static_cast<std::size_t>(lamp)];
    l.place = {1.0f + static_cast<float>(lamp), 2.0f, 3.0f};
    l.colour = {static_cast<std::uint8_t>(10 + lamp), 20, 30};
    l.facing = lamp == 1;
    l.levelA = static_cast<std::uint16_t>(128 - lamp);
    l.levelB = static_cast<std::uint16_t>(48 + lamp);
    l.sizeMin = 0.34f;
    l.sizeMul = 1.5f;
  }
  f.scenery.beacon.lit = true;
  f.scenery.beacon.facing = 0.8f;
  f.scenery.beacon.colour = {255, 255, 255, 128};
  f.scenery.beacon.world = yawPose(1.0f + step * 0.1f, 4923.2f, -832.0f, 3101.6f);
  return f;
}

// The facts of these tests are on the heap: a ViewFacts is some 85 KB and a function that holds ten of them, and the temporaries of a blend, overflows a 1 MB stack under clang-cl.
using HeapFacts = std::unique_ptr<ViewFacts>;
HeapFacts heapOf(const ViewFacts& facts) { return std::make_unique<ViewFacts>(facts); }
HeapFacts blended(const ViewFacts& previous, const ViewFacts& current, float alpha) { return std::make_unique<ViewFacts>(interpolate(previous, current, alpha)); }

// The scenery objects (docs/behaviour/scenery-objects.md 5): the parts of an object that is in both ticks (the same slot and generation) are blended like a car's pose, the light and the type are the
// current tick's, and an object that is new, or whose slot holds another object or one that started over (another generation), or whose parts differ in number, is not blended.
void testScenery() {
  const HeapFacts a = heapOf(makeFacts(0)), b = heapOf(makeFacts(4));
  const HeapFacts half = blended(*a, *b, 0.5f);
  CHECK(half->scenery.count == 2);
  CHECK(near(half->scenery.objects[0].parts[0].row[3].x, 0.5f * (a->scenery.objects[0].parts[0].row[3].x + b->scenery.objects[0].parts[0].row[3].x), 1e-3f));
  CHECK(near(half->scenery.objects[1].parts[2].row[3].x, 0.5f * (a->scenery.objects[1].parts[2].row[3].x + b->scenery.objects[1].parts[2].row[3].x), 1e-3f));
  CHECK(half->scenery.objects[1].parts[0].row[3].x != b->scenery.objects[1].parts[0].row[3].x);   // every part of the object moves
  CHECK(half->scenery.objects[0].slot == 3 && half->scenery.objects[0].type == 5 && half->scenery.objects[1].partCount == 3);
  CHECK(sameSceneryObject(a->scenery, b->scenery.objects[1]) == &a->scenery.objects[1]);
  // The lamps are the current tick's (a blink is a pure function of the field: not blended); the beacon's bone is blended as a pose is (testBeacon).
  CHECK(half->scenery.objects[1].lampCount == 2 && half->scenery.objects[1].lamps[1].place == b->scenery.objects[1].lamps[1].place && half->scenery.objects[1].lamps[0].levelA == b->scenery.objects[1].lamps[0].levelA);
  CHECK(a->scenery.beacon.world.row[0].x != b->scenery.beacon.world.row[0].x && half->scenery.beacon.world.row[0].x != b->scenery.beacon.world.row[0].x && half->scenery.beacon.lit);

  HeapFacts restarted = heapOf(*b);   // slot 3 holds an object that started over: its pose is the current tick's, the other object's is blended
  restarted->scenery.objects[0].generation += 1;
  const HeapFacts cut = blended(*a, *restarted, 0.5f);
  CHECK(sameSceneryObject(a->scenery, restarted->scenery.objects[0]) == nullptr);
  CHECK(cut->scenery.objects[0].parts[0].row[3].x == b->scenery.objects[0].parts[0].row[3].x);
  CHECK(near(cut->scenery.objects[1].parts[0].row[3].x, half->scenery.objects[1].parts[0].row[3].x, 0.0f));

  HeapFacts moved = heapOf(*b);       // the same generation in another slot is another object
  moved->scenery.objects[1].slot += 1;
  CHECK(sameSceneryObject(a->scenery, moved->scenery.objects[1]) == nullptr);
  CHECK(blended(*a, *moved, 0.5f)->scenery.objects[1].parts[0].row[3].x == b->scenery.objects[1].parts[0].row[3].x);

  HeapFacts changed = heapOf(*b);     // a type whose number of parts changed under the same slot and generation is not blended
  changed->scenery.objects[1].partCount = 2;
  CHECK(blended(*a, *changed, 0.5f)->scenery.objects[1].parts[0].row[3].x == b->scenery.objects[1].parts[0].row[3].x);

  HeapFacts none = heapOf(*a);        // an object that was not in the previous facts
  none->scenery.count = 0;
  CHECK(blended(*none, *b, 0.5f)->scenery.objects[0].parts[0].row[3].x == b->scenery.objects[0].parts[0].row[3].x);
  CHECK(hashViewFacts(*blended(*a, *b, 0.0f)) == hashViewFacts(*a) && hashViewFacts(*blended(*a, *b, 1.0f)) == hashViewFacts(*b));   // the ends are exact with objects in the facts
}

bool nearRotation(const Mat4& a, const Mat4& b, float tolerance) {
  for (int row = 0; row < 3; ++row) {
    if (!near(a.row[row].x, b.row[row].x, tolerance) || !near(a.row[row].y, b.row[row].y, tolerance) || !near(a.row[row].z, b.row[row].z, tolerance)) return false;
  }
  return true;
}

// The night beacon (D534): its bone turns three degrees a tick, and a picture between two ticks shows it at the angle between them, by the shorter way round (the wrap at half a turn is no jump). A beacon that
// is not lit on both ticks is the newer tick's, and the lamp's facing value and colour are the newer tick's.
void testBeacon() {
  const HeapFacts a = heapOf(makeFacts(0)), b = heapOf(makeFacts(4));
  const HeapFacts half = blended(*a, *b, 0.5f);   // the beacon's angles are 1.0 and 1.4
  CHECK(nearRotation(half->scenery.beacon.world, kamata::core::rotationY(1.2f), 1e-4f));
  CHECK(near(half->scenery.beacon.world.row[3].x, 0.5f * (a->scenery.beacon.world.row[3].x + b->scenery.beacon.world.row[3].x), 1e-3f));
  CHECK(half->scenery.beacon.facing == b->scenery.beacon.facing && half->scenery.beacon.colour == b->scenery.beacon.colour);
  const HeapFacts quarter = blended(*a, *b, 0.25f);
  CHECK(nearRotation(quarter->scenery.beacon.world, kamata::core::rotationY(1.1f), 1e-3f));

  // Across the wrap: 3.12 and -3.12 are 0.0832 apart through half a turn, and the middle is half a turn, not zero.
  HeapFacts before = heapOf(*a), after = heapOf(*b);
  before->scenery.beacon.world = yawPose(3.12f, 4923.2f, -832.0f, 3101.6f);
  after->scenery.beacon.world = yawPose(-3.12f, 4923.2f, -832.0f, 3101.6f);
  const HeapFacts across = blended(*before, *after, 0.5f);
  CHECK(nearRotation(across->scenery.beacon.world, kamata::core::rotationY(kPi), 1e-3f));
  CHECK(across->scenery.beacon.world.row[2].z < -0.99f);
  const HeapFacts third = blended(*before, *after, 0.25f);   // a quarter of the way: 3.12 + 0.25 * 0.0832
  CHECK(nearRotation(third->scenery.beacon.world, kamata::core::rotationY(3.12f + 0.25f * (2.0f * kPi - 6.24f)), 1e-3f));

  HeapFacts unlit = heapOf(*a);   // not lit on the older tick: the newer tick's matrix as it is
  unlit->scenery.beacon.lit = false;
  const HeapFacts came = blended(*unlit, *b, 0.5f);
  CHECK(came->scenery.beacon.lit && came->scenery.beacon.world.row[0].x == b->scenery.beacon.world.row[0].x && came->scenery.beacon.world.row[3].x == b->scenery.beacon.world.row[3].x);
  HeapFacts off = heapOf(*b);   // lit before, not now: the newer tick's
  off->scenery.beacon.lit = false;
  const HeapFacts went = blended(*a, *off, 0.5f);
  CHECK(!went->scenery.beacon.lit && went->scenery.beacon.world.row[0].x == b->scenery.beacon.world.row[0].x);
  CHECK(hashViewFacts(*blended(*a, *b, 0.0f)) == hashViewFacts(*a) && hashViewFacts(*blended(*a, *b, 1.0f)) == hashViewFacts(*b));
}

// The ends are exact: nothing about the arithmetic is trusted to land on them.
void testEndsAreExact() {
  const ViewFacts a = makeFacts(0), b = makeFacts(1);
  CHECK(hashViewFacts(interpolate(a, b, 0.0f)) == hashViewFacts(a));
  CHECK(hashViewFacts(interpolate(a, b, 1.0f)) == hashViewFacts(b));
  CHECK(hashViewFacts(a) != hashViewFacts(b));
}

void testStraightBlends() {
  const ViewFacts a = makeFacts(0), b = makeFacts(2);
  const ViewFacts m = interpolate(a, b, 0.5f);
  const ReflectionFacts& mr = m.cars[0].reflection; const ReflectionFacts& br = b.cars[0].reflection;
  CHECK(mr.fade == br.fade && mr.angle == br.angle && mr.vOffset == br.vOffset && mr.uOffset == br.uOffset && mr.mode == br.mode && mr.decal == br.decal);   // the newer tick's, not blended
  CHECK(near(m.camera.pose.row[3].x, 11.0f, 1e-6f));    // 10 and 12
  CHECK(near(m.camera.verticalFieldOfView, 0.601f, 1e-6f) && near(m.camera.horizontalFieldOfView, 0.901f, 1e-6f));
  CHECK(near(m.cars[1].wheels[0].anchor.y, -0.299f, 1e-6f));
  CHECK(near(m.cars[1].wheels[0].yaw, 0.05f, 1e-6f));
  CHECK(m.camera.mode == 1 && m.cars[2].model == 2 && m.course.blockCount == 2 && m.hud.place == 4);   // the chosen ones are the current's
}

// The rotation between two yaws is the yaw in between, to the accuracy of the normalised blend.
void testRotationBetween() {
  ViewFacts a = makeFacts(0), b = makeFacts(0);
  a.camera.pose = yawPose(0.0f, 0, 0, 0);
  b.camera.pose = yawPose(0.4f, 0, 0, 0);
  const ViewFacts m = interpolate(a, b, 0.5f);
  const Mat4 expected = yawPose(0.2f, 0, 0, 0);
  for (int r = 0; r < 3; ++r) {
    CHECK(near(m.camera.pose.row[r].x, expected.row[r].x, 2e-6f));
    CHECK(near(m.camera.pose.row[r].y, expected.row[r].y, 2e-6f));
    CHECK(near(m.camera.pose.row[r].z, expected.row[r].z, 2e-6f));
  }
  CHECK(m.camera.pose.row[3].w == 1.0f);
}

// A rotation turned nearly a whole circle the other way is the same rotation: q and -q must take the short arc.
void testShorterArc() {
  const Quaternion identity{1, 0, 0, 0};
  const float half = 0.2f;
  const Quaternion nearest{-std::cos(half), 0.0f, -std::sin(half), 0.0f};   // the rotation by 0.4 about y, as -q
  const Quaternion q = blend(identity, nearest, 0.5f);
  CHECK(near(q.y, std::sin(0.5f * half), 2e-3f));            // the nearer sign is taken: +sin, not -sin
  CHECK(std::fabs(q.w) > 0.98f);                           // not near the far side of the sphere
  Mat4 m = identityPose();
  setRotation(m, q);
  CHECK(near(m.row[0].x, std::cos(0.2f), 2e-3f));          // the rotation by about 0.2
}

// The matrix and its quaternion are the same rotation, for the four branches of the conversion (a turn of each size about each axis).
void testQuaternionRoundTrip() {
  const float angles[] = {0.3f, 2.0f, 3.1f, -2.5f};
  for (const float angle : angles) {
    const float s = std::sin(0.5f * angle), c = std::cos(0.5f * angle);
    const Quaternion axes[] = {{c, s, 0, 0}, {c, 0, s, 0}, {c, 0, 0, s}, {c, 0.5773503f * s, 0.5773503f * s, 0.5773503f * s}};
    for (const Quaternion& q : axes) {
      Mat4 m = identityPose();
      setRotation(m, q);
      const Quaternion back = quaternionOfRotation(m);
      Mat4 again = identityPose();
      setRotation(again, back);
      for (int r = 0; r < 3; ++r) {
        CHECK(near(again.row[r].x, m.row[r].x, 2e-6f));
        CHECK(near(again.row[r].y, m.row[r].y, 2e-6f));
        CHECK(near(again.row[r].z, m.row[r].z, 2e-6f));
      }
    }
  }
}

// How far the normalised blend is from the spherical one, measured over the half radian a tick can turn: the figure the header names.
void testBlendAgainstSpherical() {
  double worst = 0.0;
  for (double t = 0.05; t < 0.96; t += 0.05) {
    const double angle = 0.5, half = 0.5 * angle;
    const Quaternion q = blend({1, 0, 0, 0}, {static_cast<float>(std::cos(half)), 0, static_cast<float>(std::sin(half)), 0}, static_cast<float>(t));
    const double got = 2.0 * std::atan2(static_cast<double>(q.y), static_cast<double>(q.w));
    worst = std::fmax(worst, std::fabs(got - t * angle) / angle);
  }
  std::printf("view: blend against spherical, worst %.4f of the angle over a half radian\n", worst);
  CHECK(worst < 0.005);
}

// A jump is never blended: the part that jumped is the current tick's for any alpha above 0, and alpha 0 is still the previous tick.
void testCuts() {
  const HeapFacts a = heapOf(makeFacts(0));
  const HeapFacts b = heapOf(makeFacts(1));

  HeapFacts cameraJump = heapOf(*b);
  cameraJump->camera.cut += 1;
  const HeapFacts c = blended(*a, *cameraJump, 0.5f);
  CHECK(c->camera.pose.row[3].x == cameraJump->camera.pose.row[3].x);               // the camera is the current one
  CHECK(c->cars[0].pose.row[3].x != cameraJump->cars[0].pose.row[3].x);             // the cars still blend
  CHECK(cameraCut(*a, *cameraJump) && !cameraCut(*a, *b));

  HeapFacts carJump = heapOf(*b);
  carJump->cars[1].cut += 1;
  const HeapFacts d = blended(*a, *carJump, 0.5f);
  CHECK(d->cars[1].pose.row[3].x == carJump->cars[1].pose.row[3].x);
  CHECK(d->cars[0].pose.row[3].x != carJump->cars[0].pose.row[3].x);
  CHECK(carCut(*a, *carJump, 1) && !carCut(*a, *carJump, 0));

  const HeapFacts appears = heapOf(*b);
  HeapFacts hidden = heapOf(*a);
  hidden->cars[2].visible = false;
  CHECK(carCut(*hidden, *appears, 2));                                              // a car that was not there has nothing to blend from
  CHECK(carCut(*appears, *hidden, 2));

  HeapFacts fewer = heapOf(*b);
  fewer->carCount = 2;                                                              // car 2 gone from the current tick
  CHECK(carCut(*a, *fewer, 2) && !carCut(*a, *fewer, 1));
  const HeapFacts g = blended(*a, *fewer, 0.5f);
  CHECK(g->carCount == 2 && g->cars[1].pose.row[3].x != fewer->cars[1].pose.row[3].x);

  HeapFacts sceneJump = heapOf(*b);
  sceneJump->sceneCut += 1;
  CHECK(sceneCut(*a, *sceneJump) && !sceneCut(*a, *b));
  CHECK(hashViewFacts(*blended(*a, *sceneJump, 0.25f)) == hashViewFacts(*sceneJump));
  CHECK(hashViewFacts(*blended(*a, *sceneJump, 0.0f)) == hashViewFacts(*a));
}

// The spin turns by the tick's own step, so a wheel that turns more than half a revolution in a tick runs forward, not back.
void testSpinDoesNotAlias() {
  ViewFacts a = makeFacts(0), b = makeFacts(0);
  const float step = 4.2f;                                    // more than pi: a difference of the wrapped angles would be 4.2 - 2 pi
  a.cars[0].wheels[0].spin = 5.0f;
  b.cars[0].wheels[0].spin = 5.0f + step - 2.0f * kPi;        // the wrapped angle after the tick
  b.cars[0].wheels[0].spinStep = step;
  const ViewFacts m = interpolate(a, b, 0.25f);
  CHECK(near(m.cars[0].wheels[0].spin, b.cars[0].wheels[0].spin - 0.75f * step, 1e-5f));
  const ViewFacts q = interpolate(a, b, 0.75f);
  CHECK(q.cars[0].wheels[0].spin > m.cars[0].wheels[0].spin);  // later in the tick is further along
}

// A stationary pose is kept as it is, not run through a quaternion.
void testEqualRotationKept() {
  const ViewFacts a = makeFacts(0);
  ViewFacts b = a;
  b.cars[0].pose.row[3].x += 1.0f;
  b.cars[0].cut = a.cars[0].cut;
  const ViewFacts m = interpolate(a, b, 0.3f);
  for (int r = 0; r < 3; ++r) {
    CHECK(std::bit_cast<std::uint32_t>(m.cars[0].pose.row[r].x) == std::bit_cast<std::uint32_t>(a.cars[0].pose.row[r].x));
    CHECK(std::bit_cast<std::uint32_t>(m.cars[0].pose.row[r].z) == std::bit_cast<std::uint32_t>(a.cars[0].pose.row[r].z));
  }
}

// Every part that counts changes the hash; what does not count (the tails past the counts) does not.
void testCapacity() {
  ViewFacts f = makeFacts(0);
  CHECK(withinCapacity(f));
  f.carCount = kMaxCars + 1;
  CHECK(!withinCapacity(f));
  f.carCount = 1;
  f.course.blockCount = kMaxDrawnBlocks + 1;
  CHECK(!withinCapacity(f));
  f.course.blockCount = 0;
  f.light.count = kMaxLights + 1;
  CHECK(!withinCapacity(f));
  f.light.count = 0;
  f.sparks.count = kMaxSparkBursts + 1;
  CHECK(!withinCapacity(f));
  f.sparks.count = 0;
  f.scenery.count = kMaxSceneryObjects + 1;
  CHECK(!withinCapacity(f));
  f.scenery.count = 2;
  f.scenery.objects[1].partCount = kMaxSceneryParts + 1;   // an object with more parts than it has matrices for
  CHECK(!withinCapacity(f));
  f.scenery.objects[1].partCount = kMaxSceneryParts;
  f.scenery.objects[1].lampCount = kMaxSceneryLamps + 1;   // an object with more lamps than it has room for
  CHECK(!withinCapacity(f));
  f.scenery.objects[1].lampCount = kMaxSceneryLamps;
  CHECK(withinCapacity(f));
}

void testHashSeesEveryField() {
  ViewFacts base = makeFacts(0);
  base.particles.count = 2;   // two live particles, and a third past the count that the hash must not see
  base.particles.particles[1] = {.position = {1.0f, 2.0f, 3.0f, 1.0f}, .size = 20.0f, .colour = {4, 5, 6}, .alpha = 7, .texture = {8, 9, 10, 11}};
  base.particles.particles[2].size = 77.0f;
  const std::uint64_t reference = hashViewFacts(base);
  std::vector<std::function<void(ViewFacts&)>> changes;
  const auto addMatrix = [&changes](const std::function<Mat4&(ViewFacts&)>& pick) {
    for (int r = 0; r < 4; ++r) {
      changes.push_back([pick, r](ViewFacts& f) { pick(f).row[r].x += 1.0f; });
      changes.push_back([pick, r](ViewFacts& f) { pick(f).row[r].y += 1.0f; });
      changes.push_back([pick, r](ViewFacts& f) { pick(f).row[r].z += 1.0f; });
      changes.push_back([pick, r](ViewFacts& f) { pick(f).row[r].w += 1.0f; });
    }
  };
  addMatrix([](ViewFacts& f) -> Mat4& { return f.camera.pose; });
  addMatrix([](ViewFacts& f) -> Mat4& { return f.cars[1].pose; });
  changes.push_back([](ViewFacts& f) { f.camera.verticalFieldOfView += 1; });
  changes.push_back([](ViewFacts& f) { f.camera.horizontalFieldOfView += 1; });
  changes.push_back([](ViewFacts& f) { f.camera.nearDistance += 1; });
  changes.push_back([](ViewFacts& f) { f.camera.farDistance += 1; });
  changes.push_back([](ViewFacts& f) { f.camera.mode += 1; });
  changes.push_back([](ViewFacts& f) { f.camera.cut += 1; });
  changes.push_back([](ViewFacts& f) { f.carCount = 2; });
  changes.push_back([](ViewFacts& f) { f.scenery.count = 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].slot += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].type += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].partCount = 2; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].generation += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].light.directional[0].colour.green += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].light.ambient.blue += 1; });
  addMatrix([](ViewFacts& f) -> Mat4& { return f.scenery.objects[1].parts[2]; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].lampCount = 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].lamps[1].place[1] += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].lamps[1].colour[2] += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].lamps[1].facing = false; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].lamps[0].levelA += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].lamps[0].levelB += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].lamps[0].sizeMin += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.objects[1].lamps[0].sizeMul += 1; });
  changes.push_back([](ViewFacts& f) { f.scenery.beacon.lit = false; });
  changes.push_back([](ViewFacts& f) { f.scenery.beacon.facing += 0.1f; });
  changes.push_back([](ViewFacts& f) { f.scenery.beacon.colour[3] = 64; });
  addMatrix([](ViewFacts& f) -> Mat4& { return f.scenery.beacon.world; });
  changes.push_back([](ViewFacts& f) { f.cars[2].wheels[3].anchor.x += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[2].wheels[3].anchor.w += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[2].wheels[3].spin += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[2].wheels[3].spinStep += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[2].wheels[3].yaw += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[2].wheels[3].camber += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[1].tableColours[4].red += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[1].tableColours[5].alpha += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[1].extra.lampTurn += 0.25f; });
  changes.push_back([](ViewFacts& f) { f.cars[1].extra.steering += 0.25f; });
  changes.push_back([](ViewFacts& f) { f.cars[0].model += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[0].detail += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[0].visible = false; });
  changes.push_back([](ViewFacts& f) { f.cars[0].cut += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[0].reflection.fade += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[0].reflection.angle += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[0].reflection.vOffset += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[0].reflection.uOffset += 1; });
  changes.push_back([](ViewFacts& f) { f.cars[0].reflection.mode = ReflectionMode::Tunnel; });
  changes.push_back([](ViewFacts& f) { f.cars[0].reflection.mode = ReflectionMode::OpenThird; });
  changes.push_back([](ViewFacts& f) { f.cars[0].reflection.decal = false; });
  changes.push_back([](ViewFacts& f) { f.course.blockCount = 1; });
  changes.push_back([](ViewFacts& f) { f.course.blocks[1].block += 1; });
  changes.push_back([](ViewFacts& f) { f.course.blocks[1].detail += 1; });
  changes.push_back([](ViewFacts& f) { f.light.count = 0; });
  changes.push_back([](ViewFacts& f) { f.light.directional[0].direction.y += 1; });
  changes.push_back([](ViewFacts& f) { f.light.directional[0].colour.blue += 1; });
  changes.push_back([](ViewFacts& f) { f.light.ambient.green += 1; });
  changes.push_back([](ViewFacts& f) { f.fog.nearDistance += 1; });
  changes.push_back([](ViewFacts& f) { f.fog.farDistance += 1; });
  changes.push_back([](ViewFacts& f) { f.fog.rampStart += 1; });
  changes.push_back([](ViewFacts& f) { f.fog.colour.red += 1; });
  changes.push_back([](ViewFacts& f) { f.billboard.weight += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.kind += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lapRowCount += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.raceMode = f.hud.raceMode == kamata::core::RaceMode::Duel ? kamata::core::RaceMode::PacMan : kamata::core::RaceMode::Duel; });
  changes.push_back([](ViewFacts& f) { f.hud.manual += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.gear += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.place += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lap += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lapThreshold += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.shownSpeed += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.revs += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lit = !f.hud.lit; });
  changes.push_back([](ViewFacts& f) { f.hud.bestLap += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.total += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.countdown += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.message = !f.hud.message; });
  changes.push_back([](ViewFacts& f) { f.hud.results += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lapRows[0] += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lapRows[1] += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lapRows[2] += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lapRows[3] += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.lapRows[4] += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.banner.kind += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.banner.value += 1; });
  changes.push_back([](ViewFacts& f) { f.hud.banner.timer += 1; });
  changes.push_back([](ViewFacts& f) { f.particles.count = 1; });
  changes.push_back([](ViewFacts& f) { f.particles.particles[1].position.x += 1.0f; });
  changes.push_back([](ViewFacts& f) { f.particles.particles[1].position.y += 1.0f; });
  changes.push_back([](ViewFacts& f) { f.particles.particles[1].position.z += 1.0f; });
  changes.push_back([](ViewFacts& f) { f.particles.particles[1].position.w += 1.0f; });
  changes.push_back([](ViewFacts& f) { f.particles.particles[1].size += 1.0f; });
  for (int i = 0; i < 3; ++i) changes.push_back([i](ViewFacts& f) { f.particles.particles[1].colour[static_cast<std::size_t>(i)] += 1; });
  changes.push_back([](ViewFacts& f) { f.particles.particles[1].alpha += 1; });
  for (int i = 0; i < 4; ++i) changes.push_back([i](ViewFacts& f) { f.particles.particles[1].texture[static_cast<std::size_t>(i)] += 1; });
  changes.push_back([](ViewFacts& f) { f.particles.particles[0].alpha += 1; });
  changes.push_back([](ViewFacts& f) { f.sparks.count = 1; });
  changes.push_back([](ViewFacts& f) { f.sparks.bursts[1].age += 1; });
  changes.push_back([](ViewFacts& f) { f.sparks.bursts[1].libraryRandomBefore += 1; });
  for (const auto pick : {+[](ViewFacts& f) -> Vec4& { return f.sparks.bursts[1].origin; }, +[](ViewFacts& f) -> Vec4& { return f.sparks.bursts[1].direction; }}) {
    changes.push_back([pick](ViewFacts& f) { pick(f).x += 1.0f; });
    changes.push_back([pick](ViewFacts& f) { pick(f).y += 1.0f; });
    changes.push_back([pick](ViewFacts& f) { pick(f).z += 1.0f; });
    changes.push_back([pick](ViewFacts& f) { pick(f).w += 1.0f; });
  }
  changes.push_back([](ViewFacts& f) { f.sparks.bursts[0].age += 1; });
  changes.push_back([](ViewFacts& f) { f.sceneCut += 1; });
  int index = 0;
  for (const auto& change : changes) {
    ViewFacts f = base;
    change(f);
    if (hashViewFacts(f) == reference) {
      std::printf("FAIL: change %d does not change the hash\n", index);
      ++g_failures;
    }
    ++index;
  }

  ViewFacts tails = base;
  tails.cars[5].pose.row[3].x = 99.0f;                         // past carCount (3)
  tails.course.blocks[500] = {9, 9};                           // past blockCount (2)
  tails.light.directional[3].colour.red = 4.0f;                // past count (1)
  tails.particles.particles[2].size = 5.0f;                    // past the particles' count (2)
  tails.sparks.bursts[5].age = 7;                              // past the bursts' count (2)
  tails.scenery.objects[9].parts[0].row[3].y = 5.0f;           // past the scenery objects' count (2)
  tails.scenery.objects[0].parts[3].row[3].y = 5.0f;           // past that object's part count (1)
  tails.scenery.objects[1].lamps[2].levelA = 7;                // past that object's lamp count (2)
  tails.scenery.objects[0].lamps[0].levelA = 7;                // an object with no lamp showing
  CHECK(hashViewFacts(tails) == reference);
}

// A frame is a list of views (D1095): the second view's facts change the frame's hash, the views blend each on its own, a change in the number of views is a cut and a view that broke the scene they share is seen.
// (The frames are on the heap: a frame is two views of some 85 KB.)
std::unique_ptr<FrameFacts> makeFrame(float step, int views) {
  auto frame = std::make_unique<FrameFacts>();
  frame->viewCount = static_cast<std::uint8_t>(views);
  for (int i = 0; i < views; ++i) {
    frame->views[static_cast<std::size_t>(i)] = makeFacts(step);
    frame->views[static_cast<std::size_t>(i)].index = static_cast<std::uint8_t>(i);
    frame->views[static_cast<std::size_t>(i)].listener.follows = i == 0;
    frame->views[static_cast<std::size_t>(i)].viewport = views == 1 ? ViewportFacts{} : ViewportFacts{0.0f, 0.5f * static_cast<float>(i), 1.0f, 0.5f};
  }
  return frame;
}

std::unique_ptr<FrameFacts> blendedFrame(const FrameFacts& a, const FrameFacts& b, float alpha) {
  auto out = std::make_unique<FrameFacts>();
  CHECK(interpolate(a, b, alpha, *out).ok());
  return out;
}

// The hash of a frame that must be accepted.
std::uint64_t frameHash(const FrameFacts& frame) {
  const auto hashed = hashFrameFacts(frame);
  CHECK(hashed.ok());
  return hashed.value;
}

void testFrames() {
  const auto one = makeFrame(0, 1), two = makeFrame(0, 2), twoLater = makeFrame(3, 2);
  CHECK(withinCapacity(*one) && withinCapacity(*two) && sameScene(*two));
  CHECK(frameHash(*one) != frameHash(*two));   // the count is in the hash
  auto other = std::make_unique<FrameFacts>(*two);
  other->views[1].camera.mode = 7;
  CHECK(frameHash(*other) != frameHash(*two));   // so is every view's own fact
  *other = *two;
  other->views[1].listener.follows = true;   // two listeners: over the contract's capacity, refused (the hash once mixed it in, with the assert gone in release)
  CHECK(!hashFrameFacts(*other).ok());
  *other = *two;
  other->views[1].viewport.height = 1.0f;
  CHECK(frameHash(*other) != frameHash(*two));
  // The views blend each from its own previous: view 1's camera moves between the two ticks the way view 0's does.
  const auto half = blendedFrame(*two, *twoLater, 0.5f);
  const auto secondAlone = std::make_unique<ViewFacts>(interpolate(two->views[1], twoLater->views[1], 0.5f));
  CHECK(half->viewCount == 2 && hashViewFacts(half->views[1]) == hashViewFacts(*secondAlone));
  CHECK(frameHash(*blendedFrame(*two, *twoLater, 0.0f)) == frameHash(*two) && frameHash(*blendedFrame(*two, *twoLater, 1.0f)) == frameHash(*twoLater));
  // A cut of view 1 alone leaves view 0 blended.
  auto cutSecond = std::make_unique<FrameFacts>(*twoLater);
  ++cutSecond->views[1].camera.cut;
  const auto partly = blendedFrame(*two, *cutSecond, 0.5f);
  const auto cutSecondAlone = std::make_unique<ViewFacts>(interpolate(two->views[1], cutSecond->views[1], 0.5f));
  CHECK(hashViewFacts(partly->views[1]) == hashViewFacts(*cutSecondAlone) && hashViewFacts(partly->views[1]) != hashViewFacts(*secondAlone));
  CHECK(hashViewFacts(partly->views[0]) == hashViewFacts(half->views[0]));
  // What the original changes per view is not a break of the scene: a camera, level of detail, visibility, light trails, HUD, fog, course blocks of its own.
  *other = *two;
  ViewFacts& second = other->views[1];
  second.camera.pose.row[3].x += 40.0f;
  second.camera.cut += 5;
  second.cars[0].detail = 3;
  second.cars[1].visible = !second.cars[1].visible;
  second.cars[2].trail.newest = 5;
  second.hud.place = 2;
  second.fog.farDistance = 2550.0f;
  second.course.blockCount = 2;
  second.billboard.weight = 0.5f;
  CHECK(sameScene(*other) && withinCapacity(*other) && frameHash(*other) != frameHash(*two));
  // The listener belongs to exactly one view.
  *other = *two;
  other->views[1].listener.follows = true;
  CHECK(!withinCapacity(*other));
  other->views[0].listener.follows = false;
  other->views[1].listener.follows = false;
  CHECK(!withinCapacity(*other));
  // The second view coming on (1 view to 2) is a cut of the frame: the current tick's, for any alpha above 0.
  CHECK(frameHash(*blendedFrame(*one, *twoLater, 0.5f)) == frameHash(*twoLater));
  // A view with a scene of its own is not one scene.
  *other = *two;
  other->views[1].cars[0].pose.row[3].x += 1.0f;
  CHECK(!sameScene(*other));
  *other = *two;
  other->views[1].raceTicks += 1;
  CHECK(!sameScene(*other));
  // A frame that breaks the scene or the capacity is refused by the hash and the interpolation (run-time checks, not asserts: D1104 hid behind one), and the interpolation leaves `out` as it was.
  const auto hashed = hashFrameFacts(*other);
  CHECK(!hashed.ok() && hashed.error.find("one scene") != std::string::npos);
  auto untouched = std::make_unique<FrameFacts>(*one);
  const std::uint64_t untouchedHash = frameHash(*untouched);
  CHECK(!interpolate(*two, *other, 0.5f, *untouched).ok() && !interpolate(*other, *twoLater, 0.5f, *untouched).ok() && frameHash(*untouched) == untouchedHash);
  auto noView = std::make_unique<FrameFacts>(*one);
  noView->viewCount = 0;
  CHECK(!hashFrameFacts(*noView).ok() && !interpolate(*noView, *one, 0.5f, *untouched).ok());
  // The capacity: the index is the place in the list and the count is 1 or 2.
  *other = *two;
  other->views[1].index = 0;
  CHECK(!withinCapacity(*other));
  *other = *one;
  other->viewCount = 0;
  CHECK(!withinCapacity(*other));
  other->viewCount = kMaxViews + 1;
  CHECK(!withinCapacity(*other));
}

// The hash of the interpolation of fixed inputs, stored: the same on every compiler and every build, or V7's two-compiler hash cannot hold
// (the interpolation uses +, -, *, / and a square root only). When the contract changes on purpose, the new value goes here and into BASELINES.md.
constexpr std::uint64_t kInterpolationGolden = 0x6d3486835540c2a7ull;   // the beacon's bone is blended (D534, K10; no version change: the four intermediate alphas moved, the ends did not); 0xf10a2cfa417b98d7: ViewFacts 34 (CarFacts::tint removed, D75: the version and one mix moved the hash, no value changed); 0xfc1b26d25931581d: ViewFacts 33 (reflection mode 3 is its own value, D1133; only the version moved the value: ViewFacts 32 with the new enum gave 0xaf7924546801df1b); 0xaf7924546801df1b: ViewFacts 32 (the props carry the animated textures' choice, D65 and D170, K3b B4); 0x792e4c9ee15c6e81: ViewFacts 31 (a view may be the rear mirror's, playtest 6);0x7a2c34575e339b97: ViewFacts 30 (each car's shadow frame, playtest 6, D149); 0xb93f3d21f7611a25: ViewFacts 29 (a car only the window's sides hid and its span, playtest 2.1, D1956); 0xdace93e63e3483e3: ViewFacts 28 (the HUD's rival markers, the duel's opponent, the section sign's times and the two-player car class, player, time limit and rivals, K6 M4; 0xcc70ee87bc9cead3 before the last three fields); 0xf4772f29c2fa8b39: ViewFacts 27 (a view carries its index, viewport and listener flag, K6 M2; the car's facts hash in two parts, the scene's and the view's); 0xe599459b903d065b: ViewFacts 26 (the cars' extra-piece turns, D962); 0xb70379ccb6318a99: ViewFacts 25 (the beacon's colour record, K3b W6 review S2); 0xac6954030c53c095: ViewFacts 24 (the scenery objects' lamps and the beacon, K3b W6 piece 3); 0x3a448c31488abc3b: ViewFacts 23 (the scenery objects, K3b W6 piece 2); 0x9a974b48270a155b: ViewFacts 22 (the cars' lamp glow); 0x53f1737e82ecc10b: ViewFacts 21 (the depth of field and the screen fades, K3b flyover F4 and F5); 0x9f2c4ec0194f98b5: ViewFacts 19; ViewFacts 19 (the HUD is shown, K3b flyover F3); 0x6746e932a438b78d: ViewFacts 18 (the bursts of sparks, K3b sparks PR B); 0xf633639d88696fb1: ViewFacts 17 (the race tick count on top of the trails, K3b lamps); 0xd81f2e214148725f: ViewFacts 16 (the cars' light trails, K3b B3d); 0x75fca73c7e68acc7: ViewFacts 16 before the merge with B3d (the race tick count); 0xd49515769f8157c1: ViewFacts 15 (the camera's horizontal field of view, K3b car); 0xa865ac5e1dfe927e: ViewFacts 14 (the HUD start clock, K3b W5b; recomputed at the merge with the particles); 0xb2a28dcd4468888e: ViewFacts 13 (the particles, K3b W8 B3a; recomputed at the merge with K3b W5); 0x398295b510ca97b2: ViewFacts 12 (the props' lit state, K3b W5); 0xf9a3df804d64a5b6: version 11 (the billboards' weight, K3b W4); 0xbf6496625777c2aa: version 10 (the fog's ramp start, K3b W1b); 0x7e9466dbb09d7152: version 9

void testGolden() {
  const ViewFacts a = makeFacts(0), b = makeFacts(3);
  std::uint64_t h = 0;
  const float alphas[] = {0.0f, 0.125f, 0.25f, 0.5f, 0.875f, 1.0f};
  for (const float alpha : alphas) h = h * 1099511628211ull + hashViewFacts(interpolate(a, b, alpha));
  std::printf("view: golden %016llx\n", static_cast<unsigned long long>(h));
  CHECK(h == kInterpolationGolden);
}

}  // namespace

int main() {
  testEndsAreExact();
  testStraightBlends();
  testRotationBetween();
  testShorterArc();
  testQuaternionRoundTrip();
  testBlendAgainstSpherical();
  testCuts();
  testSpinDoesNotAlias();
  testEqualRotationKept();
  testCapacity();
  testHashSeesEveryField();
  testScenery();
  testBeacon();
  testFrames();
  testGolden();
  if (g_failures == 0) std::printf("view tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
