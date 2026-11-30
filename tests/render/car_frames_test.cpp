// A car's frames in the world (src/render/frontend/detail/car_frames.h, docs/behaviour/view.md 1) and the vector the draw puts a wheel at (sim::wheelDrawAnchor). The
// lockstep against the original's draw record (tests/v4/wheel_lockstep.cpp) is what fixes the signs and the units; these checks keep them from drifting without the disc.
#include <cmath>
#include <cstdio>

#include "check.h"
#include "core/rotation.h"
#include "render/frontend/detail/car_frames.h"
#include "render/frontend/detail/wheel_facing.h"
#include "sim/car_draw_frame.h"

using namespace kamata;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1.0e-4f; }

bool at(const core::Vec4& p, float x, float y, float z) { return near(p.x, x) && near(p.y, y) && near(p.z, z); }

view::CarFacts carAt(float x, float y, float z) {
  view::CarFacts car{};
  car.pose = core::identity();
  car.pose.row[3] = {x, y, z, 1.0f};
  for (auto& wheel : car.wheels) wheel.anchor = {12.0f, 5.0f, 21.0f, 1.0f};
  return car;
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runCarFramesUnit() {
  // The draw's vector: the build's x and z (the mount times the ride scale), the height the suspension left in the wheel's word, w one.
  sim::BuiltWheel built{};
  built.rideVector = {12.5f, 4.8f, -21.0f, 1.0f};
  const core::Vec4 vector = sim::wheelDrawAnchor(built, 4.25f);
  CHECK(vector.x == 12.5f && vector.y == 4.25f && vector.z == -21.0f && vector.w == 1.0f);

  // The centre of a wheel is at its anchor in the car's frame, carried by the pose; the fixed piece sits at the same place.
  view::CarFacts car = carAt(100.0f, 0.0f, 200.0f);
  const core::Vec4 centre = {0.0f, 0.0f, 0.0f, 1.0f};
  CHECK(at(core::transform(render::detail::frameWorld(car, render::CarFrame::SpinningWheel, 0), centre), 112.0f, 5.0f, 221.0f));
  CHECK(at(core::transform(render::detail::frameWorld(car, render::CarFrame::FixedWheel, 0), centre), 112.0f, 5.0f, 221.0f));
  CHECK(at(core::transform(render::detail::frameWorld(car, render::CarFrame::Car, 0), centre), 100.0f, 0.0f, 200.0f));

  // A positive spin rolls the car forward: the wheel's top (negative y: the world has y down) moves to +z. The fixed piece does not spin.
  car.wheels[1].spin = 1.57079633f;
  const core::Vec4 top = {0.0f, -5.0f, 0.0f, 1.0f};
  CHECK(at(core::transform(render::detail::frameWorld(car, render::CarFrame::SpinningWheel, 1), top), 112.0f, 5.0f, 226.0f));
  CHECK(at(core::transform(render::detail::frameWorld(car, render::CarFrame::FixedWheel, 1), top), 112.0f, 0.0f, 221.0f));

  // The steering turns about the car's up axis and moves neither the centre nor, for a rear wheel's zero steer, anything.
  car.wheels[0].yaw = 0.3f;
  CHECK(at(core::transform(render::detail::frameWorld(car, render::CarFrame::SpinningWheel, 0), centre), 112.0f, 5.0f, 221.0f));
  const core::Vec4 forward = {0.0f, 0.0f, 1.0f, 1.0f};
  const core::Vec4 turned = core::transform(render::detail::frameWorld(car, render::CarFrame::FixedWheel, 0), forward);
  CHECK(near(turned.y, 5.0f) && !near(turned.x, 112.0f) && near(std::hypot(turned.x - 112.0f, turned.z - 221.0f), 1.0f));

  // A rigged car (the cinematic's: `rig.present`) takes its frames from the facts, whatever the pose, the anchors and the spin say: frame 0 the car's, 1 to 4 the spinning wheels, 5 to 8 the fixed pieces.
  view::CarFacts rigged = carAt(100.0f, 0.0f, 200.0f);
  rigged.wheels[1].spin = 1.57079633f;
  rigged.rig.present = true;
  for (std::size_t frame = 0; frame < rigged.rig.frames.size(); ++frame) {
    rigged.rig.frames[frame] = core::identity();
    rigged.rig.frames[frame].row[3] = {static_cast<float>(frame), 0.0f, 0.0f, 1.0f};
  }
  CHECK(at(core::transform(render::detail::frameWorld(rigged, render::CarFrame::Car, 0), centre), 0.0f, 0.0f, 0.0f));
  CHECK(at(core::transform(render::detail::frameWorld(rigged, render::CarFrame::SpinningWheel, 2), centre), 3.0f, 0.0f, 0.0f));
  CHECK(at(core::transform(render::detail::frameWorld(rigged, render::CarFrame::FixedWheel, 3), centre), 8.0f, 0.0f, 0.0f));
  rigged.rig.present = false;   // without the rig the same car is carried by its pose again
  CHECK(at(core::transform(render::detail::frameWorld(rigged, render::CarFrame::Car, 0), centre), 100.0f, 0.0f, 200.0f));

  // An extra piece (docs/behaviour/car-draw-passes.md 10) sits at its hinge in the car's frame, carried by the car's matrix (the rig's first frame for a rigged car): at rest its own origin is the hinge.
  std::array<render::SceneCarHinge, render::kCarHinges> hinges{};
  hinges[0] = {true, render::CarHingeTurn::Lamp, {0.0f, -4.0f, 50.0f}, false, 0.0f};
  hinges[1] = {true, render::CarHingeTurn::Steering, {2.0f, -9.0f, 18.0f}, true, 1.57079633f};
  view::CarFacts lamps = carAt(100.0f, 0.0f, 200.0f);
  CHECK(at(core::transform(render::detail::extraPieceWorld(lamps.pose, hinges[0], lamps.extra), centre), 100.0f, -4.0f, 250.0f));
  // A lamp turns about x at the hinge (`0x2CA680`: a quarter turn takes the piece's +y to +z), and the hinge stays where it is.
  const core::Vec4 below{0.0f, 1.0f, 0.0f, 1.0f};
  lamps.extra.lampTurn = 1.57079633f;
  CHECK(at(core::transform(render::detail::extraPieceWorld(lamps.pose, hinges[0], lamps.extra), centre), 100.0f, -4.0f, 250.0f));
  CHECK(at(core::transform(render::detail::extraPieceWorld(lamps.pose, hinges[0], lamps.extra), below), 100.0f, -4.0f, 251.0f));
  // A steering piece turns about y by minus the steering and is then tilted about x by its fixed turn: with no steering, the tilt alone (+y to +z); with a quarter turn of steering the piece's +x goes to +z first
  // (minus the angle about y) and the tilt then takes that to -y.
  const core::Vec4 right{1.0f, 0.0f, 0.0f, 1.0f};
  CHECK(at(core::transform(render::detail::extraPieceWorld(lamps.pose, hinges[1], lamps.extra), below), 102.0f, -9.0f, 219.0f));
  lamps.extra.steering = 1.57079633f;
  CHECK(at(core::transform(render::detail::extraPieceWorld(lamps.pose, hinges[1], lamps.extra), right), 102.0f, -10.0f, 218.0f));
  // A rigged car's piece hangs from the rig's first frame, not from the pose.
  rigged.rig.present = true;
  CHECK(at(core::transform(render::detail::extraPieceWorld(render::detail::frameWorld(rigged, render::CarFrame::Car, 0), hinges[0], rigged.extra), centre), 0.0f, -4.0f, 50.0f));

  // Which side of a wheel the camera sees (wheel_facing.h): two mirror-image tables of three points across the axle (seen along the axle they project to the same triangle) and the
  // wheels of the two sides the opposite rule, so the wheels 0 and 2 answer alike and the wheels 1 and 3 the other way, and turning the wheels half way round flips all four. The
  // camera looks down +z, the wheels' axle (their x) along the line of sight.
  render::SceneWheelFacing facing;
  facing.points[0] = {{{-1.6f, -4.8f, 0.0f}, {-1.6f, 2.4f, -4.1568f}, {-1.6f, 2.4f, 4.1568f}}};
  facing.points[1] = {{{1.6f, -4.8f, 0.0f}, {1.6f, 2.4f, -4.1568f}, {1.6f, 2.4f, 4.1568f}}};
  core::Mat4 projection = core::identity();  // clip = (x, y, z, z + 10): w grows with depth
  projection.row[2].w = 1.0f;
  projection.row[3].w = 10.0f;
  const core::Mat4 faceOn = core::rotationY(1.5707964f), awayFrom = core::rotationY(-1.5707964f);
  const auto shows = [&](unsigned wheel, const core::Mat4& wheelWorld) { return render::detail::showsHubFace(facing, wheel, wheelWorld, projection); };
  const bool a = shows(0, faceOn);
  CHECK(!a);  // pinned: the sign of the game's screen y (kScreenYDown) decides it, and flipping the constant flips this answer
  CHECK(shows(2, faceOn) == a && shows(1, faceOn) == !a && shows(3, faceOn) == !a);
  CHECK(shows(0, awayFrom) == !a && shows(2, awayFrom) == !a && shows(1, awayFrom) == a && shows(3, awayFrom) == a);
  // The test turned round (the reflection of a list car, `0x22748C`): the other part for every wheel.
  for (unsigned wheel = 0; wheel < 4; ++wheel) {
    CHECK(render::detail::showsHubFace(facing, wheel, faceOn, projection, true) == !shows(wheel, faceOn));
    CHECK(render::detail::showsHubFace(facing, wheel, awayFrom, projection, true) == !shows(wheel, awayFrom));
  }

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("car_frames_unit: ok\n");
  return 0;
}
