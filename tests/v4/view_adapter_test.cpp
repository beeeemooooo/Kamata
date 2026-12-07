// The adapter from the simulation's records to ViewFacts (src/host/view_adapter): the facts equal the state, the wheel's step is the wrapped difference
// (and does not run backwards over the wrap), a car placed far away is a cut and a car driven is not, and two adapters over the same states give the same facts.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "check.h"
#include "core/atan.h"
#include "sim/hud_driver.h"
#include "sim/cars_by_ref.h"
#include "host/view_adapter.h"
#include "sim/car_draw_frames.h"
#include "sim/camera_stage.h"
#include "sim/car_build.h"
#include "sim/car_draw_frame.h"
#include "sim/particle_pool.h"
#include "view/interpolate.h"
#include "view/view_hash.h"

using namespace kamata;

int g_failures = 0;

namespace {

std::unique_ptr<sim::SimState> makeState(int cars) {
  auto state = std::make_unique<sim::SimState>();
  std::memset(state.get(), 0, sizeof(sim::SimState));
  state->race.carCount = cars;
  for (int i = 0; i < cars; ++i) {
    sim::Car& car = state->cars[static_cast<std::size_t>(i)];
    car.angles = {0.0f, 0.3f * static_cast<float>(i), 0.0f, 1.0f};
    car.carMatrix = core::identity();
    car.carMatrix.row[3] = {77.0f, 77.0f, 77.0f, 1.0f};   // the car's own matrix is not the draw record's: a sentinel the facts must not carry
    car.bodyPosition = {1600.0f * static_cast<float>(i), 8.0f, -48.0f, 1.0f};
    for (int w = 0; w < sim::kWheelCount; ++w) {
      sim::Wheel& wheel = car.wheels[static_cast<std::size_t>(w)];
      wheel.rideValue = -0.25f + 0.01f * static_cast<float>(w);
      wheel.anchor = {99.0f, 99.0f, 99.0f, 1.0f};   // the wheel's own anchor is not the draw's vector: a sentinel the facts must not carry
      wheel.spinAngle = 0.25f * static_cast<float>(w);
      wheel.steeringAngleWrapped = 0.1f;
    }
  }
  return state;
}

// The game's own projection scale (0.46) and a camera that has run once: the cars' cases do not look at it.
host::CameraScales scales() { return {0.46f}; }

// The data the adapter reads of the cars' models: models with the measures the draw's frame is built from (`sim::carDrawFrame`), the same for every car.
const sim::SimData& data() {
  static const std::unique_ptr<sim::SimData> d = [] {
    auto made = std::make_unique<sim::SimData>();
    for (std::size_t i = 0; i < made->carModels.size(); ++i) {   // a different model for each car, so the per-car indexing is proven
      const float s = 1.0f + static_cast<float>(i);
      sim::CarModel& model = made->carModels[i];
      model.anchors[0] = {-0.8f * s, -0.3f, 1.3f * s, 1.0f};
      model.anchors[1] = {0.8f * s, -0.3f, 1.3f * s, 1.0f};
      model.anchors[2] = {-0.8f * s, -0.3f, -1.3f * s, 1.0f};
      model.anchors[3] = {0.8f * s, -0.3f, -1.3f * s, 1.0f};
    }
    // What the wheels' aim reads: the game's words (the camber and pitch, the orientation limits) and a table of the arctangent (the lookup of 0x2118B8: atan(i / 16383)).
    made->constants.wheelAim = {-0.0872665f, {-0.0523599f, 0.0523599f}, {0.0349066f, -0.0349066f}};
    made->constants.orientation = {0.5f, 0.01f};
    made->atanTable.resize(16384);
    for (std::size_t i = 0; i < made->atanTable.size(); ++i) made->atanTable[i] = std::atan(static_cast<float>(i) / 16383.0f);
    return made;
  }();
  return *d;
}

// What the draw's frame is for the car `index` of `state`: the facts must be it, bit for bit.
sim::CarDrawFrame drawFrame(const sim::SimState& state, std::size_t index) {
  const sim::Car& car = state.cars[index];
  std::array<float, sim::kWheelCount> rides{};
  for (std::size_t w = 0; w < rides.size(); ++w) rides[w] = car.wheels[w].rideValue;
  return sim::carDrawFrame(car.angles, car.bodyPosition, sim::buildCarGeometry(data().carModels[index], sim::kGameCarBuildConstants, static_cast<std::int32_t>(index)), rides);
}
const sim::CameraState& camera() {
  static const sim::CameraState state = [] {
    sim::CameraState s;
    s.focal = 530.0f;
    s.worldToView = core::identity();
    s.posed = true;
    return s;
  }();
  return state;
}

// The view run after a tick that left this camera, this selection and this signal.
// The tests hold records on the heap: a ViewRun is some 74 KB and a ViewFacts some 85 KB, and under the sanitiser every temporary of a function has a stack slot of its own, so a function with a dozen
// of them overflows the default 1 MB stack.
std::unique_ptr<sim::ViewRun> viewOf(const sim::CameraState& camera, const sim::DrawSelection& selection = {}, const sim::StartSignal& signal = {}) {
  auto run = std::make_unique<sim::ViewRun>();
  run->camera = camera;
  run->selection = selection;
  run->signal = signal;
  return run;
}

// One tick's frame from `adapter`, on the heap (a failure keeps its message in `error`).
struct UpdatedFrame {
  std::unique_ptr<view::FrameFacts> frame = std::make_unique<view::FrameFacts>();
  core::Status status;
};

template <class Adapter>
UpdatedFrame updatedFrame(Adapter&& adapter, const sim::SimState& state, const sim::SimData& simData, const sim::ViewRun& run, const sim::Events& events) {
  UpdatedFrame out;
  auto afterViewSide = std::make_unique<sim::ViewRun>(run);   // the tick's view side (`stepView`) has made the cars' draw frames the adapter reads
  afterViewSide->carFrames = sim::carDrawFrames(state, simData, adapter.ticks++);
  out.status = adapter.update(state, *afterViewSide, events, *out.frame);
  return out;
}

// The same, as the first view's facts (what most of the tests read), on the heap.
template <class Adapter>
std::unique_ptr<core::Outcome<view::ViewFacts>> updated(Adapter&& adapter, const sim::SimState& state, const sim::SimData& simData, const sim::ViewRun& run, const sim::Events& events) {
  const UpdatedFrame made = updatedFrame(adapter, state, simData, run, events);
  auto out = std::make_unique<core::Outcome<view::ViewFacts>>();
  out->error = made.status.error;
  out->succeeded = made.status.ok();
  if (made.status.ok()) out->value = made.frame->views[0];
  return out;
}

std::array<host::CarAppearance, view::kMaxCars> appearances() {
  std::array<host::CarAppearance, view::kMaxCars> a{};
  for (std::size_t i = 0; i < a.size(); ++i) a[i] = {static_cast<std::uint8_t>(i)};
  return a;
}

// A race's inputs with every one named as "none" (the setup has no defaults), then `change` for the one a test is about.
template <class Change>
host::ViewAdapterSetup setupWith(view::CutGeneration cut, std::int32_t hudKind, Change change) {
  host::ViewAdapterSetup setup{.appearance = appearances(), .sceneCut = cut, .scales = scales(), .hudKind = hudKind, .playerCars = {}, .billboard = {}, .glow = {}, .scenery = {}, .classWord = 0, .choices = {}, .draw = nullptr};
  change(setup);
  return setup;
}
template <class Change>
host::ViewAdapterSetup setupWith(view::CutGeneration cut, Change change) {
  return setupWith(cut, 0, change);
}
host::ViewAdapterSetup setupOf(view::CutGeneration cut, std::int32_t hudKind = 0) {
  return setupWith(cut, hudKind, [](host::ViewAdapterSetup&) {});
}

// The adapter under test with the serial of the frames it is shown: every update is a tick of its own, and a frame is shown once.
struct TestAdapter : host::ViewAdapter {
  using host::ViewAdapter::ViewAdapter;
  std::uint64_t ticks = 0;
};

// The adapter's frame (K6 M2): one view, the first, with the whole picture, the listener, and a frame that fits its room.
void testFrameShape() {
  const auto state = makeState(2);
  TestAdapter adapter(setupOf(5, 0));
  const UpdatedFrame made = updatedFrame(adapter, *state, data(), *viewOf(camera()), sim::Events{});
  CHECK(made.status.ok());
  const view::FrameFacts& frame = *made.frame;
  CHECK(frame.viewCount == 1 && frame.views[0].index == 0 && frame.views[0].listener.follows);
  CHECK(frame.views[0].viewport.x == 0.0f && frame.views[0].viewport.y == 0.0f && frame.views[0].viewport.width == 1.0f && frame.views[0].viewport.height == 1.0f);
  CHECK(view::withinCapacity(frame) && view::sameScene(frame));
}

// A frame is shown once (D81): the second update over the same view run, whose draw frames carry the serial the first showed, is refused, and the same tick's frames made again under a new serial are shown.
void testRepeatFrameRefused() {
  const auto state = makeState(2);
  TestAdapter adapter(setupOf(5, 0));
  auto run = std::make_unique<sim::ViewRun>();
  run->camera = camera();
  run->carFrames = sim::carDrawFrames(*state, data(), adapter.ticks++);
  const auto out = std::make_unique<view::FrameFacts>();   // (on the heap: a FrameFacts is some 380 KB)
  CHECK(adapter.update(*state, *run, sim::Events{}, *out).ok());
  const core::Status again = adapter.update(*state, *run, sim::Events{}, *out);
  CHECK(!again.ok());
  CHECK(again.error.find("tick before") != std::string::npos);
  run->carFrames = sim::carDrawFrames(*state, data(), adapter.ticks++);
  CHECK(adapter.update(*state, *run, sim::Events{}, *out).ok());
}

// The two-player race's frame (K6 M2): two views, the first in the top half and the second in the bottom half, the listener on the first alone, the second view's own camera (focal 397.5: a vertical field of
// view over 56 lines) and its own light trails' bank; the scene is one (`sameScene`) and each view carries its own player's HUD record.
void testTwoViews() {
  auto state = makeState(2);
  state->race.raceMode = kamata::core::word(kamata::core::RaceMode::TwoPlayers);
  state->race.playerCount = 2;
  state->race.gameMode = 3;   // the second view is on from the countdown
  state->race.playerList[0] = sim::poolCarRef(0);
  state->race.playerList[1] = sim::poolCarRef(1);
  sim::CameraState first = camera(), second = camera();
  first.focal = second.focal = 397.5f;
  second.eye = {5.0f, 0.0f, 0.0f, 1.0f};
  auto run = viewOf(first);
  run->second.camera = second;
  run->second.camera.eye.x = 8.0f;
  TestAdapter adapter(setupWith(5, 0, [](host::ViewAdapterSetup& s) { s.playerCars = {{{2, 1}, {7, 0}}}; }));
  sim::Events events;
  events.hud.push_back(sim::hud_call::Place{0, 3});
  events.hud.push_back(sim::hud_call::Place{1, 1});
  const UpdatedFrame made = updatedFrame(adapter, *state, data(), *run, events);
  CHECK(made.status.ok());
  const view::FrameFacts& frame = *made.frame;
  CHECK(frame.viewCount == 2 && view::withinCapacity(frame) && view::sameScene(frame));
  CHECK(frame.views[0].index == 0 && frame.views[1].index == 1 && frame.views[0].listener.follows && !frame.views[1].listener.follows);
  CHECK(frame.views[0].viewport.y == 0.0f && frame.views[0].viewport.height == 0.5f && frame.views[1].viewport.y == 0.5f && frame.views[1].viewport.height == 0.5f);
  CHECK(frame.views[1].camera.pose.row[3].x == 8.0f && frame.views[0].camera.pose.row[3].x != 8.0f);   // each view's own camera
  const float yScale = scales().projectionYScale;
  CHECK(frame.views[0].camera.verticalFieldOfView == 2.0f * core::arctangent(56.0f / (yScale * 397.5f)) && frame.views[1].camera.verticalFieldOfView == frame.views[0].camera.verticalFieldOfView);
  CHECK(frame.views[0].hud.place == 3 && frame.views[1].hud.place == 1);   // the second view carries the second player's record
  CHECK(frame.views[0].hud.carClass == 2 && frame.views[0].hud.carVariant == 1 && frame.views[1].hud.carClass == 7 && frame.views[1].hud.carVariant == 0);   // each record has its own player's car
  // One view of the same state in a race of one player: the whole picture over 112 lines.
  state->race.raceMode = 0;
  state->race.playerCount = 1;
  TestAdapter alone(setupOf(5, 0));
  const UpdatedFrame one = updatedFrame(alone, *state, data(), *run, sim::Events{});
  CHECK(one.frame->viewCount == 1 && one.frame->views[0].viewport.height == 1.0f && one.frame->views[0].camera.verticalFieldOfView == 2.0f * core::arctangent(112.0f / (yScale * 397.5f)));
}

// Worked by hand, not by the function under test: car 0 has no turn, so its rotation is the identity and its translation is the body position less the centre offset
// (0, 0.1 - 0.3 ... the build's own: y `kGameCarBuildConstants.rideBias`, z half the front mount's z) times the ride scale; each wheel's anchor is the model's mount times the ride
// scale in x and z and the wheel's own height word in y.
void testHandWorkedFrameOfCarZero() {
  const auto state = makeState(1);
  TestAdapter adapter(setupOf(5, 0));
  const view::ViewFacts f = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;
  const sim::BuiltCar built = sim::buildCarGeometry(data().carModels[0], sim::kGameCarBuildConstants, 0);
  const float rideScale = built.rideScale;
  CHECK(f.cars[0].pose.row[0].x == 1.0f && f.cars[0].pose.row[1].y == 1.0f && f.cars[0].pose.row[2].z == 1.0f && f.cars[0].pose.row[0].y == 0.0f);   // car 0 is not turned
  CHECK(f.cars[0].pose.row[3].x == state->cars[0].bodyPosition.x);                                                                               // the centre's x shift is 0
  CHECK(f.cars[0].pose.row[3].y == state->cars[0].bodyPosition.y - rideScale * sim::kGameCarBuildConstants.rideBias);
  CHECK(f.cars[0].pose.row[3].z == state->cars[0].bodyPosition.z - rideScale * built.centreOffset.z);
  for (std::size_t w = 0; w < 4; ++w) {
    CHECK(f.cars[0].wheels[w].anchor.y == state->cars[0].wheels[w].rideValue);
    CHECK(f.cars[0].wheels[w].anchor.x == built.wheels[w].rideVector.x && f.cars[0].wheels[w].anchor.z == built.wheels[w].rideVector.z);
  }
}

void testFactsEqualState() {
  const auto state = makeState(3);
  TestAdapter adapter(setupOf(5, 0));
  const view::ViewFacts f = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;
  CHECK(view::withinCapacity(f));
  CHECK(f.carCount == 3 && f.sceneCut == 5);
  for (std::size_t i = 0; i < 3; ++i) {
    const sim::Car& car = state->cars[i];
    const sim::CarDrawFrame frame = drawFrame(*state, i);
    CHECK(std::memcmp(&f.cars[i].pose, &frame.pose, sizeof(core::Mat4)) == 0);   // the draw record's matrix, not the car's own
    CHECK(std::memcmp(&f.cars[i].pose, &car.carMatrix, sizeof(core::Mat4)) != 0 && f.cars[i].wheels[0].anchor.x != 99.0f);
    CHECK(f.cars[i].visible && f.cars[i].model == i);
    for (std::size_t w = 0; w < 4; ++w) {
      CHECK(f.cars[i].wheels[w].spin == car.wheels[w].spinAngle);
      CHECK(std::memcmp(&f.cars[i].wheels[w].anchor, &frame.wheelAnchors[w], sizeof(core::Vec4)) == 0);   // the vector the draw adds
      CHECK(f.cars[i].wheels[w].spinStep == 0.0f);                 // the first tick has nothing before it
      // The camber and the aim of the steering (0x201540): the rear wheels' roll is the table's as it is, the front's is minus the roll the aim leaves (near the table's); the aimed yaw is the steering (0.1) to a hair.
      const float roll[4] = {0.0523599f, -0.0523599f, 0.0349066f, -0.0349066f};
      CHECK(std::fabs(f.cars[i].wheels[w].camber - roll[w]) < (w < 2 ? 0.02f : 2e-3f));   // the aim moves the front pair's roll by a degree or so (it is the lockstep's to prove)
      CHECK(w < 2 ? std::fabs(f.cars[i].wheels[w].yaw - 0.1f) < 2e-3f : f.cars[i].wheels[w].yaw == 0.0f);
    }
    CHECK(f.cars[i].extra.lampTurn == 0.0f && car.wheels[0].steeringAngleWrapped != 0.0f && f.cars[i].extra.steering == car.wheels[0].steeringAngleWrapped);   // the extra pieces' turns: the idle status record's amount and the car's steering
    for (const view::TableColour& colour : f.cars[i].tableColours) {   // an idle car's lamps: the status record is all zero (type 15 is white)
      CHECK(colour.alpha == (&colour == &f.cars[i].tableColours[5] ? 0 : 0x80));
      CHECK(colour.red == (&colour == &f.cars[i].tableColours[5] ? 0xFF : 0));
    }
  }
}

// The camera's facts from the stage's state: the pose is the camera-to-world matrix (the transpose of the game's world-to-view rotation) with the eye in world units, the
// camera looks along the car it follows (the view is the car's own space), and the field of view is the game's (focal 530, y scale 0.46: 49.09 degrees). The scales are the game's, not the window's.
void testCameraFacts() {
  sim::CameraConstants constants;
  constants.focal = 530.0f;
  constants.driverDrop = 0.35f;
  constants.projectionYScale = 0.46f;
  constants.farDistance = 65535.0f;
  sim::CameraInput in;
  in.gameMode = 1;
  in.playerCount = 1;
  in.positionScale = 16.0f;   // the stage still reads it (the car's body position is in 16ths of its carPosition); the facts do not
  in.car.carPosition = {10.0f, 1.0f, 2.0f, 1.0f};
  in.car.bodyPosition = core::scale(in.car.carPosition, 16.0f);
  in.car.angles = {0.05f, 0.7f, 0.0f, 1.0f};
  in.car.footprintFront = 2.224f;
  sim::CameraState camera;
  sim::RaceCameraModeState modes;   // (mode 0 keeps none)
  sim::stepCameraStage(camera, in, constants, {.state = modes, .ground = {}, .untraced = {}}, sim::ViewButtonRule::GameToggle);
  const auto state = makeState(1);
  TestAdapter adapter(setupOf(0, 0));
  const view::CameraFacts f = updated(adapter, *state, data(), *viewOf(camera), sim::Events{})->value.camera;
  CHECK(f.pose.row[3].x == camera.eye.x && f.pose.row[3].y == camera.eye.y && f.pose.row[3].z == camera.eye.z && f.pose.row[3].w == 1.0f);   // not divided (D100)
  CHECK(f.nearDistance == camera.nearDistance && f.farDistance == camera.farDistance && f.farDistance == 65535.0f && f.mode == sim::kDriverCamera && f.cut == 1);
  CHECK(std::fabs(f.verticalFieldOfView - 2.0f * std::atan(112.0f / (0.46f * 530.0f))) < 1e-4f);
  CHECK(std::fabs(f.horizontalFieldOfView - 2.0f * std::atan(320.0f / 530.0f)) < 1e-4f);   // the game's x scale is 1.0 over 640 columns
  // The rows are a rotation (the axes of the view in the world) and the camera looks (row 2) along the car's own z axis, from the eye a world unit and a quarter from the car.
  for (int r = 0; r < 3; ++r) {
    const core::Vec4& row = f.pose.row[r];
    CHECK(std::fabs(row.x * row.x + row.y * row.y + row.z * row.z - 1.0f) < 1e-3f);
  }
  // The light trails' frontend turns a point of the view back to the world as `eye + x row0 + y row1 + z row2` (render/frontend/detail/trail_draws.cpp): the inverse of the game's world-to-view matrix, which
  // the trails' rings keep their points through (docs/behaviour/render-trails.md 2.2).
  const core::Vec4 world = {camera.eye.x + 3.0f, camera.eye.y - 2.0f, camera.eye.z + 40.0f, 1.0f};
  const core::Vec4 seen = core::transform(camera.worldToView, world);
  const core::Vec4 back = {f.pose.row[3].x + seen.x * f.pose.row[0].x + seen.y * f.pose.row[1].x + seen.z * f.pose.row[2].x, f.pose.row[3].y + seen.x * f.pose.row[0].y + seen.y * f.pose.row[1].y + seen.z * f.pose.row[2].y,
                           f.pose.row[3].z + seen.x * f.pose.row[0].z + seen.y * f.pose.row[1].z + seen.z * f.pose.row[2].z, 1.0f};
  CHECK(std::fabs(back.x - world.x) < 1e-2f && std::fabs(back.y - world.y) < 1e-2f && std::fabs(back.z - world.z) < 1e-2f);
  const core::Vec4 fromCar = core::normalize({f.pose.row[3].x - in.car.bodyPosition.x, f.pose.row[3].y - in.car.bodyPosition.y, f.pose.row[3].z - in.car.bodyPosition.z, 0.0f});
  CHECK(f.pose.row[2].x * fromCar.x + f.pose.row[2].y * fromCar.y + f.pose.row[2].z * fromCar.z > 0.9f);   // the eye is ahead of the car, along the way it looks
  // Before the race's first tick the camera is unposed: an identity pose with no field of view and no planes, never a degenerate one.
  const view::CameraFacts unposed = updated(adapter, *state, data(), *viewOf(sim::CameraState{}), sim::Events{})->value.camera;
  const core::Mat4 identity = core::identity();
  CHECK(std::memcmp(&unposed.pose, &identity, sizeof(core::Mat4)) == 0 && unposed.verticalFieldOfView == 0.0f && unposed.nearDistance == 0.0f && unposed.farDistance == 0.0f);
  CHECK(!view::isPosed(unposed) && view::isPosed(f));   // the convention the frame builder reads is the one the adapter makes
  // The view's x axis (row 0) is horizontal when the car does not roll or pitch much: its y is small.
  CHECK(std::fabs(f.pose.row[0].y) < 0.1f);
  // A change of the camera's counter shows between two facts, and the interpolation does not blend across it.
  sim::CameraState jumped = camera;
  ++jumped.cut;
  const view::ViewFacts a = updated(adapter, *state, data(), *viewOf(camera), sim::Events{})->value, b = updated(adapter, *state, data(), *viewOf(jumped), sim::Events{})->value;
  CHECK(view::cameraCut(a, b));
}

void testSpinStepOverTheWrap() {
  auto state = makeState(1);
  TestAdapter adapter(setupOf(0, 0));
  state->cars[0].wheels[0].spinAngle = 3.0f;
  CHECK(updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->ok());
  state->cars[0].wheels[0].spinAngle = -3.0f;                       // wrapped once: the wheel turned +0.2832 forward
  const view::ViewFacts f = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;
  CHECK(std::fabs(f.cars[0].wheels[0].spinStep - (2.0f * 3.14159265f - 6.0f)) < 1e-5f);
  CHECK(f.cars[0].wheels[0].spinStep > 0.0f);
  state->cars[0].wheels[0].spinAngle = 3.0f;                        // and back over the wrap: the wheel turned -0.2832
  const view::ViewFacts g = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;
  CHECK(g.cars[0].wheels[0].spinStep < 0.0f && std::fabs(g.cars[0].wheels[0].spinStep + (2.0f * 3.14159265f - 6.0f)) < 1e-5f);
}

void testCuts() {
  auto state = makeState(2);
  TestAdapter adapter(setupOf(0, 0));
  const view::ViewFacts a = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;
  state->cars[0].bodyPosition.x += 24.0f;                         // driven
  state->cars[1].bodyPosition.x += 2.0f * host::kTeleportDistance;   // placed
  const view::ViewFacts b = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;
  CHECK(!view::carCut(a, b, 0) && view::carCut(a, b, 1));
  CHECK(!view::sceneCut(a, b) && !view::cameraCut(a, b));
  const view::ViewFacts m = view::interpolate(a, b, 0.5f);
  CHECK(m.cars[1].pose.row[3].x == b.cars[1].pose.row[3].x);          // the placed car is not blended
  CHECK(m.cars[0].pose.row[3].x > a.cars[0].pose.row[3].x && m.cars[0].pose.row[3].x < b.cars[0].pose.row[3].x);
  const view::ViewFacts c = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;            // nothing moved since: no new cut
  CHECK(!view::carCut(b, c, 1) && c.cars[1].cut == b.cars[1].cut);
  state->cars[0].bodyPosition.x += host::kTeleportDistance;       // exactly the distance: driven, not placed
  CHECK(!view::carCut(c, updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value, 0));
  state->cars[0].bodyPosition.x += host::kTeleportDistance * 1.01f;
  CHECK(view::carCut(c, updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value, 0));
}

void testCarCountRisesAndIsRefused() {
  auto state = makeState(3);
  TestAdapter adapter(setupOf(0, 0));
  const view::ViewFacts a = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;
  state->race.carCount = 4;                                          // a car joins: nothing before it, so no step and no cut of its own
    const view::ViewFacts b = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value;
  CHECK(b.carCount == 4 && b.cars[3].cut == 0 && b.cars[3].wheels[0].spinStep == 0.0f);
  CHECK(view::carCut(a, b, 3));                                      // absent before, present now: a cut for the renderer
  state->race.carCount = 15;                                         // more than the pool: refused, and nothing remembered
  const auto bad = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{});
  CHECK(!bad->ok() && !bad->error.empty());
  state->race.carCount = -1;
  CHECK(!updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->ok());
}

void testSameStatesSameFacts() {
  auto state = makeState(14);
  TestAdapter one(setupOf(2, 0)), two(setupOf(2, 0));
  std::uint64_t hashOne = 0, hashTwo = 0;
  for (int tick = 0; tick < 5; ++tick) {
    for (std::size_t i = 0; i < 14; ++i) state->cars[i].bodyPosition.z += 8.0f * static_cast<float>(tick);
    hashOne = hashOne * 31 + view::hashViewFacts(updated(one, *state, data(), *viewOf(camera()), sim::Events{})->value);
    hashTwo = hashTwo * 31 + view::hashViewFacts(updated(two, *state, data(), *viewOf(camera()), sim::Events{})->value);
  }
  CHECK(hashOne == hashTwo);
}

// The course blocks of the selection reach the facts nearest first, the near ones with detail 0 and the rest with detail 1.
void testCourseBlocks() {
  const auto state = makeState(2);
  sim::DrawSelection selection;
  selection.blocks.count = 5;
  selection.blocks.nearCount = 2;
  for (std::uint16_t i = 0; i < 5; ++i) selection.blocks.blocks[i] = static_cast<std::uint16_t>(100 + i);
  TestAdapter adapter(setupOf(0, 0));
  const view::ViewFacts f = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value;
  CHECK(f.course.blockCount == 5);
  for (std::uint16_t i = 0; i < 5; ++i) CHECK(f.course.blocks[i].block == 100 + i && f.course.blocks[i].detail == (i < 2 ? 0 : 1));
  // A selection of the most the game takes (256 blocks) fits the contract's room.
  selection.blocks.count = sim::kMaxVisibleBlocks;
  selection.blocks.nearCount = sim::kMaxVisibleBlocks;
  const view::ViewFacts full = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value;
  CHECK(view::withinCapacity(full) && full.course.blockCount == sim::kMaxVisibleBlocks);
}

// The player's choices (kamata.ini, host/view_choices.h; playtest 5, 2 and 3): by default the facts are the game's; a car is drawn at its nearest level when asked, and a longer draw distance adds the
// blocks of the neighbouring sections' lists after the game's (each block once), whatever the car and the sim hold stays as it was.
void testViewChoices() {
  const auto state = makeState(2);
  // A course of 6 sections, each list at octant 2 holding the block of its section and a shared one; the viewer is in section 3.
  sim::DrawData draw;
  draw.visibility.resize(6 * sim::kVisibilityOctants);
  for (std::size_t s = 0; s < 6; ++s) {
    sim::VisibilityList& list = draw.visibility[s * sim::kVisibilityOctants + 2];
    list.count = 2;
    list.blocks = {static_cast<std::uint16_t>(10 + s), 99};
  }
  sim::DrawSelection selection;
  selection.posed = true;
  selection.listSection = 3;
  selection.listOctant = 2;
  selection.listDetail = 0;   // (detail 0: the lists' whole counts)
  selection.blocks.count = 2;
  selection.blocks.nearCount = 1;
  selection.blocks.blocks[0] = 13;
  selection.blocks.blocks[1] = 99;
  selection.handedToCarPass = {true, true};
  selection.cars[0].drawn = true;
  selection.cars[0].level = 3;
  selection.cars[1].drawn = true;
  selection.cars[1].level = 1;
  const auto factsOf = [&](const host::ViewChoices& choices) {
    TestAdapter adapter(setupWith(0, [&](host::ViewAdapterSetup& s) { s.choices = choices; s.draw = &draw; }));
    return updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value;
  };
  const view::ViewFacts plain = factsOf({});
  CHECK(plain.course.blockCount == 2 && plain.cars[0].detail == 0 && plain.cars[1].detail == 0 && plain.cars[0].visible);   // cars are always drawn at their best level (the game's levels 3 and 1 are not used)
  const view::ViewFacts wide = factsOf({.drawDistance = 2});
  CHECK(wide.course.blockCount == 6);   // 13 and 99 the game's, then 14 and 12 (one section either side), then 15 and 11
  CHECK(wide.course.blocks[0].block == 13 && wide.course.blocks[1].block == 99 && wide.course.blocks[2].block == 14 && wide.course.blocks[3].block == 12 && wide.course.blocks[4].block == 15 && wide.course.blocks[5].block == 11);
  CHECK(wide.course.blocks[0].detail == 0 && wide.course.blocks[1].detail == 1 && wide.course.blocks[2].detail == 1);
  // The ring wraps (section 0 and 6 are the same one) and a block is never listed twice; an unposed selection has no list to reach from.
  selection.listSection = 0;
  selection.blocks.blocks[0] = 10;
  CHECK(factsOf({.drawDistance = 3}).course.blockCount == 7);   // every one of the course's 6 + 1 blocks, once, from section 0 over the ring's seam
  selection.posed = false;
  CHECK(factsOf({.drawDistance = 3}).course.blockCount == 2);
  // Without draw data the choice has nothing to read: the game's blocks.
  TestAdapter noData(setupWith(0, [](host::ViewAdapterSetup& s) { s.choices = host::ViewChoices{.drawDistance = 4}; }));
  CHECK(updated(noData, *state, data(), *viewOf(camera(), selection), sim::Events{})->value.course.blockCount == 2);
}

// The edges of the player's choices: the view's layout word picks the counts of the neighbouring lists as it does the game's own; the second view of the two-player race reaches from its own list; the contract's
// room is never passed; a car only a window side hid is drawn at its nearest level too.
void testViewChoicesEdges() {
  const auto state = makeState(2);
  const auto ringOf = [](std::size_t sections, std::uint32_t listSize) {
    sim::DrawData draw;
    draw.visibility.resize(sections * sim::kVisibilityOctants);
    for (std::size_t s = 0; s < sections; ++s) {
      sim::VisibilityList& list = draw.visibility[s * sim::kVisibilityOctants + 1];
      list.count = listSize;
      list.countView23 = 1;   // the split screen's views take the first block only
      list.nearOther = 1;
      for (std::uint32_t i = 0; i < listSize; ++i) list.blocks.push_back(static_cast<std::uint16_t>(s * 256 + i));
    }
    return draw;
  };
  const auto select = [](std::int32_t section, std::int32_t detail) {
    sim::DrawSelection selection;
    selection.posed = true;
    selection.listSection = section;
    selection.listOctant = 1;
    selection.listDetail = detail;
    selection.blocks.count = 1;
    selection.blocks.blocks[0] = static_cast<std::uint16_t>(section * 256);
    return selection;
  };
  // The layout word: detail 0 takes a list's whole count (3 blocks), detail 2 its split-screen count (1).
  const sim::DrawData small = ringOf(5, 3);
  const auto reach = [&](const sim::DrawData& draw, const sim::DrawSelection& selection, unsigned sections) {
    TestAdapter adapter(setupWith(0, [&](host::ViewAdapterSetup& s) { s.choices = host::ViewChoices{.drawDistance = sections}; s.draw = &draw; }));
    return updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value.course;
  };
  CHECK(reach(small, select(2, 0), 1).blockCount == 1 + 2 * 3);   // the game's one, then 3 from each neighbour
  CHECK(reach(small, select(2, 2), 1).blockCount == 1 + 2 * 1);   // detail 2: 1 from each
  // The second view of the two-player race reaches from its own section, with both choices on.
  auto two = makeState(2);
  two->race.raceMode = kamata::core::word(kamata::core::RaceMode::TwoPlayers);
  two->race.playerCount = 2;
  two->race.gameMode = 3;
  two->race.playerList[0] = sim::poolCarRef(0);
  two->race.playerList[1] = sim::poolCarRef(1);
  auto run = viewOf(camera(), select(1, 2));
  run->second.camera = camera();
  run->second.selection = select(4, 3);
  run->selection.handedToCarPass = run->second.selection.handedToCarPass = {true, true};
  for (sim::DrawSelection* s : {&run->selection, &run->second.selection}) {
    s->cars[0].drawn = s->cars[1].drawn = true;
    s->cars[0].level = 3;
    s->cars[1].level = 2;
  }
  TestAdapter both(setupWith(5, [&](host::ViewAdapterSetup& s) { s.choices = host::ViewChoices{.drawDistance = 1}; s.draw = &small; }));
  const UpdatedFrame made = updatedFrame(both, *two, data(), *run, sim::Events{});
  CHECK(made.status.ok() && made.frame->viewCount == 2);
  if (made.status.ok()) {
    const view::ViewFacts& top = made.frame->views[0];
    const view::ViewFacts& bottom = made.frame->views[1];
    CHECK(top.course.blockCount == 3 && top.course.blocks[0].block == 256 && top.course.blocks[1].block == 512 && top.course.blocks[2].block == 0);   // section 1, then 2 and 0
    CHECK(bottom.course.blockCount == 3 && bottom.course.blocks[0].block == 1024 && bottom.course.blocks[1].block == 0 && bottom.course.blocks[2].block == 3 * 256);   // section 4 (detail 3, like 2: one block a list), then 0 (the ring wraps) and 3
    CHECK(top.cars[0].detail == 0 && top.cars[1].detail == 0 && bottom.cars[0].detail == 0 && bottom.cars[1].detail == 0);
  }
  // The contract's room: a course of 40 sections of 256 distinct blocks each is cut at 1,024 blocks, every one once.
  const sim::DrawData big = ringOf(40, 256);
  sim::DrawSelection wide = select(20, 0);
  wide.blocks.count = 256;
  for (std::uint32_t i = 0; i < 256; ++i) wide.blocks.blocks[i] = static_cast<std::uint16_t>(20 * 256 + i);
  const view::CourseFacts capped = reach(big, wide, 16);
  CHECK(capped.blockCount == view::kMaxDrawnBlocks);
  std::vector<bool> seen(0x10000, false);
  bool once = true;
  for (std::uint16_t i = 0; i < capped.blockCount; ++i) {
    once = once && !seen[capped.blocks[i].block];
    seen[capped.blocks[i].block] = true;
  }
  CHECK(once);
  // A car only a window side hid (a picture wider than the game's): its level is 0, the best, like every car's.
  sim::DrawSelection hidden = select(2, 0);
  hidden.handedToCarPass = {true, true};
  hidden.cars[0].drawn = false;
  hidden.cars[0].sideHidden = true;
  hidden.cars[0].sideLevel = 3;
  hidden.cars[0].frontLeft = -0.5f;
  hidden.cars[0].frontRight = 0.5f;
  TestAdapter hiddenAdapter(setupWith(0, [&](host::ViewAdapterSetup& s) { s.draw = &small; }));
  const view::ViewFacts hiddenFacts = updated(hiddenAdapter, *state, data(), *viewOf(camera(), hidden), sim::Events{})->value;
  CHECK(hiddenFacts.cars[0].sideHidden && hiddenFacts.cars[0].detail == 0);
}

// The light of a lit car reaches the facts as three lights and an ambient (the directions' columns, the colours' rows); a car the simulation did not light has none; the scene's
// light is the viewer's.
void testCarLight() {
  auto state = makeState(3);
  sim::DrawSelection selection;
  selection.viewer = 1;
  selection.lit[1] = true;
  sim::CarLight& light = selection.light[1];
  for (int row = 0; row < 3; ++row) {
    // Asymmetric: the element at row r, column c is 10 r + c + 1, so a reading of rows for columns shows.
    light.directions.row[row] = {10.0f * row + 1.0f, 10.0f * row + 2.0f, 10.0f * row + 3.0f, 0.0f};
    light.colours.row[row] = {0.1f * (row + 1), 0.2f * (row + 1), 0.3f * (row + 1), 0.0f};
  }
  light.colours.row[3] = {0.5f, 0.6f, 0.7f, 1.0f};
  TestAdapter adapter(setupOf(0, 0));
  const view::ViewFacts f = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value;
  CHECK(f.cars[0].light.count == 0 && f.cars[2].light.count == 0 && f.cars[1].light.count == 3);
  const view::LightFacts& l = f.cars[1].light;
  CHECK(l.directional[0].direction.x == 1.0f && l.directional[0].direction.y == 11.0f && l.directional[0].direction.z == 21.0f && l.directional[0].direction.w == 0.0f);   // column 0
  CHECK(l.directional[2].direction.x == 3.0f && l.directional[2].direction.y == 13.0f && l.directional[2].direction.z == 23.0f);                                          // column 2
  CHECK(l.directional[1].colour.red == 0.2f && l.directional[1].colour.green == 0.4f && l.directional[1].colour.blue == 0.6f);   // row 1
  CHECK(l.ambient.red == 0.5f && l.ambient.green == 0.6f && l.ambient.blue == 0.7f);
  CHECK(std::memcmp(&f.light, &f.cars[1].light, sizeof(view::LightFacts)) == 0);   // the viewer's
  selection.viewer = 0;                                                               // a viewer that was not lit: the scene has none
  CHECK(updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value.light.count == 0);
}

// A live scenery object of the pool as the step leaves it: its type, the event that started it, the frame its bones were posed from (it plays the next one next), its skeleton's bone count, and a world matrix for each bone
// that tells the bone apart.
void liveObject(sim::SceneryPool& pool, std::size_t slot, std::int32_t type, std::int32_t event, std::int32_t frame, std::uint8_t bones) {
  sim::SceneryObject& object = pool.objects[slot];
  object = sim::SceneryObject{};
  object.alive = true;
  object.type = type;
  object.event = event;
  object.posedFrame = frame;
  object.frame = frame + 1;
  object.boneCount = bones;
  for (std::size_t bone = 0; bone < bones; ++bone) {
    object.bones[bone].world = core::identity();
    object.bones[bone].world.row[3] = {100.0f * static_cast<float>(slot) + static_cast<float>(bone), 7.0f, 9.0f, 1.0f};
  }
}

// The scenery objects (docs/behaviour/scenery-objects.md): the facts list the live ones in the game's draw order (by type, then by slot), each with the parts the type draws (part `i` with bone `i`, every part
// with bone 0 for a skeleton of one bone), its light as the contract holds it, and a generation that goes up when the slot gets a new object or one whose animation did not step on from the last tick.
void testScenery() {
  const auto state = makeState(1);
  sim::SceneryData scenery;   // the lamps of the helicopter's set (type 0) and the beacon, which the adapter is handed
  scenery.lamps[0].count = 5;
  scenery.lamps[0].lamps[0].colour = {255, 0, 0};
  scenery.lamps[0].lamps[2].place = {7.0f, 8.0f, 9.0f};
  scenery.lamps[0].lamps[2].colour = {0, 144, 0};
  scenery.lamps[0].lamps[2].facing = true;
  scenery.lamps[0].lamps[2].levelA = 112;
  scenery.lamps[0].lamps[2].levelB = 48;
  scenery.lamps[0].lamps[2].sizeMin = 1.5f;
  scenery.lamps[0].lamps[2].sizeMul = 2.5f;
  scenery.lamps[0].lamps[4].place = {1.0f, 2.0f, 3.0f};
  scenery.beacon.facing = 0.8f;
  scenery.beacon.colour = {255, 255, 255, 128};
  TestAdapter adapter(setupWith(5, [&](host::ViewAdapterSetup& s) { s.scenery = scenery; }));
  // The facts of a tick on the heap: a ViewFacts is some 85 KB and this test holds four of them.
  const auto facts = [&](const sim::SceneryPool& pool) {
    auto run = viewOf(camera());
    run->scenery = pool;
    return updated(adapter, *state, data(), *run, sim::Events{});
  };
  auto pool = std::make_unique<sim::SceneryPool>();
  liveObject(*pool, 9, 5, 1, 1, 1);   // a one-part type with a one-bone skeleton
  liveObject(*pool, 2, 12, 3, 1, 1);
  liveObject(*pool, 6, 0, 0, 1, 3);   // the helicopter: three parts, one for each of its three bones
  liveObject(*pool, 4, 5, 2, 1, 1);
  pool->objects[6].shownMask = 0b10101;   // lamps 0, 2 and 4 of the helicopter's set show: the facts hold them in the set's order
  pool->objects[4].lit = true;
  pool->objects[4].light.directions.row[0] = {1.0f, 2.0f, 3.0f, 0.0f};
  pool->objects[4].light.colours.row[1] = {0.25f, 0.5f, 0.75f, 0.0f};
  pool->objects[4].light.colours.row[3] = {0.1f, 0.2f, 0.3f, 1.0f};
  const auto first = facts(*pool);
  CHECK(first->ok());
  if (!first->ok()) return;
  const view::SceneryFacts& s = first->value.scenery;
  CHECK(s.count == 4);
  CHECK(s.objects[0].type == 0 && s.objects[0].slot == 6 && s.objects[0].partCount == 3);                      // by type: the helicopter first, then the type 5s by slot, then the 12
  CHECK(s.objects[1].type == 5 && s.objects[1].slot == 4 && s.objects[2].type == 5 && s.objects[2].slot == 9 && s.objects[3].type == 12 && s.objects[3].slot == 2);
  CHECK(s.objects[0].parts[0].row[3].x == 600.0f && s.objects[0].parts[1].row[3].x == 601.0f && s.objects[0].parts[2].row[3].x == 602.0f);   // part i with bone i
  CHECK(s.objects[2].partCount == 1 && s.objects[2].parts[0].row[3].x == 900.0f && s.objects[2].parts[0].row[3].y == 7.0f);
  CHECK(s.objects[1].light.count == 3 && s.objects[1].light.directional[0].direction.x == 1.0f && s.objects[1].light.directional[1].colour.green == 0.5f && s.objects[1].light.ambient.blue == 0.3f);
  CHECK(s.objects[2].light.count == 0);   // not lit: the frame's light applies
  CHECK(s.objects[0].generation == 1 && s.objects[3].generation == 1);   // the first tick every object is new
  // The lamps that show (the helicopter's three) and the beacon are the pool's, as the contract holds them; an object with none shows none.
  CHECK(s.objects[0].lampCount == 3 && s.objects[1].lampCount == 0 && !s.beacon.lit);
  CHECK(s.objects[0].lamps[1].place[0] == 7.0f && s.objects[0].lamps[1].colour[1] == 144 && s.objects[0].lamps[1].facing && s.objects[0].lamps[1].levelA == 112 && s.objects[0].lamps[1].levelB == 48 && s.objects[0].lamps[2].place[2] == 3.0f);
  CHECK(s.objects[0].lamps[1].sizeMin == 1.5f && s.objects[0].lamps[1].sizeMul == 2.5f && !s.objects[0].lamps[0].facing && s.objects[0].lamps[0].colour[0] == 255);

  // The next tick: every animation stepped on by one frame, so no object is new; but the helicopter's frame did not follow (it started over), the object in slot 4 is another event's, and slot 2 died and came back.
  liveObject(*pool, 9, 5, 1, 2, 1);
  liveObject(*pool, 6, 0, 0, 0, 3);
  liveObject(*pool, 4, 5, 8, 2, 1);
  pool->objects[2].alive = false;
  const auto second = facts(*pool);
  CHECK(second->ok() && second->value.scenery.count == 3);
  CHECK(second->value.scenery.objects[0].generation == 2);   // the helicopter started over
  CHECK(second->value.scenery.objects[1].slot == 4 && second->value.scenery.objects[1].generation == 2);   // another event took the slot
  CHECK(second->value.scenery.objects[2].slot == 9 && second->value.scenery.objects[2].generation == 1);   // the same object, a frame on
  liveObject(*pool, 9, 5, 1, 3, 1);   // a tick on: the others step on, and slot 2 gets its event again
  liveObject(*pool, 4, 5, 8, 3, 1);
  liveObject(*pool, 6, 0, 0, 1, 3);
  liveObject(*pool, 2, 12, 3, 1, 1);
  const auto third = facts(*pool);
  CHECK(third->ok() && third->value.scenery.objects[3].slot == 2 && third->value.scenery.objects[3].generation == 2 && third->value.scenery.objects[0].generation == 2);   // a slot freed and given again
  CHECK(view::sameSceneryObject(second->value.scenery, third->value.scenery.objects[2]) != nullptr && view::sameSceneryObject(second->value.scenery, third->value.scenery.objects[3]) == nullptr);

  pool->beacon.turned = true;   // the beacon that has turned is lit, with the matrix of its bone and the facing value it needs
  pool->beacon.world.row[3].x = 4923.0f;
  const auto beacon = facts(*pool);
  CHECK(beacon->ok() && beacon->value.scenery.beacon.lit && beacon->value.scenery.beacon.facing == 0.8f && beacon->value.scenery.beacon.colour[3] == 128 && beacon->value.scenery.beacon.world.row[3].x == 4923.0f);

  // A skeleton with fewer bones than the type's parts (and more than one) is refused, as is a type that draws nothing.
  liveObject(*pool, 6, 0, 0, 1, 2);
  CHECK(!facts(*pool)->ok());
  liveObject(*pool, 6, 0xE, 0, 1, 1);
  CHECK(!facts(*pool)->ok());

  TestAdapter fresh(setupOf(5, 0));   // the same pools give the same facts from adapters that saw the same ticks
  TestAdapter other(setupOf(5, 0));
  const auto runOwner = viewOf(camera());
  sim::ViewRun& run = *runOwner;
  auto live = std::make_unique<sim::SceneryPool>();
  liveObject(*live, 3, 5, 1, 1, 1);
  run.scenery = *live;
  CHECK(view::hashViewFacts(updated(fresh, *state, data(), run, sim::Events{})->value) == view::hashViewFacts(updated(other, *state, data(), run, sim::Events{})->value));
}

// The generation through the real step: a ranged object of a three-frame loop that `stepScenery` plays. The generation goes up when the object starts, and at the loop's wrap (the pose of frame 2 is not blended with
// the pose of frame 0), not a tick sooner; a held tick (the game's pause) poses nothing new, so it cuts too, and the first step after it goes on from the frame the pause held.
void testSceneryLoopCut() {
  const auto state = makeState(1);
  TestAdapter adapter(setupOf(5, 0));
  constexpr std::int32_t kType = 5;
  sim::SceneryData scenery;
  scenery.skeletons[sim::kSceneryTypes[kType].skeleton].bones = {{-1, false, {0.0f, 0.0f, 0.0f, 1.0f}}};
  scenery.constants = {3.1415927f, 6.2831855f, 0.62831855f, 0.015707964f, 0.10471976f};
  sim::SceneryAnimation loop;
  loop.rotation = {1, 3, std::vector<std::uint16_t>(9, 0)};
  loop.translation = {0, 3, {0.0f, 0.0f, 0.0f}, 1.0f, {}};
  scenery.animations.push_back(loop);
  sim::SceneryEvent event;
  event.courses = 0x0FFF;
  event.nodes = {0, 100, -1, -1, -1, -1, -1, -1};
  event.type = kType;
  event.ranged = true;
  event.lightNodes = {1, 1, 1};
  scenery.events.push_back(event);
  auto pool = std::make_unique<sim::SceneryPool>();
  const auto generationAfter = [&](bool paused) {
    sim::SceneryInput in;
    in.node = 50;
    in.paused = paused;
    sim::stepScenery(*pool, scenery, in);
    const auto runOwner = viewOf(camera());
    sim::ViewRun& run = *runOwner;
    run.scenery = *pool;
    const auto facts = updated(adapter, *state, data(), run, sim::Events{});
    return facts->ok() && facts->value.scenery.count == 1 ? static_cast<int>(facts->value.scenery.objects[0].generation) : -1;
  };
  CHECK(generationAfter(false) == 1 && pool->objects[0].posedFrame == 0);   // the start: posed from frame 0
  CHECK(generationAfter(false) == 1 && pool->objects[0].posedFrame == 1);   // a step on
  CHECK(generationAfter(false) == 1 && pool->objects[0].posedFrame == 2);   // the last frame of the loop: still a step on
  CHECK(generationAfter(false) == 2 && pool->objects[0].posedFrame == 0);   // the wrap: a cut
  CHECK(generationAfter(false) == 2 && pool->objects[0].posedFrame == 1);
  CHECK(generationAfter(true) == 2 && pool->objects[0].posedFrame == 1);    // held (a paused tick): nothing is posed and the object is the same, not a cut (K5-B: the paused scene is still)
  CHECK(generationAfter(false) == 2 && pool->objects[0].posedFrame == 2);   // the step after the hold goes on from the held pose
}

// A path that jumps inside its animation (the tunnel vehicles' frame 150 to 151, 2,815 units on the recorded races) is a cut like a wrap: the generation goes up, so the interpolation does not stand the vehicle
// mid-road between the two poses. A step of a few units, a vehicle's speed, is not a cut, and neither is the step after the jump.
void testScenerySteppedJump() {
  const auto state = makeState(1);
  TestAdapter adapter(setupOf(5, 0));
  auto pool = std::make_unique<sim::SceneryPool>();
  const auto generationAt = [&](std::int32_t frame, float x) {
    liveObject(*pool, 3, 6, 1, frame, 1);
    pool->objects[3].bones[0].world.row[3].x = x;
    auto run = viewOf(camera());
    run->scenery = *pool;
    const auto facts = updated(adapter, *state, data(), *run, sim::Events{});
    return facts->ok() && facts->value.scenery.count == 1 ? static_cast<int>(facts->value.scenery.objects[0].generation) : -1;
  };
  CHECK(generationAt(149, -4094.9f) == 1);   // the start
  CHECK(generationAt(150, -4087.3f) == 1);   // 7.6 units on: the same object
  CHECK(generationAt(151, -6902.0f) == 2);   // 2,815 units on, one frame on: the path jumped, a cut
  CHECK(generationAt(152, -6894.4f) == 2);   // and the next step is a step again
}

// The HUD record: the calls of a tick fold into it, what the driver does not repeat stays, the sign and the flags are the tick's own, the best lap and the lit flag come from the state.
void testHudFold() {
  auto state = makeState(2);
  state->race.playerList[0] = 1;
  state->race.playerCount = 1;
  state->race.lapThreshold = 3;
  state->race.raceMode = 4;
  state->race.bestLap = 59765;
  state->cars[0].nodeBits = 2;
  state->cars[0].lap = 2;
  state->cars[0].rank = 3;   // the map's second marker is the computer car of the lowest rank: car 1
  state->cars[1].rank = 1;
  state->race.computerCount = 1;
  state->race.computerList[0] = 2;   // refs are index + 1: car 1
  TestAdapter adapter(setupOf(1, 7));
  sim::Events tick;
  tick.hud.push_back(sim::hud_call::Dynamics{0, 6153, 228, 4, 1});
  tick.hud.push_back(sim::hud_call::Place{0, 9});
  tick.hud.push_back(sim::hud_call::Slot{0, sim::kSlotTotal, 2773});
  tick.hud.push_back(sim::hud_call::Slot{0, sim::kSlotCountdown, 91000});
  tick.hud.push_back(sim::hud_call::Slot{0, sim::kSlotFirstRow, 2773});
  tick.hud.push_back(sim::hud_call::Slot{0, sim::kSlotFirstRow + 4, 55});
  tick.hud.push_back(sim::hud_call::Slot{0, sim::kSlotFirstRow + 5, 99});   // past the five rows the contract holds: not kept
  tick.hud.push_back(sim::hud_call::Message{0});
  tick.hud.push_back(sim::hud_call::Banner{2, 90000, 17});
  tick.hud.push_back(sim::hud_call::Results{14});
  tick.hud.push_back(sim::hud_call::Player{0});
  TestAdapter fresh(setupOf(1, 7));
  CHECK(updated(fresh, *state, data(), *viewOf(camera()), sim::Events{})->value.hud.countdown == -1);   // no checkpoint race: the countdown stays -1
  const view::HudFacts a = updated(adapter, *state, data(), *viewOf(camera()), tick)->value.hud;
  CHECK(a.kind == 7 && a.lapRowCount == 3 && a.raceMode == kamata::core::RaceMode::NinetyNineTrial && a.lit && a.bestLap == 59765 && a.lap == 2 && a.lapThreshold == 3);
  CHECK(a.revs == 6153 && a.shownSpeed == 228 && a.gear == 4 && a.manual == 1 && a.place == 9);
  CHECK(a.total == 2773 && a.countdown == 91000 && a.lapRows[0] == 2773 && a.lapRows[4] == 55 && a.lapRows[1] == 0);
  CHECK(a.message && a.banner.kind == 2 && a.banner.value == 90000 && a.banner.timer == 17 && a.results == 14);
  // The map's markers (hud.md 9.4): the player's car and the leader's, each at the car's position, turned by the matrix the car's angles make (the angles themselves, z, y, x).
  CHECK(a.markers[0].shown && a.markers[0].x == state->cars[0].bodyPosition.x && a.markers[0].z == state->cars[0].bodyPosition.z);
  CHECK(a.markers[0].acrossX == 1.0f && a.markers[0].acrossZ == 0.0f && a.markers[0].depthX == 0.0f && a.markers[0].depthZ == 1.0f);   // angles 0: the identity
  CHECK(a.markers[1].shown && a.markers[1].x == state->cars[1].bodyPosition.x && a.markers[1].z == state->cars[1].bodyPosition.z);
  CHECK(std::fabs(a.markers[1].acrossX - std::cos(0.3f)) < 1e-4f && std::fabs(a.markers[1].depthX - std::sin(0.3f)) < 1e-4f);        // car 1 is turned 0.3 about y
  // The player in the lead (playtest 4, 2): the yellow marker stays on the best computer car (`0x215C48` scans the computer list only), not under the player's red one.
  state->cars[0].rank = 0;
  const view::HudFacts leading = updated(TestAdapter(setupOf(1, 7)), *state, data(), *viewOf(camera()), tick)->value.hud;
  CHECK(leading.markers[1].shown && leading.markers[1].x == state->cars[1].bodyPosition.x && leading.markers[1].z == state->cars[1].bodyPosition.z);
  CHECK(leading.markers[1].x != leading.markers[0].x || leading.markers[1].z != leading.markers[0].z);
  state->race.computerCount = 0;   // no computer car: the scan finds none, no marker (the game reads the word before the list, none in these races)
  CHECK(!updated(TestAdapter(setupOf(1, 7)), *state, data(), *viewOf(camera()), tick)->value.hud.markers[1].shown);
  state->race.computerCount = 1;
  state->cars[0].rank = 3;

  // A tick that fails (more cars than the pool) carries events and changes nothing: the record is as the first tick left it.
  sim::Events lost;
  lost.hud.push_back(sim::hud_call::Place{0, 2});
  state->race.carCount = 15;
  CHECK(!updated(adapter, *state, data(), *viewOf(camera()), lost)->ok());
  state->race.carCount = 2;

  // The next tick has only the dynamics: the record keeps the place and the times, and the tick's own sign, message and results are gone.
  state->cars[0].nodeBits = 0;
  state->race.bestLap = 50000;
  sim::Events next;
  next.hud.push_back(sim::hud_call::Dynamics{0, 7000, 230, 5, 1});
  const view::HudFacts b = updated(adapter, *state, data(), *viewOf(camera()), next)->value.hud;
  CHECK(b.revs == 7000 && b.gear == 5 && b.place == 9 && b.total == 2773 && b.countdown == 91000 && b.lapRows[4] == 55);
  CHECK(!b.message && b.banner.kind == -1 && b.results == -1 && !b.lit && b.bestLap == 50000 && b.place == 9);

  // Two adapters over the same calls agree (the fold holds nothing but its record).
  TestAdapter other(setupOf(1, 7));
  state->cars[0].nodeBits = 2;
  state->race.bestLap = 59765;
  CHECK(view::hashViewFacts(updated(other, *state, data(), *viewOf(camera()), tick)->value) == view::hashViewFacts(updated(TestAdapter(setupOf(1, 7)), *state, data(), *viewOf(camera()), tick)->value));
}

// The duel's HUD facts (K6 M4): one rival's marker for a duel, the four computer cars' for Battle Royal (the opponent word 4), the opponent word itself, the section sign's section and stored times, and
// the player's number (the second record of the two-player race is the second player's, its countdown the loader's 0).
void testDuelAndSectionFacts() {
  auto state = makeState(5);
  state->race.raceMode = kamata::core::word(kamata::core::RaceMode::Duel);
  state->race.playerCount = 1;
  state->race.playerList[0] = 1;
  state->race.computerCount = 4;
  for (std::uint32_t k = 0; k < 4; ++k) state->race.computerList[k] = 2 + k;   // refs are index + 1: the cars 1 to 4
  state->cars[0].standing = 2;
  state->race.bestLapSectionsBefore[0] = 61000;
  state->race.bestLapSectionsBefore[2] = 59000;
  TestAdapter duel(setupWith(1, [](host::ViewAdapterSetup& s) { s.classWord = 2; }));   // the opponent 2: one rival
  const view::HudFacts one = updated(duel, *state, data(), *viewOf(camera()), sim::Events{})->value.hud;
  CHECK(one.opponent == 2 && one.rivals == 1 && one.markers[view::kRivalMarker].shown && one.markers[view::kRivalMarker].x == state->cars[1].bodyPosition.x && !one.markers[view::kRivalMarker + 1].shown);
  CHECK(one.section == 2);
  CHECK(one.bestSections[0] == 61000 && one.bestSections[2] == 59000);
  CHECK(one.player == 0 && one.timeLimit == state->race.timeLimit);
  TestAdapter royal(setupWith(1, [](host::ViewAdapterSetup& s) { s.classWord = 4; }));
  const view::HudFacts four = updated(royal, *state, data(), *viewOf(camera()), sim::Events{})->value.hud;
  CHECK(four.opponent == 4 && four.rivals == view::kMaxRivals && four.markers[view::kRivalMarker].shown && four.markers[view::kRivalMarker + 3].shown && four.markers[view::kRivalMarker + 3].x == state->cars[4].bodyPosition.x);
  state->race.raceMode = kamata::core::word(kamata::core::RaceMode::GrandPrix);   // no rivals outside the duel
  TestAdapter grandPrix(setupWith(1, [](host::ViewAdapterSetup& s) { s.classWord = 4; }));
  const view::HudFacts none = updated(grandPrix, *state, data(), *viewOf(camera()), sim::Events{})->value.hud;
  CHECK(!none.markers[view::kRivalMarker].shown && none.opponent == 0 && none.rivals == 0);   // the Grand Prix's class word is not an opponent
}

// A race whose player list names no car of the pool (a ref of 0 or one past the pool) has no player's marker, lit flag or lap, and reads nothing out of the pool (it was an out-of-range
// read under ASan: the old test fixture set ref 0 with a player count of 1).
void testPlayerRefOutsidePool() {
  auto state = makeState(2);
  state->race.playerCount = 1;
  for (const std::uint32_t ref : {0u, static_cast<std::uint32_t>(state->cars.size()) + 1u}) {
    state->race.playerList[0] = ref;
    TestAdapter adapter(setupOf(1, 0));
    const view::HudFacts hud = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value.hud;
    CHECK(!hud.markers[view::kPlayerMarker].shown && !hud.lit && hud.lap == 0);
  }
}

// The message line's clock (hud.md 9.6): drawn while the car's wrong-way count is non-zero and then until the clock has run to 0xF0 and back; the line is drawn at the value before the
// tick's increment; the clock holds while the pads are held; a tick with no message call draws nothing and leaves the clock.
void testMessageClock() {
  auto state = makeState(2);
  state->race.playerList[0] = sim::poolCarRef(0);
  state->race.playerCount = 1;
  TestAdapter adapter(setupOf(1, 0));
  sim::Events asked;
  asked.hud.push_back(sim::hud_call::Message{0});
  const auto run = [&](const sim::Events& events) { return updated(adapter, *state, data(), *viewOf(camera()), events)->value.hud; };

  CHECK(run(asked).messageShown == -1);   // not going the wrong way and the clock at rest: no line
  state->race.countdownSlots[0] = 1;
  view::HudFacts hud = run(asked);
  CHECK(hud.messageShown == 0 && hud.messageTimer == 1);
  hud = run(asked);
  CHECK(hud.messageShown == 1 && hud.messageTimer == 2);
  state->race.countdownSlots[0] = 0;       // the car turns round: the clock runs on
  hud = run(asked);
  CHECK(hud.messageShown == 2 && hud.messageTimer == 3);
  hud = run(sim::Events{});                // no call: nothing is drawn and the clock stays
  CHECK(hud.messageShown == -1 && hud.messageTimer == 3);
  state->race.padsHeld = 1;
  hud = run(asked);
  CHECK(hud.messageShown == 3 && hud.messageTimer == 3);   // held: drawn, not counted
  state->race.padsHeld = 0;
  for (int i = 0; i < 0xF0 - 3; ++i) hud = run(asked);
  CHECK(hud.messageShown == 0xEF && hud.messageTimer == 0);   // the last value, then back to rest
  CHECK(run(asked).messageShown == -1);
  state->race.countdownSlots[0] = 1;       // still going the wrong way: it starts again
  CHECK(run(asked).messageShown == 0);
}

// The start countdown's clock (hud.md 9.14): the frame counter less 0xB4 while the game's mode is above 0 and the counter is under 600, for 1 to 0x11A; a pure function of the race's words.
void testStartClock() {
  auto state = makeState(2);
  state->race.playerList[0] = sim::poolCarRef(0);
  state->race.playerCount = 1;
  TestAdapter adapter(setupOf(1, 0));
  const auto clockAt = [&](std::int32_t mode, std::int32_t frame) {
    state->race.gameMode = mode;
    state->race.frameCounter = frame;
    return updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value.hud.startClock;
  };
  CHECK(clockAt(1, 0xB4) == 0);          // the routine's argument is 0: it draws nothing
  CHECK(clockAt(1, 0xB5) == 1);
  CHECK(clockAt(2, 0xB4 + 0xD2) == 0xD2);
  CHECK(clockAt(2, 0xB4 + 0x11A) == 0x11A);
  CHECK(clockAt(2, 0xB4 + 0x11B) == 0);   // past the routine's end
  CHECK(clockAt(0, 0xE0) == 0);           // the intro: the frame handler does not call it
  CHECK(clockAt(1, 600) == 0 && clockAt(1, 0xE0) == 0x2C);   // and not from the counter's 600; the same words again give the same clock (nothing is remembered)
}

// The HUD is on the screen once the race's mode is above 0: the race-start flyover before the countdown has none.
void testHudShown() {
  auto state = makeState(2);
  state->race.playerList[0] = sim::poolCarRef(0);
  state->race.playerCount = 1;
  TestAdapter adapter(setupOf(1, 0));
  const auto shownAt = [&](std::int32_t mode) {
    state->race.gameMode = mode;
    return updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value.hud.shown;
  };
  CHECK(!shownAt(0) && shownAt(1) && shownAt(3));
}

// A car is visible when the car pass was given it and the cull kept it, (the cull's level is not used: cars are always drawn at level 0); until the camera has a pose every car is visible at level 0 (the intro's view).
void testCull() {
  auto state = makeState(3);
  sim::DrawSelection selection;
  TestAdapter adapter(setupOf(0, 0));
  const view::ViewFacts intro = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value;
  CHECK(intro.cars[0].visible && intro.cars[1].visible && intro.cars[2].visible && intro.cars[1].detail == 0);
  selection.posed = true;
  selection.handedToCarPass[1] = selection.handedToCarPass[2] = true;
  selection.cars[1].drawn = true;
  selection.cars[1].level = 3;
  selection.cars[2].drawn = false;   // handed over and culled
  const view::ViewFacts posed = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value;
  CHECK(!posed.cars[0].visible);     // not handed to the car pass (the viewer in the driver's view)
  CHECK(posed.cars[1].visible && posed.cars[1].detail == 0);   // the cull's level 3 is not used: cars are always at their best level
  CHECK(!posed.cars[2].visible);
}

// The fog reaches the facts as its two distances and its colour's three integers over 255 (the fourth lane is dropped); a selection no step filled has no fog (0 and 0: off).
// The pool's live particles are the facts, in the pool's order (the small ring, then the large), a particle near its car (phase below 3) in the car's frame turned by the car's own matrix and
// all of them 16 times (the draw's world); a dead record and a near particle with no owner are not facts. The position is a homogeneous point: a body particle's w lane drifts above 1, and the point
// is the turned position over w, the size over w too (K3b exhaust flames, render-smoke.md 3.4).
void testParticles() {
  auto state = makeState(2);
  const auto record = [&](sim::ParticleRecord& r, float remaining, std::int16_t phase, std::uint32_t owner, float x) {
    r.remaining = remaining;
    r.phase = phase;
    r.owner = owner;
    r.position = {x, 2.0f, 3.0f, 1.0f};
    r.size = 20.0f + x;
    r.colour = {4, 5, 6};
    r.alpha = 7;
    r.texture = {8, 9, 10, 11};
  };
  record(state->particles.small[0], 1.0f, 0, sim::poolCarRef(1), 1.0f);   // near car 1: its matrix's translation (77, 77, 77) is added
  record(state->particles.small[3], 0.0f, 3, 0, 5.0f);                      // dead
  record(state->particles.small[5], 0.5f, 3, 0, 10.0f);                     // free in the world: no owner needed
  record(state->particles.large[0], 1.0f, 1, 0, 6.0f);                      // near a car it does not have
  record(state->particles.large[1], 2.0f, 3, 0, 20.0f);
  record(state->particles.large[2], 1.0f, 2, sim::poolCarRef(1), 1.0f);     // a body particle near car 1 whose w has drifted to 2: (1, 2, 3, 2) turns to (155, 156, 157, 2)
  state->particles.large[2].position.w = 2.0f;
  record(state->particles.large[3], 1.0f, 3, 0, 5.0f);                      // a record with no point (w 0) is not a fact
  state->particles.large[3].position.w = 0.0f;
  record(state->particles.large[4], 1.0f, 3, 0, 5.0f);                      // nor is one with a negative w
  state->particles.large[4].position.w = -1.0f;
  TestAdapter adapter(setupOf(0, 0));
  const view::ParticleFacts f = updated(adapter, *state, data(), *viewOf(camera()), sim::Events{})->value.particles;
  CHECK(f.count == 4);
  if (f.count != 4) return;
  CHECK(f.particles[0].position.x == 78.0f * 16.0f && f.particles[0].position.y == 79.0f * 16.0f && f.particles[0].position.z == 80.0f * 16.0f && f.particles[0].position.w == 1.0f);
  CHECK(f.particles[0].size == 21.0f && f.particles[0].colour[2] == 6 && f.particles[0].alpha == 7 && f.particles[0].texture[3] == 11);
  CHECK(f.particles[1].position.x == 160.0f && f.particles[1].position.y == 32.0f && f.particles[2].position.x == 320.0f);   // the small ring's first, then the large ring's
  CHECK(f.particles[3].position.x == 77.5f * 16.0f && f.particles[3].position.y == 78.0f * 16.0f && f.particles[3].position.z == 78.5f * 16.0f && f.particles[3].position.w == 1.0f && f.particles[3].size == 10.5f);   // over w = 2
}

// The live bursts of sparks are the facts, oldest first, each with the age the log's clock gives it (the log's own count of ticks after the tick less the tick it started on) and the event's own origin, direction and
// generator state; a run with no burst has none (D454, docs/behaviour/render-sparks.md 1).
void testSparks() {
  auto state = makeState(2);
  state->race.raceClock = 130;   // the attract demo's and a replay's race clock never counts: the ages do not read it, whatever it holds (playtest 5, where the demo's bursts stayed where they were thrown)
  const auto runOwner = viewOf(camera());
  sim::ViewRun& run = *runOwner;
  TestAdapter adapter(setupOf(0, 0));
  CHECK(updated(adapter, *state, data(), run, sim::Events{})->value.sparks.count == 0);
  sim::Events first, second;
  first.sparkBursts.push_back({.car = 3, .origin = {1.0f, 2.0f, 3.0f, 1.0f}, .direction = {0.0f, 0.0f, 1.0f, 0.0f}, .libraryRandomBefore = 11});
  second.sparkBursts.push_back({.car = 4, .origin = {4.0f, 5.0f, 6.0f, 1.0f}, .direction = {1.0f, 0.0f, 0.0f, 0.0f}, .libraryRandomBefore = 22});
  // The race clock stands at 130 and does not matter: the log counts its own ticks (the attract demo's race clock stands still: playtest 5). The first burst is thrown at tick 1, the second at 21, and the log has run 31.
  sim::stepSparkLog(run.sparks, first);
  for (int tick = 2; tick <= 20; ++tick) sim::stepSparkLog(run.sparks, sim::Events{});
  sim::stepSparkLog(run.sparks, second);
  for (int tick = 22; tick <= 31; ++tick) sim::stepSparkLog(run.sparks, sim::Events{});
  const view::SparkFacts f = updated(adapter, *state, data(), run, sim::Events{})->value.sparks;
  CHECK(f.count == 2);
  if (f.count != 2) return;
  CHECK(f.bursts[0].age == 30 && f.bursts[0].libraryRandomBefore == 11 && f.bursts[0].origin.y == 2.0f && f.bursts[0].direction.z == 1.0f);
  CHECK(f.bursts[1].age == 10 && f.bursts[1].libraryRandomBefore == 22 && f.bursts[1].origin.x == 4.0f && f.bursts[1].direction.x == 1.0f);
}

void testFog() {
  auto state = makeState(2);
  sim::DrawSelection selection;
  TestAdapter adapter(setupOf(0, 0));
  const view::FogFacts none = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value.fog;
  CHECK(none.nearDistance == 0.0f && none.farDistance == 0.0f);
  selection.fog.nearWord = 600;
  selection.fog.farWord = 12000;
  selection.fog.colour = {255, 51, 0, 128};
  const view::FogFacts fog = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value.fog;
  CHECK(fog.nearDistance == 600.0f && fog.farDistance == 12000.0f);
  CHECK(fog.rampStart == 12000.0f - (12000.0f - 600.0f) * 530.0f / 600.0f && none.rampStart == 0.0f);   // the camera's focal 530: e = 600, the ramp starts at 1,930 (docs/behaviour/course-draw-passes.md 5.2)
  CHECK(fog.colour.red == 1.0f && fog.colour.green == 51.0f / 255.0f && fog.colour.blue == 0.0f);
}

// The billboards' weight is the camera's heading against the course's angle (`sim::billboardWeight`), with the course's own words; a default adapter has no course angle and a weight of 0.
void testBillboardWeight() {
  auto state = makeState(2);
  sim::CameraState heading = camera();
  heading.angles.y = 4.452f + 1.0f;
  const sim::BillboardTint tint{.fullTurn = 6.2831855f, .halfTurn = 3.1415927f, .courseAngle = 4.452f};
  TestAdapter adapter(setupWith(0, [&](host::ViewAdapterSetup& s) { s.billboard = tint; }));
  CHECK(updated(adapter, *state, data(), *viewOf(heading, sim::DrawSelection{}), sim::Events{})->value.billboard.weight == 1.0f / 3.1415927f);
  TestAdapter plain(setupOf(0, 0));
  CHECK(updated(plain, *state, data(), *viewOf(heading, sim::DrawSelection{}), sim::Events{})->value.billboard.weight == 0.0f);
}

// The reflection facts are the selection's, for the cars handed to the car pass while the camera has a pose; any other car has mode 0.
void testReflection() {
  auto state = makeState(3);
  sim::DrawSelection selection;
  TestAdapter adapter(setupOf(0, 0));
  selection.posed = true;
  selection.handedToCarPass[1] = true;
  selection.reflection[1] = {.mode = 2, .fade = 77, .angle = 0.25f, .heading = 0x8A0, .uOffset = 0x1234, .decal = true};
  selection.reflection[2] = {.mode = 1, .fade = 128};   // not handed over: not carried
  const view::ViewFacts facts = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value;
  const view::ReflectionFacts& r = facts.cars[1].reflection;
  CHECK(r.mode == view::ReflectionMode::Open && r.fade == 77 && r.angle == 0.25f && r.vOffset == 0x8A0 && r.uOffset == 0x1234 && r.decal);
  selection.reflection[1].mode = 3;   // the course's table holds mode 3 (D1104, D1133): its own value (the open road's map with the third strip picture), never the cinematic's Sky
  CHECK(updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value.cars[1].reflection.mode == view::ReflectionMode::OpenThird);
  selection.reflection[1].mode = 4;   // past the table (the loader refuses such a row): the tick is refused, not cast to a mode of the contract (D1104)
  const auto refused = updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{});
  CHECK(!refused->ok() && refused->error.find("reflection mode 4") != std::string::npos);
  selection.reflection[1].mode = 2;
  CHECK(facts.cars[0].reflection.mode == view::ReflectionMode::None && facts.cars[2].reflection.mode == view::ReflectionMode::None && facts.cars[2].reflection.fade == 0);
  selection.posed = false;   // no camera pose: the intro's view, nothing is reflected
  CHECK(updated(adapter, *state, data(), *viewOf(camera(), selection), sim::Events{})->value.cars[1].reflection.mode == view::ReflectionMode::None);
}

}  // namespace

// The props' lit state is the view run's start signal, and the direction word is the race's.
void testPropFacts() {
  const auto state = makeState(1);
  TestAdapter adapter(setupOf(5, 0));
  sim::StartSignal signal;
  signal.redFade = 0x66;
  signal.greenFade = 0x1A;
  signal.yellowFade = 0x33;
  signal.message = 9;
  signal.sign = 0x10;
  const view::PropFacts forward = updated(adapter, *state, data(), *viewOf(camera(), sim::DrawSelection{}, signal), sim::Events{})->value.props;
  CHECK(forward.redFade == 0x66 && forward.greenFade == 0x1A && forward.yellowFade == 0x33 && forward.message == 9 && forward.sign == 0x10 && !forward.reverse);
  state->race.reverse = 1;
  const view::PropFacts set = updated(adapter, *state, data(), *viewOf(camera(), sim::DrawSelection{}, signal), sim::Events{})->value.props;
  CHECK(set.reverse);
}

// The animated props' pictures (D65, D170): a tick whose counter is n carries the choice of n itself (measured on the oracle's GS stream of r4: the upload is in the stream ahead of the draws that read it, and the
// icon's pixels equal the oracle's with n and are 27 off with n - 1: BASELINES K3b B4), in each view of a two-player race alike; the free run and the silence word show the defaults.
void testAnimatedPictures() {
  const auto state = makeState(2);
  state->race.playerCount = 1;
  state->race.raceMode = 0;
  state->race.silence = 0;
  state->race.trackChoice = 6;
  TestAdapter adapter(setupOf(5, 0));
  const auto shown = [&](std::int32_t counter) {
    sim::StartSignal signal;
    signal.counter = counter;
    return updated(adapter, *state, data(), *viewOf(camera(), sim::DrawSelection{}, signal), sim::Events{})->value.props;
  };
  CHECK(shown(1).smallFrame == 1 && shown(1).bigPicture == 7);                  // the first tick: counter 1, frame 1, track 6's board
  CHECK(shown(7).smallFrame == 1 && shown(8).smallFrame == 2 && shown(9).smallFrame == 2);   // the frame changes in the tick whose counter is 8
  CHECK(shown(64).smallFrame == 1 && shown(63).smallFrame == 8);                // and wraps after eight frames
  state->race.raceMode = kamata::core::word(kamata::core::RaceMode::FreeRun);
  CHECK(shown(30).smallFrame == 0 && shown(30).bigPicture == 0);
  state->race.raceMode = 0;
  state->race.silence = 1;
  CHECK(shown(30).smallFrame == 0 && shown(30).bigPicture == 0);
  state->race.silence = 0;

  // Two players: both views carry the tick's choice, so the views still hold one scene.
  state->race.raceMode = kamata::core::word(kamata::core::RaceMode::TwoPlayers);
  state->race.playerCount = 2;
  state->race.gameMode = 3;
  state->race.playerList[0] = sim::poolCarRef(0);
  state->race.playerList[1] = sim::poolCarRef(1);
  sim::StartSignal signal;
  signal.counter = 8;   // frame 2 in both views
  auto run = viewOf(camera(), sim::DrawSelection{}, signal);
  run->second.camera = camera();
  TestAdapter twoAdapter(setupOf(5, 0));
  const UpdatedFrame frame = updatedFrame(twoAdapter, *state, data(), *run, sim::Events{});
  CHECK(frame.status.ok() && frame.frame->viewCount == 2 && view::sameScene(*frame.frame));
  CHECK(frame.frame->views[0].props.smallFrame == 2 && frame.frame->views[1].props.smallFrame == 2 && frame.frame->views[0].props.bigPicture == 7 && frame.frame->views[1].props.bigPicture == 7);
}

int main() {
  testFactsEqualState();
  testPropFacts();
  testAnimatedPictures();
  testFrameShape();
  testRepeatFrameRefused();
  testTwoViews();
  testHandWorkedFrameOfCarZero();
  testCameraFacts();
  testSpinStepOverTheWrap();
  testCuts();
  testCarCountRisesAndIsRefused();
  testSameStatesSameFacts();
  testCourseBlocks();
  testViewChoices();
  testViewChoicesEdges();
  testCarLight();
  testScenery();
  testSceneryLoopCut();
  testScenerySteppedJump();
  testHudFold();
  testMessageClock();
  testStartClock();
  testHudShown();
  testPlayerRefOutsidePool();
  testDuelAndSectionFacts();
  testFog();
  testParticles();
  testSparks();
  testBillboardWeight();
  testReflection();
  testCull();
  if (g_failures == 0) std::printf("view adapter tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
