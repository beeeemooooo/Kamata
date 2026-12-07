// The race camera's stage (src/sim/camera_*, docs/behaviour/view.md 9) on hand-worked values: the eye and angles of the view from the car, the buttons, the look-back
// pose and its words, the refusals, the intro's tick and the first pose's cut, the world-to-view matrix against the eye, the listener, the hash, and the mapping from
// the simulation's records (`cameraInputOf`). The bit-exact checks against the generated functions and the oracle are camera_v0 and camera_lockstep (they need
// Fukami, the oracle and the disc).
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "check.h"
#include "core/race_mode.h"
#include "sim/camera_hash.h"
#include "sim/camera_step.h"
#include "sim/cars_by_ref.h"

using namespace kamata;

int g_failures = 0;

namespace {

bool near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance * (1.0f + std::fabs(b)); }

sim::CameraConstants constants() {
  sim::CameraConstants c;
  c.focal = 530.0f;
  c.driverDrop = 0.35f;
  c.lookBackDrop = 0.35f;
  c.lookBackWrap = {core::kPi, core::kTwoPi, -core::kPi, core::kTwoPi};
  c.projectionYScale = 0.46f;
  c.farDistance = 65535.0f;
  return c;
}

// A race in its first second: the car's body position is its position in world units times 16, the footprint's front corner is at z = +2.224 and the rear one at -2.271
// (the stock cars', observed).
sim::CameraInput race() {
  sim::CameraInput in;
  in.gameMode = 1;
  in.playerCount = 1;
  in.positionScale = 16.0f;
  in.car.carPosition = {10.0f, 1.0f, 2.0f, 1.0f};
  in.car.bodyPosition = core::scale(in.car.carPosition, 16.0f);
  in.car.footprintFront = 2.224f;
  in.car.footprintRear = -2.271f;
  in.car.node = 77;
  in.car.velocity = {0.1f, 0.0f, 0.3f, 0.0f};
  return in;
}

// The stage over the view's state `modes` and the chase camera's ground (none: a stage given no course), and the rule of the view button.
void stage(sim::CameraState& camera, const sim::CameraInput& in, const sim::CameraConstants& k, sim::RaceCameraModeState& modes, const sim::RaceCameraGround& ground = {}, sim::ViewButtonRule rule = sim::ViewButtonRule::GameToggle) {
  sim::stepCameraStage(camera, in, k, {.state = modes, .ground = ground, .untraced = {}}, rule);
}

// The same over a throwaway state and no course: what the tests of modes 0 and 3 and of the buttons need.
void stage(sim::CameraState& camera, const sim::CameraInput& in, const sim::CameraConstants& k) {
  sim::RaceCameraModeState modes;
  stage(camera, in, k, modes);
}

template <class F>
bool throwsFault(F&& f) {
  try {
    f();
  } catch (const sim::SimFault&) {
    return true;
  }
  return false;
}

void testDriverViewIsAtTheCar() {
  sim::CameraState camera;
  stage(camera, race(), constants());
  // Angles all zero: the eye is the body position moved along z by (front z - 1) world units (a world unit and a quarter), raised by the drop, looking along the car.
  CHECK(near(camera.eye.x, 160.0f) && near(camera.eye.y, 16.0f - 0.35f * 16.0f) && near(camera.eye.z, 32.0f + 1.224f * 16.0f) && near(camera.eye.w, 17.0f));
  CHECK(camera.angles.x == 0.0f && camera.angles.y == 0.0f && camera.angles.z == 0.0f);
  CHECK(camera.focal == 530.0f && camera.nearDistance == 1.0f && camera.farDistance == 65535.0f);
  CHECK(!camera.lookBackPose && !camera.viewChanged && camera.mode == sim::kDriverCamera);
  // Turned about y: the eye swings round the car at the same distance and the camera's angles are the car's negated.
  sim::CameraInput turned = race();
  turned.car.angles = {0.0f, 0.5f, 0.0f, 1.0f};
  stage(camera, turned, constants());
  CHECK(camera.angles.y == -0.5f && camera.angles.w == -1.0f);
  const float dx = camera.eye.x - 160.0f, dz = camera.eye.z - 32.0f;
  CHECK(near(std::sqrt(dx * dx + dz * dz), 1.224f * 16.0f, 2e-3f));
  CHECK(std::fabs(dx) > 1.0f);
}

void testWorldToViewPutsTheEyeAtTheOrigin() {
  sim::CameraState camera;
  sim::CameraInput in = race();
  in.car.angles = {0.1f, 0.6f, -0.05f, 1.0f};
  stage(camera, in, constants());
  const core::Vec4 at = core::transform(camera.worldToView, {camera.eye.x, camera.eye.y, camera.eye.z, 1.0f});
  CHECK(near(at.x, 0.0f, 1e-2f) && near(at.y, 0.0f, 1e-2f) && near(at.z, 0.0f, 1e-2f) && near(at.w, 1.0f));
  // The car's position is a world unit and a quarter from the eye (and 0.35 below it in height): a point the camera sees at that distance.
  const core::Vec4 car = core::transform(camera.worldToView, {in.car.bodyPosition.x, in.car.bodyPosition.y, in.car.bodyPosition.z, 1.0f});
  const float expected = std::sqrt(1.224f * 16.0f * 1.224f * 16.0f + 5.6f * 5.6f);
  CHECK(near(std::sqrt(car.x * car.x + car.y * car.y + car.z * car.z), expected, 6e-2f));
}

void testButtons() {
  sim::CameraInput in = race();
  in.pad.changeView = true;
  sim::CameraState camera;
  CHECK(throwsFault([&] { stage(camera, in, constants()); }));   // the toggle reaches the chase camera, which needs a course the stage was not given: refused
  CHECK(camera.mode == sim::kDriverCamera && camera.cut == 0 && !camera.posed);  // a refusal leaves the camera as it was
  // The look-back button: held for three ticks is one cut (and the first pose's), released is one more.
  sim::CameraState c2;
  in.pad = {};
  in.pad.lookBack = true;
  stage(c2, in, constants());
  CHECK(c2.lookingBack && c2.lookBackPose && c2.cut == 2);   // the button and the first pose
  const float focalBefore = c2.focal;
  stage(c2, in, constants());
  stage(c2, in, constants());
  CHECK(c2.cut == 2 && c2.lookBackPose && c2.focal == focalBefore);
  in.pad.lookBack = false;
  stage(c2, in, constants());
  CHECK(!c2.lookingBack && !c2.lookBackPose && c2.cut == 3 && c2.focal == 530.0f);
  // The view button is ignored before the race starts (the mode word) and by a race with no player.
  sim::CameraState c3;
  in.pad.changeView = true;
  in.gameMode = 0;
  stage(c3, in, constants());
  CHECK(c3.mode == sim::kDriverCamera && c3.cut == 0);
  in.gameMode = 1;
  in.playerCount = 0;
  in.pad = {};
  in.pad.changeView = true;
  stage(c3, in, constants());
  CHECK(c3.mode == sim::kDriverCamera && !c3.viewChanged);
}

void testLookBackLooksTheOtherWay() {
  sim::CameraState camera;
  sim::CameraInput in = race();
  in.pad.lookBack = true;
  stage(camera, in, constants());
  // Zero angles: the eye is one world unit short of the rear corner's z, and looks back: half a turn about y (the angles are negated at the end).
  CHECK(near(camera.eye.z, 32.0f - 1.271f * 16.0f));
  CHECK(near(camera.angles.y, -core::kPi, 1e-5f) && camera.angles.x == 0.0f && camera.angles.z == 0.0f);
  // A heading past a half turn is wrapped back before it is negated; the pitch and the roll end as the car's.
  in.car.angles = {0.1f, 1.0f, -0.2f, 1.0f};
  stage(camera, in, constants());
  CHECK(near(camera.angles.y, -(1.0f + core::kPi - core::kTwoPi), 1e-4f) && near(camera.angles.x, 0.1f) && near(camera.angles.z, -0.2f));
}

void testRefusals() {
  sim::CameraState camera;
  sim::CameraInput twoPlayers = race();
  twoPlayers.raceMode = kamata::core::RaceMode::TwoPlayers;
  twoPlayers.playerCount = 2;
  sim::CameraConstants split = constants();
  split.twoPlayerFocal = 397.5f;
  stage(camera, twoPlayers, split);   // the two-player race runs the camera, with its own focal length (K6 M2); the second view too
  CHECK(camera.posed && camera.focal == 397.5f);
  twoPlayers.view = 1;
  sim::CameraState second;
  stage(second, twoPlayers, split);
  CHECK(second.posed && second.focal == 397.5f);
  twoPlayers.pad.changeView = true;   // the button changes nothing in the two-player race
  const std::uint32_t cuts = second.cut;
  stage(second, twoPlayers, split);
  CHECK(second.mode == 0 && second.cut == cuts);
  sim::CameraInput secondOfOne = race();
  secondOfOne.view = 1;   // a second view of a one-player race is the mirror view: not ported
  CHECK(throwsFault([&] { stage(camera, secondOfOne, constants()); }));
  sim::CameraInput twoOfOne = race();
  twoOfOne.playerCount = 2;   // two players outside race mode 6
  CHECK(throwsFault([&] { stage(camera, twoOfOne, constants()); }));
  sim::CameraInput demo = race();
  demo.silent = true;
  CHECK(throwsFault([&] { stage(camera, demo, constants()); }));
  sim::CameraState other;
  other.mode = 4;   // the follow camera: nothing in a race selects it, and it is not ported
  CHECK(throwsFault([&] { stage(other, race(), constants()); }));
  CHECK(other.mode == 4 && !other.posed);
  other.mode = 5;   // the original does nothing for a mode above 4 and leaves the view-changed word: refused here
  CHECK(throwsFault([&] { stage(other, race(), constants()); }));
  other.mode = -1;
  CHECK(throwsFault([&] { stage(other, race(), constants()); }));
}

// The game's data words of the modes 1 to 3 (the executable's: tests/v4/camera_v0.cpp has the same list), through the one mapping.
sim::CameraConstants modeConstants() {
  static constexpr std::uint32_t stock[sim::kRaceCameraBlockWords] = {
      0x44048000, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x3e29fbe7, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb,
      0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x402ccccd, 0x3e99999a, 0xbf99999a, 0x3fb33333, 0xbf99999a, 0x44048000,
      0x3fc90fdb, 0xbfc90fdb, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x40490fdb, 0x40c90fdb, 0xc0490fdb, 0x40c90fdb, 0x44048000, 0x3f99999a, 0x40490fdb, 0x40c90fdb,
      0xc0490fdb, 0x40c90fdb, 0x3eb33333, 0x44048000};
  sim::CameraConstants c = constants();
  sim::readRaceCameraBlock(c.modes, [](std::size_t index) { return std::bit_cast<float>(stock[index]); });
  c.modes.aboveHeightAtLoad = 320.0f;
  return c;
}

// A ring of twelve nodes of radius 1000 with the road 30 wide, for the chase camera's ground test: the lane points run from the outside to the inside (the orientation the segment search finds a strip in), all marked.
struct Ring {
  sim::Course course;
  std::vector<float> atan;
  core::Vec4 spot;   // the middle of node 3's segment, in world units
};

Ring makeRing() {
  Ring ring;
  const int nodes = 12;
  for (int i = 0; i < nodes; ++i) {
    const double angle = 6.283185307179586 * i / nodes;
    const float out[2] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
    sim::CourseNode node{};
    node.point = {1000.0f * out[0], 0.0f, 1000.0f * out[1], 1.0f};
    for (std::size_t lane = 0; lane < sim::kLanePoints; ++lane) {
      const float across = -30.0f * (-1.0f + 0.4f * static_cast<float>(lane));
      node.lanePoints[lane].offset = {static_cast<std::int32_t>(std::lround(out[0] * across / 0.01f)), 0, static_cast<std::int32_t>(std::lround(out[1] * across / 0.01f))};
      node.lanePoints[lane].flags = static_cast<std::int16_t>(0x8000);
    }
    ring.course.nodes.push_back(node);
  }
  ring.atan.resize(16384);
  for (std::size_t i = 0; i < ring.atan.size(); ++i) ring.atan[i] = static_cast<float>(std::atan(static_cast<double>(i) / 16383.0));
  const core::Vec4 a = ring.course.nodes[3].point, b = ring.course.nodes[4].point;
  ring.spot = {(a.x + b.x) / 2, 0.0f, (a.z + b.z) / 2, 1.0f};
  return ring;
}

sim::CameraInput chaseRace(const Ring& ring) {
  sim::CameraInput in = race();
  in.car.carPosition = ring.spot;
  in.car.bodyPosition = core::scale(ring.spot, 16.0f);
  in.car.node = 3;
  in.car.lateral = -1.0f;
  return in;
}

sim::RaceCameraGround ringGround(const Ring& ring) { return {.course = &ring.course, .search = {0.01f, 0.0001f}, .quadScale = 0.01f, .atanTable = &ring.atan}; }

// The view button's press takes the camera to mode 1: the filter starts at the car's angles, the camera's angles are the filter negated, the focal length is the mode's, the eye is behind and above the car.
void testChaseCameraStartsAndFollows() {
  const Ring ring = makeRing();
  const sim::CameraConstants k = modeConstants();
  sim::RaceCameraModeState modes = sim::makeRaceCameraModeState(k.modes);
  sim::CameraState camera;
  sim::CameraInput in = chaseRace(ring);
  const sim::RaceCameraGround ground = ringGround(ring);
  in.car.angles = {0.0f, 0.5f, 0.2f, 1.0f};
  in.pad.changeView = true;
  stage(camera, in, k, modes, ground);
  CHECK(camera.mode == sim::kChaseCamera && !camera.viewChanged && camera.focal == 530.0f && !camera.lookBackPose);
  CHECK(modes.chase.x == 0.0f && modes.chase.y == 0.5f && modes.chase.z == 0.0f);   // started at the car's angles about x and y (the third word is zero)
  CHECK(camera.angles.x == 0.0f && camera.angles.y == -0.5f && camera.angles.z == 0.0f);
  CHECK(near(camera.eye.y, 16.0f * ring.spot.y - 1.2f * 16.0f, 1e-4f));            // above the car (the game's y runs down; no pitch here, and the depth pulls only the z offset)
  // A turn of the car: the filter follows by 0.166 of the difference in y.
  in.pad = {};
  in.car.angles = {0.0f, 0.9f, 0.2f, 1.0f};
  stage(camera, in, k, modes, ground);
  CHECK(near(modes.chase.y, 0.5f + 0.4f * 0.166f, 1e-5f) && modes.chase.x == 0.0f);
  CHECK(camera.angles.y == -modes.chase.y);
  // The pause freezes it: the filter and the camera's angles stand still.
  const sim::ChaseFilter held = modes.chase;
  const core::Vec4 angles = camera.angles;
  in.padsHeld = 1;
  in.pausedTicks = 2;
  in.car.angles = {0.0f, 2.0f, 0.2f, 1.0f};
  stage(camera, in, k, modes, ground);
  CHECK(modes.chase.y == held.y && modes.chase.x == held.x && camera.angles.y == angles.y && camera.angles.x == angles.x);
  in.pausedTicks = 0;   // paused, but not yet a tick of it: the filter moves
  stage(camera, in, k, modes, ground);
  CHECK(modes.chase.y != held.y);
  // The look back takes the look-back pose (and the mode's focal length, set before the test).
  in.padsHeld = 0;
  in.pad.lookBack = true;
  stage(camera, in, k, modes, ground);
  CHECK(camera.lookBackPose && camera.focal == 530.0f && camera.mode == sim::kChaseCamera);
}

void testChaseCameraRefusals() {
  const Ring ring = makeRing();
  const sim::CameraConstants k = modeConstants();
  sim::RaceCameraModeState modes = sim::makeRaceCameraModeState(k.modes);
  sim::CameraState camera;
  camera.mode = sim::kChaseCamera;
  sim::CameraInput in = chaseRace(ring);
  const sim::RaceCameraModeState before = modes;
  CHECK(throwsFault([&] { stage(camera, in, k, modes, {}); }));   // a stage given no course
  CHECK(modes.chase.x == before.chase.x && !camera.posed && camera.focal == 0.0f);
  in = chaseRace(ring);
  in.car.angles = {0.0f, 1.0f, 0.0f, 1.0f};
  const sim::Course empty;   // a course without nodes (the original breaks on the division)
  sim::RaceCameraGround ground = ringGround(ring);
  ground.course = &empty;
  CHECK(throwsFault([&] { stage(camera, in, k, modes, ground); }));
  CHECK(modes.chase.x == before.chase.x && modes.chase.y == before.chase.y && modes.chase.fourthLane == before.chase.fourthLane);   // a refusal leaves the state as it was
  ground = ringGround(ring);
  ground.atanTable = nullptr;
  CHECK(throwsFault([&] { stage(camera, in, k, modes, ground); }));   // no arctangent table
  CHECK(modes.chase.y == before.chase.y && !camera.posed);
}

void testTheCameraAboveTheCar() {
  const sim::CameraConstants k = modeConstants();
  sim::RaceCameraModeState modes = sim::makeRaceCameraModeState(k.modes);
  CHECK(modes.aboveHeight == 320.0f);
  sim::CameraState camera;
  camera.mode = sim::kAboveCamera;
  camera.angles = {1.0f, 2.0f, 3.0f, 4.0f};
  sim::CameraInput in = race();
  in.car.angles = {0.3f, 0.5f, 0.1f, 1.0f};
  stage(camera, in, k, modes);
  CHECK(camera.focal == 530.0f && camera.angles.x == -core::kHalfPi && camera.angles.y == -0.5f && camera.angles.z == 0.0f && camera.angles.w == 4.0f);   // the w lane stays
  CHECK(camera.eye.x == in.car.bodyPosition.x && camera.eye.y == in.car.bodyPosition.y - 320.0f && camera.eye.w == in.car.bodyPosition.w);
  in.pad.held = 4;   // button 4 lowers the height word by 1.0 AFTER it is used; button 1 raises it by 1.0
  stage(camera, in, k, modes);
  CHECK(camera.eye.y == in.car.bodyPosition.y - 320.0f && modes.aboveHeight == 319.0f);
  in.pad.held = 1;
  stage(camera, in, k, modes);
  CHECK(camera.eye.y == in.car.bodyPosition.y - 319.0f && modes.aboveHeight == 320.0f);
  in.pad.held = 5;   // both: the second works on the first's result
  stage(camera, in, k, modes);
  CHECK(modes.aboveHeight == 320.0f);
}

void testTheMirrorView() {
  const sim::CameraConstants k = modeConstants();
  sim::CameraState camera;
  camera.mode = sim::kMirrorCamera;
  sim::CameraInput in = race();
  stage(camera, in, k);   // keeps no state
  // Zero angles: the eye is a distance of 1.2 position scales along the car's z, raised by 0.35 scales (the game's y runs down); the heading is a half turn, negated at the end.
  CHECK(camera.focal == 530.0f && near(camera.eye.x, 160.0f) && near(camera.eye.z, 32.0f + 1.2f * 16.0f) && near(camera.eye.y, 16.0f - 0.35f * 16.0f));
  CHECK(camera.angles.x == 0.0f && near(camera.angles.y, -core::kPi, 1e-6f) && camera.angles.z == 0.0f && camera.angles.w == 0.0f);
  // The mode ignores the look-back button.
  in.pad.lookBack = true;
  stage(camera, in, k);
  CHECK(!camera.lookBackPose && near(camera.eye.z, 32.0f + 1.2f * 16.0f));
}

// The debug cycle (ours): without the flag a press toggles 0 <-> 1; with it four presses go 1, 2, 3, 0, each a cut that reaches the stage with `viewChanged` (the chase filter starts from the car's angles on entry to mode 1).
void testTheDebugCycleOfTheViewButton() {
  const Ring ring = makeRing();
  const sim::CameraConstants k = modeConstants();
  const auto press = [&](sim::CameraState& camera, sim::RaceCameraModeState& modes, sim::CameraInput in, bool cycle, bool lookBack = false) {
    in.pad = {};
    in.pad.changeView = true;
    in.pad.lookBack = lookBack;
    stage(camera, in, k, modes, ringGround(ring), cycle ? sim::ViewButtonRule::CycleEveryPorted : sim::ViewButtonRule::GameToggle);
  };
  sim::CameraInput in = chaseRace(ring);
  in.car.angles = {0.0f, 0.5f, 0.2f, 1.0f};
  {  // without the flag: the game's toggle
    sim::RaceCameraModeState modes = sim::makeRaceCameraModeState(k.modes);
    sim::CameraState camera;
    press(camera, modes, in, false);
    CHECK(camera.mode == sim::kChaseCamera);
    press(camera, modes, in, false);
    CHECK(camera.mode == sim::kDriverCamera);
  }
  for (const bool lookBack : {false, true}) {  // with it: every ported mode, then back; a held look-back (modes 0 and 1 take its pose, 2 and 3 ignore the word) throws nowhere
    sim::RaceCameraModeState modes = sim::makeRaceCameraModeState(k.modes);
    sim::CameraState camera;
    const std::int32_t expected[] = {sim::kChaseCamera, sim::kAboveCamera, sim::kMirrorCamera, sim::kDriverCamera, sim::kChaseCamera};
    static_assert(sim::kCycledCameraModes == 4, "the cycle's four presses and the expectations below are for modes 0 to 3");
    for (const std::int32_t mode : expected) {
      const std::uint32_t cuts = camera.cut, lamps = camera.lampRefresh;
      sim::CameraInput car = in;
      car.car.angles = {0.0f, 0.5f + 0.1f * static_cast<float>(mode), 0.2f, 1.0f};
      press(camera, modes, car, true, lookBack);
      CHECK(camera.mode == mode && !camera.viewChanged);   // the stage clears the word at the end of its tick
      CHECK(camera.cut > cuts && camera.lampRefresh > lamps);
      CHECK(camera.lookBackPose == (lookBack && (mode == sim::kDriverCamera || mode == sim::kChaseCamera)));
      if (mode == sim::kChaseCamera) CHECK(modes.chase.y == car.car.angles.y);   // the filter started at the car's angles on the press that entered mode 1
    }
  }
  {  // the two-player race: inert, with the flag too
    sim::RaceCameraModeState modes = sim::makeRaceCameraModeState(k.modes);
    sim::CameraState camera;
    sim::CameraInput two = in;
    two.raceMode = core::RaceMode::TwoPlayers;
    two.playerCount = 2;
    press(camera, modes, two, true);
    press(camera, modes, two, true);
    CHECK(camera.mode == sim::kDriverCamera);
  }
  {  // before the race starts: inert too
    sim::RaceCameraModeState modes = sim::makeRaceCameraModeState(k.modes);
    sim::CameraState camera;
    sim::CameraInput intro = in;
    intro.gameMode = 0;
    press(camera, modes, intro, true);
    CHECK(camera.mode == sim::kDriverCamera);
  }
}

// The extra chase camera (ours): presses go chase, far chase (the mode word stays 1 and the filter goes on), the view from the car, chase. The far framing is the Chase Cam Fix patch's (the rear corner times the distance behind, at the game's height); the game's
// toggle and the debug cycle never set it.
void testTheExtraChaseCamera() {
  const Ring ring = makeRing();
  const sim::CameraConstants k = modeConstants();
  const sim::RaceCameraGround ground = ringGround(ring);
  sim::CameraInput in = chaseRace(ring);
  in.car.angles = {0.0f, 0.5f, 0.2f, 1.0f};
  const auto press = [&](sim::CameraState& camera, sim::RaceCameraModeState& modes, sim::CameraInput car, sim::ViewButtonRule rule) {
    car.pad = {};
    car.pad.changeView = true;
    stage(camera, car, k, modes, ground, rule);
  };
  sim::RaceCameraModeState modes = sim::makeRaceCameraModeState(k.modes);
  sim::CameraState camera;
  press(camera, modes, in, sim::ViewButtonRule::ExtraChaseCycle);
  CHECK(camera.mode == sim::kChaseCamera && !modes.extraChase);
  CHECK(near(camera.eye.y, 16.0f * ring.spot.y - 1.2f * 16.0f, 1e-4f));   // the game's framing first
  const auto behind = [&](const sim::CameraState& c) { return std::hypot(c.eye.x - in.car.bodyPosition.x, c.eye.z - in.car.bodyPosition.z); };   // across the ground: the heading does not change it
  const float gameBehind = behind(camera);
  sim::CameraInput turned = in;
  turned.car.angles = {0.0f, 0.9f, 0.2f, 1.0f};
  const std::uint32_t cuts = camera.cut;
  press(camera, modes, turned, sim::ViewButtonRule::ExtraChaseCycle);
  CHECK(camera.mode == sim::kChaseCamera && modes.extraChase && camera.cut > cuts);
  CHECK(near(modes.chase.y, 0.5f + 0.4f * 0.166f, 1e-5f));   // the filter stepped, it did not start again at the car's angles
  CHECK(near(camera.eye.y, 16.0f * ring.spot.y - 1.2f * 16.0f, 1e-3f));   // at the game's height
  CHECK(near(behind(camera), 2.271f * 2.7f / (2.271f + 2.7f) * gameBehind, 1e-2f * gameBehind));   // farther back: the corner times the distance instead of their sum
  press(camera, modes, turned, sim::ViewButtonRule::ExtraChaseCycle);
  CHECK(camera.mode == sim::kDriverCamera && !modes.extraChase);
  press(camera, modes, in, sim::ViewButtonRule::ExtraChaseCycle);
  CHECK(camera.mode == sim::kChaseCamera && !modes.extraChase);
  // The game's toggle and the debug cycle: never the far framing.
  for (const sim::ViewButtonRule rule : {sim::ViewButtonRule::GameToggle, sim::ViewButtonRule::CycleEveryPorted}) {
    sim::RaceCameraModeState plain = sim::makeRaceCameraModeState(k.modes);
    sim::CameraState other;
    press(other, plain, in, rule);
    press(other, plain, in, rule);
    CHECK(other.mode != sim::kChaseCamera && !plain.extraChase);
  }
}

void testTheIntroAndTheFirstPose() {
  sim::CameraState camera;
  sim::CameraInput intro = race();
  intro.gameMode = 0;
  stage(camera, intro, constants());   // the flyover's camera is `stepIntroCamera`'s: nothing of the race camera runs here, the camera stays as it was (unposed)
  CHECK(!camera.posed && camera.cut == 0 && camera.eye.x == 0.0f && camera.focal == 0.0f);
  stage(camera, race(), constants());  // the first tick of the race jumps from the intro's camera: one cut
  CHECK(camera.posed && camera.cut == 1);
  const core::Vec4 eye = camera.eye;
  stage(camera, race(), constants());
  CHECK(camera.cut == 1 && camera.eye.x == eye.x);
  // After the flyover's poses (the camera is posed, the pose the flyover's) the first pose of the race is a cut too, and clears the flag.
  sim::CameraState afterFlyover;
  afterFlyover.posed = true;
  afterFlyover.hasOwnNode = true;
  afterFlyover.ownNode = 7;
  stage(afterFlyover, race(), constants());
  CHECK(afterFlyover.posed && !afterFlyover.hasOwnNode && afterFlyover.cut == 1);
  stage(afterFlyover, race(), constants());
  CHECK(afterFlyover.cut == 1);
}

void testListener() {
  sim::CameraState camera;
  sim::CameraInput in = race();
  in.car.angles = {0.0f, 0.4f, 0.0f, 1.0f};
  stage(camera, in, constants());
  CHECK(camera.listener.position.x == 10.0f && camera.listener.velocity.z == 0.3f);
  CHECK(camera.listener.direction.y == -camera.angles.y && camera.listener.direction.y > 0.0f);
}

void testTheHashCoversEveryWord() {
  sim::CameraState a;
  stage(a, race(), constants());
  sim::CameraState b = a;
  CHECK(sim::hashCameraState(a) == sim::hashCameraState(b));
  b.listener.velocity.x += 1.0f;
  CHECK(sim::hashCameraState(a) != sim::hashCameraState(b));
  b = a;
  b.cut += 1;
  CHECK(sim::hashCameraState(a) != sim::hashCameraState(b));
  b = a;
  b.worldToView.row[3].w = 2.0f;
  CHECK(sim::hashCameraState(a) != sim::hashCameraState(b));
  b = a;
  b.lookingBack = true;
  CHECK(sim::hashCameraState(a) != sim::hashCameraState(b));
}

// The step the simulation calls: the car of view 0 is the pool car the hub's first ref names, its footprint is its body's in the data, the position scale is the game's
// constant, and a race whose first view has no car is refused.
void testTheMappingFromTheSimulationsRecords() {
  auto state = std::make_unique<sim::SimState>();
  auto data = std::make_unique<sim::SimData>();
  std::memset(static_cast<void*>(state.get()), 0, sizeof(sim::SimState));
  state->race.gameMode = 2;
  state->race.raceMode = 3;
  state->race.playerCount = 1;
  state->race.silence = 0;
  state->race.allCars[0] = sim::poolCarRef(4);
  sim::Car& car = state->cars[4];
  car.bodyPosition = {1.0f, 2.0f, 3.0f, 16.0f};
  car.carPosition = {4.0f, 5.0f, 6.0f, 1.0f};
  car.angles = {0.1f, 0.2f, 0.3f, 1.0f};
  car.velocity = {7.0f, 8.0f, 9.0f, 0.0f};
  car.node = 0x12345u;
  car.lateral = -2.5f;
  state->race.padsHeld = 1;
  state->race.pausedTicks = 7;
  data->constants.frameQuadScale = 0.25f;
  data->carBodies[4].footprint[0].z = 2.5f;
  data->carBodies[4].footprint[2].z = -2.75f;
  data->carBodies[3].footprint[0].z = 99.0f;   // another car's: must not be read
  data->constants.positionScale = 16.0f;
  sim::CameraPad pad;
  pad.lookBack = true;
  const sim::CameraInput in = sim::cameraInputOf(*state, *data, pad, 0);
  CHECK(in.gameMode == 2 && in.raceMode == kamata::core::RaceMode::FreeRun && in.playerCount == 1 && !in.silent && in.positionScale == 16.0f && in.pad.lookBack && !in.pad.changeView);
  CHECK(in.car.bodyPosition.z == 3.0f && in.car.carPosition.y == 5.0f && in.car.angles.z == 0.3f && in.car.velocity.x == 7.0f);
  CHECK(in.car.footprintFront == 2.5f && in.car.footprintRear == -2.75f);
  // What the chase camera reads: the whole node word, the lateral position, the pause words and the course (the data's, by pointer).
  CHECK(in.car.node == 0x12345u && in.car.lateral == -2.5f && in.padsHeld == 1 && in.pausedTicks == 7);
  const sim::RaceCameraGround ground = sim::raceCameraGroundOf(*data);
  CHECK(ground.course == &data->course && ground.atanTable == &data->atanTable && ground.quadScale == 0.25f);
  // The sparks' spot (D446): player 0's flag and the followed car's node, and nothing else of the second records.
  state->playerSeconds[1].listenerNode = 9;
  sim::storeListenerSpot(*state);
  CHECK(state->playerSeconds[0].listenerSet == 1 && state->playerSeconds[0].listenerNode == 0x2345u);
  CHECK(state->playerSeconds[1].listenerSet == 0 && state->playerSeconds[1].listenerNode == 9);
  sim::CameraState camera;
  sim::RaceCameraModeState modes;
  sim::stepCamera(camera, constants(), *state, *data, pad, 0, modes, sim::ViewButtonRule::GameToggle);
  CHECK(camera.posed && camera.lookBackPose && camera.listener.position.x == 4.0f);
  state->race.silence = 1;
  CHECK(sim::cameraInputOf(*state, *data, pad, 0).silent);
  state->race.allCars[0] = 0;
  CHECK(throwsFault([&] { sim::cameraInputOf(*state, *data, pad, 0); }));
  CHECK(throwsFault([&] { sim::storeListenerSpot(*state); }));
  state->race.allCars[0] = sim::poolCarRef(sim::kMaxRaceCars);   // one past the pool
  CHECK(throwsFault([&] { sim::cameraInputOf(*state, *data, pad, 0); }));
}

}  // namespace

int main() {
  testDriverViewIsAtTheCar();
  testWorldToViewPutsTheEyeAtTheOrigin();
  testButtons();
  testLookBackLooksTheOtherWay();
  testRefusals();
  testChaseCameraStartsAndFollows();
  testChaseCameraRefusals();
  testTheCameraAboveTheCar();
  testTheMirrorView();
  testTheDebugCycleOfTheViewButton();
  testTheExtraChaseCamera();
  testTheIntroAndTheFirstPose();
  testListener();
  testTheHashCoversEveryWord();
  testTheMappingFromTheSimulationsRecords();
  if (g_failures == 0) std::printf("camera tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
