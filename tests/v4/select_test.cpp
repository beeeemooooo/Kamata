// The draw selection's stages (src/sim/draw_select*, docs/behaviour/draw-select.md) on hand-worked values: the section and octant of a node and a heading, the list's counts by the
// view's detail word and their clamp, which cars the draw hands to the car pass and so which cars get particles, the step over the simulation's records, the refusals, the grant
// and the hash. The bit-exact checks against the generated functions and the oracle are select_v0 and select_lockstep (they need Fukami, the oracle and the disc).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "check.h"
#include "core/angle.h"
#include "core/race_mode.h"
#include "sim/body_matrix.h"
#include "sim/car_draw_frames.h"
#include "sim/cars_by_ref.h"
#include "sim/draw_select.h"
#include "sim/draw_select_course.h"
#include "sim/draw_select_hash.h"
#include "sim/draw_select_light.h"
#include "sim/draw_select_particles.h"
#include "sim/draw_select_step.h"
#include "sim/view_projection.h"
#include "sim/race_run.h"

using namespace kamata;

int g_failures = 0;

namespace {

template <class F>
bool throwsFault(F&& f) {
  try {
    f();
  } catch (const sim::SimFault&) {
    return true;
  }
  return false;
}

sim::DrawConstants constants() { return {6.2831855f, 0.7853982f}; }

void testSlot() {
  const sim::DrawConstants c = constants();
  // The section is the node over 20; the octant is the heading over an eighth of a turn, rounded to the nearest.
  CHECK(sim::sectionAndOctant(c, 162, 0.0f).section == 8 && sim::sectionAndOctant(c, 162, 0.0f).octant == 0);
  CHECK(sim::sectionAndOctant(c, 19, 0.0f).section == 0 && sim::sectionAndOctant(c, 20, 0.0f).section == 1);
  CHECK(sim::sectionAndOctant(c, 0, 0.39f).octant == 0);    // just under half an eighth
  CHECK(sim::sectionAndOctant(c, 0, 0.40f).octant == 1);    // just over
  CHECK(sim::sectionAndOctant(c, 0, 1.5707964f).octant == 2);
  CHECK(sim::sectionAndOctant(c, 0, 3.1415927f).octant == 4);
  CHECK(sim::sectionAndOctant(c, 0, 6.2831855f).octant == 0);   // a whole turn: eight eighths and a half, rounded, modulo 8
  CHECK(sim::sectionAndOctant(c, 0, -1.30934334f).octant == 6);   // a negative heading takes a turn first (the first heading of the owner's race)
  CHECK(sim::sectionAndOctant(c, 0, -0.1f).octant == 0);
  CHECK(sim::sectionAndOctant(c, 0, 6.2831855f + 0.7853982f).octant == 1);   // above 2 pi the heading turns once more round
  CHECK(sim::sectionAndOctant(c, 0, -8.0f).octant < 0);
  CHECK(throwsFault([&] { sim::sectionAndOctant(c, 0, 1.0e30f); }));
  // The node is taken into the ring first: shifted, wrapped.
  CHECK(sim::wrappedNode(162, 0, 1411) == 162 && sim::wrappedNode(1410, 5, 1411) == 4 && sim::wrappedNode(-1, 0, 1411) == 1410);
  CHECK(throwsFault([] { sim::wrappedNode(1, 0, 0); }));
}

sim::VisibilityList listOf(std::uint32_t count) {
  sim::VisibilityList list;
  list.count = count;
  for (std::uint32_t i = 0; i < count; ++i) list.blocks.push_back(static_cast<std::uint16_t>(1000 + i));
  list.countView1 = 3;
  list.countView23 = 5;
  list.nearOther = 2;
  list.nearView1 = 4;
  return list;
}

void testCounts() {
  const sim::VisibilityList list = listOf(10);
  const auto counts = [&](std::int32_t detail) {
    const sim::VisibleBlocks b = sim::copyVisibleBlocks(list, detail);
    return std::pair<std::uint32_t, std::uint32_t>(b.count, b.nearCount);
  };
  CHECK(counts(0) == std::make_pair(10u, 2u));   // the race's detail: the whole list, the near count `c`
  CHECK(counts(-1) == std::make_pair(10u, 2u));
  CHECK(counts(1) == std::make_pair(3u, 4u));    // `a` and `d`
  CHECK(counts(2) == std::make_pair(5u, 2u));    // `b` and `c`
  CHECK(counts(3) == std::make_pair(5u, 2u));
  CHECK(counts(4) == std::make_pair(10u, 2u));   // above 3 the whole list again
  CHECK(counts(9) == std::make_pair(10u, 2u));
  const sim::VisibleBlocks b = sim::copyVisibleBlocks(list, 0);
  CHECK(b.blocks[0] == 1000 && b.blocks[9] == 1009);
  // The clamp to 256, of the count and of the near count.
  sim::VisibilityList big = listOf(300);
  big.nearOther = 255;
  const sim::VisibleBlocks clamped = sim::copyVisibleBlocks(big, 0);
  CHECK(clamped.count == 256 && clamped.nearCount == 255 && clamped.blocks[255] == 1255);
  // A list whose count exceeds the blocks it holds is not data.
  sim::VisibilityList short1 = listOf(4);
  short1.count = 9;
  CHECK(throwsFault([&] { sim::copyVisibleBlocks(short1, 0); }));
}

void testHanded() {
  sim::ParticleViewInput in;
  in.gameMode = 1;
  in.viewer = 0;
  in.otherCount = 13;
  for (std::int32_t i = 0; i < 13; ++i) in.others[static_cast<std::size_t>(i)] = i + 1;
  auto count = [](const std::array<bool, sim::kMaxRaceCars>& h) {
    int n = 0;
    for (const bool b : h) n += b ? 1 : 0;
    return n;
  };
  // A race seen from the driver's seat: the viewer is lit alone, the other thirteen go to the car pass.
  auto h = sim::handedToCarPass(in);
  CHECK(!h[0] && count(h) == 13 && h[1] && h[13]);
  in.gameMode = 0;   // before the race every car is drawn, the viewer's too
  CHECK(count(sim::handedToCarPass(in)) == 14);
  in.gameMode = 2;
  in.cameraMode = 1;   // the chase camera sees the viewer's car: it goes to the car pass
  CHECK(sim::handedToCarPass(in)[0]);
  in.lookBackPose = true;   // looking back is the driver's seat's pose (the mode word's own camera is not the one drawn)
  CHECK(!sim::handedToCarPass(in)[0]);
  // A demo's cars: ten of them, the viewer none.
  sim::ParticleViewInput demo;
  demo.gameMode = 3;
  demo.otherCount = 10;
  for (std::int32_t i = 0; i < 10; ++i) demo.others[static_cast<std::size_t>(i)] = i;
  CHECK(count(sim::handedToCarPass(demo)) == 10);
  // Refusals: a car outside the pool, a viewer to hand over with no car, more cars than the pool holds.
  sim::ParticleViewInput bad = in;
  bad.others[0] = 14;
  CHECK(throwsFault([&] { sim::handedToCarPass(bad); }));
  bad = in;
  bad.gameMode = 0;
  bad.viewer = -1;
  CHECK(throwsFault([&] { sim::handedToCarPass(bad); }));
  bad = in;
  bad.otherCount = 15;
  CHECK(throwsFault([&] { sim::handedToCarPass(bad); }));
}

// The light of `nodes` nodes: record 0 to record 1 over the whole course, every station weighing nothing.
sim::LightData lightFor(std::uint32_t nodes) {
  sim::LightData light;
  light.directions.resize(2);
  light.colours.resize(2);
  light.runsA = {0, static_cast<std::uint8_t>(nodes)};
  light.runsB = {1, static_cast<std::uint8_t>(nodes)};
  for (auto& station : light.stations) station.assign((nodes + 1) / 2, 0);
  light.tintScale = {128.0f, 128.0f, 128.0f, 1.0f};
  light.nodeCount = nodes;
  return light;
}

// A fog of the one-player view: distances 600 and 12000, a sentinel at 65535 and keyframes at 1000 (colour 100, 50, 0), 500 (200, 50, 0) and 0 (200, 150, 255.5).
sim::FogData fogFixture() {
  sim::FogData fog;
  fog.nearWord = 600;
  fog.farWord = 12000;
  fog.keys = {{65535, {100.0f, 50.0f, 0.0f, 128.0f}}, {1000, {100.0f, 50.0f, 0.0f, 128.0f}}, {500, {200.0f, 50.0f, 0.0f, 128.0f}}, {0, {200.0f, 150.0f, 255.5f, 128.0f}}};
  return fog;
}

sim::DrawData twoSections() {
  sim::DrawData data;
  data.constants = constants();
  for (std::uint32_t section = 0; section < 2; ++section)
    for (std::uint32_t octant = 0; octant < sim::kVisibilityOctants; ++octant) {
      sim::VisibilityList list;
      list.count = 3;
      list.blocks = {static_cast<std::uint16_t>(100 * section + octant), 7, 8};
      list.nearOther = 1;
      data.visibility.push_back(list);
    }
  return data;
}

void testSelectBlocks() {
  const sim::DrawData data = twoSections();
  const sim::VisibleBlocks a = sim::selectBlocks(data, 25, 40, 1.5707964f, 0);
  CHECK(a.count == 3 && a.nearCount == 1 && a.blocks[0] == 102);   // node 25 is section 1, the quarter turn octant 2
  CHECK(sim::selectBlocks(data, 5, 40, 0.0f, 0).blocks[0] == 0);
  CHECK(sim::selectBlocks(data, 45, 40, 0.0f, 0).blocks[0] == 0);   // 45 wraps to 5
  CHECK(throwsFault([&] { sim::selectBlocks(data, 399, 400, 0.0f, 0); }));
  CHECK(sim::wrappedNode(1547, -311, 2000) == 1236 && sim::wrappedNode(100, -311, 2000) == 1789);   // the demo's course shifts the node by -311 (D543); the ring wraps below 0
   // section 19 of a course whose lists cover two
}

std::unique_ptr<sim::SimState> raceState() {
  auto state = std::make_unique<sim::SimState>();
  sim::Race& race = state->race;
  race.gameMode = 1;
  race.carCount = 14;
  race.playerCount = 1;
  race.computerCount = 13;
  race.playerList[0] = sim::poolCarRef(0);
  for (std::size_t i = 0; i < 13; ++i) race.computerList[i] = sim::poolCarRef(i + 1);
  state->cars[0].node = 25;
  return state;
}

void testStep() {
  auto state = raceState();
  auto simData = std::make_unique<sim::SimData>();
  simData->atanTable.assign(16384, 0.0f);   // the aim and the shadow of the draw frames read the game's table
  simData->course.nodes.resize(40);
  const sim::SimData& course = *simData;
  sim::DrawData draw = twoSections();
  draw.light = lightFor(40);
  draw.fog = fogFixture();
  draw.reflection = {{{-100.0f, 4000.0f, 2}}, std::vector<std::uint32_t>(8, 0)};   // one row of the open road's mode for every surface word
  simData->course.segments.resize(40);
  sim::CameraState camera;
  camera.posed = true;
  camera.angles = {0.0f, 1.5707964f, 0.0f, 1.0f};
  sim::DrawSelection selection;
  sim::stepDrawSelection(selection, *state, course, sim::carDrawFrames(*state, course, 0), draw, camera);
  CHECK(selection.posed && selection.blocks.count == 3 && selection.blocks.blocks[0] == 102 && selection.blocks.nearCount == 1);
  CHECK(!selection.handedToCarPass[0] && selection.handedToCarPass[1] && selection.handedToCarPass[13]);
  // The grant sets the permission of the handed cars and leaves the others as the update left them.
  state->cars[0].particlesAllowed = 7;
  sim::grantParticles(*state, selection);
  CHECK(state->cars[0].particlesAllowed == 7 && state->cars[1].particlesAllowed == 1 && state->cars[13].particlesAllowed == 1);
  // Before the camera has a pose (the intro's), no blocks are chosen but the cars are handed over.
  sim::CameraState unposed;
  sim::DrawSelection intro;
  state->race.gameMode = 0;
  sim::stepDrawSelection(intro, *state, course, sim::carDrawFrames(*state, course, 0), draw, unposed);
  CHECK(!intro.posed && intro.blocks.count == 0 && intro.handedToCarPass[0]);
  // A camera that loses its pose clears the blocks of the tick before: the result is a function of this tick.
  sim::DrawSelection lost = selection;
  state->race.gameMode = 1;
  sim::stepDrawSelection(lost, *state, course, sim::carDrawFrames(*state, course, 0), draw, unposed);
  CHECK(!lost.posed && lost.blocks.count == 0 && lost.blocks.nearCount == 0);
  CHECK(selection.viewer == 0 && selection.lit[0] && selection.lit[13] && !selection.lit.empty());
  // A light file that covers another number of nodes than the course, and one that is missing, are refused by name.
  sim::DrawData other = draw;
  other.light = lightFor(30);
  CHECK(throwsFault([&] { sim::stepDrawSelection(lost, *state, course, sim::carDrawFrames(*state, course, 0), other, camera); }));
  other.light = sim::LightData{};
  CHECK(throwsFault([&] { sim::stepDrawSelection(lost, *state, course, sim::carDrawFrames(*state, course, 0), other, camera); }));
  // The fog is set from the viewer's node (25 of 40: t = 25 / 500 of the way from the keyframe at 500 to the one at 0) every tick of a viewed race; draw data with no fog is refused by name.
  CHECK(selection.fog.nearWord == 600 && selection.fog.farWord == 12000 && selection.fog.colour[0] == 200 && selection.fog.colour[1] == 145 && selection.fog.colour[2] == 242);
  CHECK(intro.fog.colour == selection.fog.colour);   // the unposed camera changes nothing of it
  other = draw;
  other.fog = sim::FogData{};
  CHECK(throwsFault([&] { sim::stepDrawSelection(lost, *state, course, sim::carDrawFrames(*state, course, 0), other, camera); }));
  // No draw data: a named refusal.
  CHECK(throwsFault([&] { sim::stepDrawSelection(lost, *state, course, sim::carDrawFrames(*state, course, 0), sim::DrawData{}, camera); }));
  // A refusal leaves the selection as it was.
  state->race.gameMode = 1;
  const std::uint64_t before = sim::hashDrawSelection(selection);
  state->race.raceMode = kamata::core::word(kamata::core::RaceMode::TwoPlayers);
  CHECK(throwsFault([&] { sim::stepDrawSelection(selection, *state, course, sim::carDrawFrames(*state, course, 0), draw, camera); }));
  state->race.raceMode = 0;
  state->race.silence = 1;
  CHECK(throwsFault([&] { sim::stepDrawSelection(selection, *state, course, sim::carDrawFrames(*state, course, 0), draw, camera); }));
  state->race.silence = 0;
  state->race.playerList[0] = 0;
  CHECK(throwsFault([&] { sim::stepDrawSelection(selection, *state, course, sim::carDrawFrames(*state, course, 0), draw, camera); }));
  CHECK(sim::hashDrawSelection(selection) == before);
}

// The demo's draw (stepDemoDrawSelection, docs/behaviour/flow.md 5.4): the viewer is the followed car, every car of the race's list is lit, the followed car goes to the car pass only while a shot makes the picture, the
// level-of-detail row is 4 for the followed car and 5 for the others then and 0 otherwise, and the viewer's trail slot is not refreshed.
void testDemoStep() {
  auto state = std::make_unique<sim::SimState>();
  sim::Race& race = state->race;
  race.raceMode = kamata::core::word(kamata::core::RaceMode::Demo);
  race.silence = 1;
  race.gameMode = 2;
  race.carCount = 10;
  for (std::size_t i = 0; i < 10; ++i) race.allCars[i] = sim::poolCarRef(9 - i);   // the list's order is not the pool's
  for (std::size_t i = 0; i < 14; ++i) state->cars[i].node = 25;
  auto simData = std::make_unique<sim::SimData>();
  simData->atanTable.assign(16384, 0.0f);   // the aim and the shadow of the draw frames read the game's table
  simData->course.nodes.resize(40);
  simData->course.segments.resize(40);
  sim::DrawData draw = twoSections();
  draw.light = lightFor(40);
  draw.fog = fogFixture();
  draw.reflection = {{{-100.0f, 4000.0f, 2}}, std::vector<std::uint32_t>(8, 0)};
  sim::CameraState camera;
  camera.posed = true;
  camera.hasOwnNode = true;
  camera.ownNode = 5;
  camera.angles = {0.0f, 0.0f, 0.0f, 1.0f};
  camera.focal = 530.0f;
  for (std::size_t i = 0; i < 14; ++i) {   // every car is a small box straight ahead of the camera, inside the window
    state->cars[i].bodyPosition = {0.0f, 0.0f, 800.0f, 16.0f};
    sim::CarModel& model = simData->carModels[i];
    model.sideFirst = -1.0f;
    model.sideSecond = 1.0f;
    model.roofHeight = 1.0f;
    model.cornerHeight = -1.0f;
    model.reachRear = -1.0f;
    model.reachFront = 1.0f;
  }
  camera.worldToView = core::identity();
  camera.nearDistance = 1.0f;
  camera.farDistance = 65535.0f;
  sim::DrawSelection shot;
  sim::stepDemoDrawSelection(shot, *state, *simData, sim::carDrawFrames(*state, *simData, 0), draw, camera, {3, true});
  CHECK(shot.viewer == 3 && shot.refreshesViewer == false && shot.blocks.blocks[0] == 0);   // the camera's node 5 (section 0), not the car's 25
  CHECK(shot.handedOrder.count == 10 && shot.handedToCarPass[3] && shot.handedOrder.cars[0] == 9 && shot.handedOrder.cars[9] == 0);   // the list's order
  for (std::size_t i = 0; i < 10; ++i) CHECK(shot.lit[i]);
  CHECK(!shot.lit[10]);
  sim::DrawSelection race_camera;
  sim::stepDemoDrawSelection(race_camera, *state, *simData, sim::carDrawFrames(*state, *simData, 0), draw, camera, {3, false});
  CHECK(race_camera.handedOrder.count == 9 && !race_camera.handedToCarPass[3] && race_camera.handedToCarPass[4] && race_camera.lit[3]);
  // A race's selection asks for the viewer's refresh, and refuses the demo's state.
  auto raced = raceState();
  sim::DrawSelection plain;
  sim::stepDrawSelection(plain, *raced, *simData, sim::carDrawFrames(*raced, *simData, 0), draw, camera);
  CHECK(plain.refreshesViewer);
  CHECK(throwsFault([&] { sim::stepDrawSelection(plain, *state, *simData, sim::carDrawFrames(*state, *simData, 0), draw, camera); }));
  // The level-of-detail row: with the cull distance of one row alone beyond reach, a car that is drawn says which row it was given (tooFar for any other).
  const auto drawnWithOnly = [&](std::size_t row, bool shotMakes, std::size_t car) {
    sim::DrawData d = draw;
    for (sim::LodRow& r : d.cull.lodRows) r.cullDistance = -1.0e9f;
    d.cull.lodRows[row].cullDistance = 1.0e9f;
    d.cull.projectionYScale = 0.46f;
    d.cull.projectionDepthMax = 16777215.0f;
    sim::DrawSelection s;
    sim::stepDemoDrawSelection(s, *state, *simData, sim::carDrawFrames(*state, *simData, 0), d, camera, {3, shotMakes});
    return s.cars[car].drawn;
  };
  CHECK(drawnWithOnly(4, true, 3) && !drawnWithOnly(5, true, 3) && !drawnWithOnly(0, true, 3));
  CHECK(drawnWithOnly(5, true, 4) && !drawnWithOnly(4, true, 4));
  CHECK(drawnWithOnly(0, false, 4) && !drawnWithOnly(5, false, 4));
}

// `stepView` over a hand-made race: the camera gets its pose, the selection its blocks, the computer cars their permission and the viewer none; a press of the view button is
// refused by the camera (the chase camera is not ported) before the selection and the grant; a demo or a replay (`silence`) is left unviewed.
void testStepView() {
  auto state = raceState();
  auto data = std::make_unique<sim::SimData>();
  data->atanTable.assign(16384, 0.0f);   // the aim and the shadow of the draw frames read the game's table
  data->course.nodes.resize(40);
  data->constants.positionScale = 16.0f;
  state->race.raceMode = 0;
  state->race.silence = 0;
  state->race.allCars[0] = sim::poolCarRef(0);
  state->cars[0].angles = {0.0f, 1.5707964f, 0.0f, 1.0f};
  state->race.computerCount = 3;
  sim::ViewData view;
  view.camera.focal = 530.0f;
  view.camera.driverDrop = 0.35f;
  view.camera.projectionYScale = 0.46f;
  view.camera.farDistance = 65535.0f;
  view.draw = twoSections();
  view.draw.light = lightFor(40);
  view.draw.fog = fogFixture();
  view.draw.reflection = {{{-100.0f, 4000.0f, 2}}, std::vector<std::uint32_t>(8, 0)};
  data->course.segments.resize(40);
  sim::ViewRun run;
  run.carFrames = sim::carDrawFrames(*state, *data, 0);   // the tick's frames are made by the caller of `stepView`
  sim::stepView(*state, *data, view, run, std::nullopt);
  CHECK(run.camera.posed && run.selection.posed && run.selection.blocks.count == 3);
  CHECK(state->cars[0].particlesAllowed == 0 && state->cars[1].particlesAllowed == 1 && state->cars[3].particlesAllowed == 1 && state->cars[4].particlesAllowed == 0);
  // The view button: the camera moves to the chase camera, which is refused; nothing after it ran.
  state->words.padExtras[0] = 1;
  state->cars[1].particlesAllowed = 0;
  run.carFrames = sim::carDrawFrames(*state, *data, run.carFrames.serial);
  CHECK(throwsFault([&] { sim::stepView(*state, *data, view, run, std::nullopt); }));
  CHECK(state->cars[1].particlesAllowed == 0);
  // A demo or a replay: unviewed.
  state->words.padExtras[0] = 0;
  state->race.silence = 1;
  sim::ViewRun unviewed;
  unviewed.carFrames = sim::carDrawFrames(*state, *data, 0);
  sim::stepView(*state, *data, view, unviewed, std::nullopt);
  CHECK(!unviewed.camera.posed && !unviewed.selection.posed && state->cars[1].particlesAllowed == 0);
  // The race before its countdown has the flyover's camera, which poses from the tick's clock step: a tick whose events hold none is refused, and nothing moves.
  state->race.silence = 0;
  state->race.gameMode = 0;
  sim::ViewRun flyover;
  flyover.carFrames = sim::carDrawFrames(*state, *data, 0);   // the tick's frames are made by the caller of `stepView`
  CHECK(throwsFault([&] { sim::stepView(*state, *data, view, flyover, std::nullopt); }));
  CHECK(!flyover.camera.posed && !flyover.camera.hasOwnNode);
}

// The light of a car (0x22AC88) on hand-worked tables: two records of each table, the two run tables pick them, the station weights by the lateral position blend them.
sim::LightData twoRecords() {
  sim::LightData light;
  core::Mat4 zero{}, tens{};
  for (core::Vec4& row : tens.row) row = {10.0f, 10.0f, 10.0f, 10.0f};
  light.directions = {zero, tens};
  light.colours = {zero, tens};
  light.runsA = {0, 4};   // every node of four starts from record 0
  light.runsB = {1, 4};   // and ends in record 1
  light.tintScale = {128.0f, 128.0f, 128.0f, 1.0f};
  light.nodeCount = 4;
  for (std::size_t station = 0; station < 5; ++station) {
    const std::uint8_t nibble = static_cast<std::uint8_t>(station * 3);   // the weight of station s is 3 s / 15
    light.stations[station] = {static_cast<std::uint8_t>(nibble | nibble << 4), static_cast<std::uint8_t>(nibble | nibble << 4)};
  }
  return light;
}

void testLight() {
  const sim::LightData light = twoRecords();
  const auto x = [&](float across, float fraction = 0.5f) { return sim::carLight(light, 1, across, fraction).directions.row[0].x; };
  const auto near = [](float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; };
  CHECK(near(x(-0.75f), 1.0f));    // t = -1.5: stations 0 and 1, t + 2 = 0.5: weights 0 and 0.2 give 0.1 of the way from record 0 to record 1 (10)
  CHECK(near(x(-0.25f), 3.0f));    // t = -0.5: stations 1 and 2, t + 1 = 0.5: 0.2 and 0.4 give 0.3
  CHECK(near(x(0.3f), 5.2f));      // t = 0.6: stations 2 and 3: 0.4 and 0.6 give 0.52
  CHECK(near(x(0.9f), 7.6f));      // t = 1.8: stations 3 and 4, t - 1 = 0.8: 0.6 and 0.8 give 0.76
  // The weights are the same at every node here, so the car's own blend between the node and the next changes nothing.
  CHECK(x(0.3f, 0.0f) == x(0.3f, 1.0f));
  // The tint: the colours' fourth row plus its first rows scaled by what the directions' fourth row has over their second, held at 1, times the scale, cut.
  sim::LightData tinted = twoRecords();
  core::Mat4 d{}, c{};
  d.row[3] = {0.25f, 0.5f, 1.0f, 0.0f};
  c.row[3] = {0.1f, 0.2f, 0.3f, 1.0f};
  c.row[0].x = 0.4f;
  c.row[1].y = 0.4f;
  c.row[2].z = 0.4f;
  const auto tint = sim::light_detail::tintOf(d, c, tinted.tintScale);
  CHECK(tint[0] == 25 && tint[1] == 51 && tint[2] == 89 && tint[3] == 1);
  // A node past the course, a run table that ends early and a missing record are the original's reads past its tables: refused.
  CHECK(throwsFault([&] { sim::carLight(light, 4, 0.0f, 0.0f); }));
  sim::LightData shortRuns = light;
  shortRuns.runsA = {0, 2};
  CHECK(throwsFault([&] { sim::carLight(shortRuns, 3, 0.0f, 0.0f); }));
  sim::LightData noRecord = light;
  noRecord.directions.resize(1);
  CHECK(throwsFault([&] { sim::carLight(noRecord, 1, 0.0f, 0.0f); }));
}

// The depth the course's fog byte leaves 255 (`sim::fogRampStart`, docs/behaviour/course-draw-passes.md 5.2): `e = trunc(near + (focal - 530))` held to `0 .. far - 10`, and `far - (far - e) focal / e`.
void testFogRampStart() {
  sim::Fog fog;
  fog.nearWord = 600;
  fog.farWord = 12000;
  // The stock focal length 530: e = 600, the ramp starts at 12000 - 11400 x 530 / 600 = 1930 (the capture of field 4806: F = 255 there, 0 at 12000).
  CHECK(sim::fogRampStart(fog, 530.0f) == 1930.0f);
  // A focal length that is not a whole number: the sum 600 + 592.7 = 1192.7 is cut to 1192 before e is used (the focal length itself is not), so e is the same for 1122.7 and 1122.0 but the ramp differs through the focal length: compare with the closed form.
  CHECK(sim::fogRampStart(fog, 1122.7f) == 12000.0f - (12000.0f - 1192.0f) * 1122.7f / 1192.0f);
  CHECK(sim::fogRampStart(fog, 1122.0f) == 12000.0f - (12000.0f - 1192.0f) * 1122.0f / 1192.0f);
  // A sum above `far - 10` is held to it: the ramp starts at far - 10 x focal / (far - 10), a little below far.
  CHECK(sim::fogRampStart(fog, 100000.0f) == 12000.0f - 10.0f * 100000.0f / 11990.0f);
  // A sum at or below 0 (no stored course or camera has one) and unfilled fog words: no ramp width, the far distance, and 0.
  sim::Fog none = fog;
  none.nearWord = 0;
  CHECK(sim::fogRampStart(none, 100.0f) == 12000.0f);   // 0 + (100 - 530) is below 0: e is held to 0
  CHECK(sim::fogRampStart(sim::Fog{}, 530.0f) == 0.0f);
  // F is 255 at the ramp start and 0 at far, for the game's A and K (the vertex's clip w is the depth over the focal length).
  const float focal = 1500.0f, e = 600.0f + 1500.0f - 530.0f, far = 12000.0f;
  const float a = -255.0f * e / (far - e), k = 255.0f * far * e / ((far - e) * focal);
  const float start = sim::fogRampStart(fog, focal);
  CHECK(std::fabs(k + a * (start / focal) - 255.0f) < 0.01f && std::fabs(k + a * (far / focal)) < 0.01f);
}

void testFog() {
  const sim::FogData fog = fogFixture();
  // Between the keyframes at 1000 and 500: node 750 is half of the way, so the colour is the two keyframes' mean (a lane that is not a whole number is cut towards zero: 255.5 gives 255).
  sim::Fog at = sim::fogAt(fog, 750, 2000);
  CHECK(at.nearWord == 600 && at.farWord == 12000 && at.colour[0] == 150 && at.colour[1] == 50 && at.colour[2] == 0 && at.colour[3] == 128);
  // The weights are the previous keyframe's `t` and this one's `1 - t`: a quarter of the way from 500 to 0 (node 125) is a quarter of the previous colour and three quarters of this one.
  at = sim::fogAt(fog, 125, 2000);
  CHECK(at.colour[0] == 200 && at.colour[1] == 125 && at.colour[2] == 191);   // 50 x 0.25 + 150 x 0.75 = 125; 0 x 0.25 + 255.5 x 0.75 = 191.625
  // A node on a key takes that key's colour (t = 0 for the key it is on: the previous keyframe's weight is 0).
  at = sim::fogAt(fog, 500, 2000);
  CHECK(at.colour[0] == 200 && at.colour[1] == 50);
  // Past the first key the previous record is the sentinel: its colour is the first keyframe's here, so the colour is that, but the blend is made in float all the same, and the
  // original's output is the truncation of that blend: 170 x t + 170 x (1 - t) is 169.99998 at node 1446 of a sentinel at 65535 and a first key at 1437 (the observed flip).
  sim::FogData flat = fog;
  flat.keys = {{65535, {170.0f, 0.0f, 0.0f, 0.0f}}, {1437, {170.0f, 0.0f, 0.0f, 0.0f}}, {0, {170.0f, 0.0f, 0.0f, 0.0f}}};
  CHECK(sim::fogAt(flat, 1446, 3000).colour[0] == 169 && sim::fogAt(flat, 1437, 3000).colour[0] == 170);
  // The node is held to the course: below 0 is node 0 and past the end is the last node.
  CHECK(sim::fogAt(fog, -50, 2000).colour[2] == 255);
  CHECK(sim::fogAt(fog, 99999, 2000).colour[0] == 100);   // node 1999, past the first key at 1000: the blend of the sentinel and the first keyframe (both 100: 100 here)
  CHECK(sim::fogAt(fog, 99999, 800).colour[0] == 140);    // node 799, between the keys 1000 and 500: t = 299 / 500, 100 x 0.598 + 200 x 0.402 = 140.2
  // Refusals: no nodes, no keyframes, keyframes that end above the node.
  CHECK(throwsFault([&] { sim::fogAt(fog, 0, 0); }));
  CHECK(throwsFault([&] { sim::fogAt(sim::FogData{}, 0, 10); }));
  sim::FogData high = fog;
  high.keys = {{65535, {}}, {1000, {}}, {900, {}}};
  CHECK(throwsFault([&] { sim::fogAt(high, 5, 20); }));
}

// 0x220A90 on hand-worked words: focal 1, scales 1 and 2, no centre, depths 0 to 1, near 1 and far 3: the third row's z is (-near x depthMax + far x depthMin) / (far - near) = -0.5 and the
// fourth row's is far x near x (depthMax - depthMin) / (far - near) = 1.5, each over the focal length.
void testProjection() {
  sim::Projection p;
  p.focal = 1.0f;
  p.xScale = 1.0f;
  p.yScale = 2.0f;
  p.depthMin = 0.0f;
  p.depthMax = 1.0f;
  p.nearDistance = 1.0f;
  p.farDistance = 3.0f;
  const core::Mat4 m = sim::viewToScreen(p);
  CHECK(m.row[0].x == 1.0f && m.row[1].y == 2.0f && m.row[2].z == -0.5f && m.row[2].w == 1.0f && m.row[3].z == 1.5f && m.row[2].x == 0.0f && m.row[3].w == 0.0f);
  p.focal = 4.0f;
  p.centreX = 2048.0f;
  CHECK(sim::viewToScreen(p).row[2].x == 512.0f && sim::viewToScreen(p).row[3].z == 0.375f && sim::viewToScreen(p).row[2].w == 0.25f);
  // The world-to-screen matrix puts the world-to-view one first: a point is moved by the view and then projected.
  core::Mat4 view = core::identity();
  view.row[3] = {0.0f, 0.0f, 2.0f, 1.0f};
  const core::Vec4 point = core::transform(sim::worldToScreen(view, sim::viewToScreen(p)), {0.0f, 0.0f, 1.0f, 1.0f});
  const core::Vec4 stepwise = core::transform(sim::viewToScreen(p), core::transform(view, {0.0f, 0.0f, 1.0f, 1.0f}));
  CHECK(point.x == stepwise.x && point.y == stepwise.y && point.z == stepwise.z && point.w == stepwise.w);
}

// 0x226EB0 on a projection made by hand: x and y get 2048 times the depth added and w is the depth, so a point in front lands at 2048 + x / z (in 16.4 fixed point, inside the chip's window).
void testCarCull() {
  const core::Mat4 toScreen = {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {2048.0f, 2048.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 0.0f}}};
  const core::Mat4 view = core::identity();
  const sim::CarBounds box{{-1.0f, 1.0f}, {-1.0f, 1.0f}, {1.0f, 3.0f}};
  const sim::LodRow row{{0.0f, 0.52f, 0.75f, 1.8f}, 8.0f};
  const core::Mat4 here = core::identity();
  const auto through = [&](float depthZ, const core::Mat4& body, const core::Mat4& screen) { return sim::carCull({0.0f, 0.0f, depthZ, 16.0f}, body, box, screen, view, 10.0f, row); };
  const auto at = [&](float depthZ, const core::Mat4& body) { return through(depthZ, body, toScreen); };
  // In front, inside the window: drawn, and the level is the first row word above the depth (depth 5 / 10 = 0.5: 0.52 is the first word, level 1), zero words skipped.
  const sim::CarCull near = at(5.0f, here);
  CHECK(near.drawn && near.level == 1 && near.depth == 0.5f);
  CHECK(at(10.0f, here).level == 3 && at(30.0f, here).level == 4 && at(1.0f, here).level == 1);   // 1.0 is below 1.8 only; 3.0 is past every word
  CHECK(!at(90.0f, here).drawn && at(90.0f, here).depth == 1.0f);                                 // depth 9 is past the cull distance 8: not drawn, the trail bank is given 1.0
  // Off one side of the window: the body matrix's translation (in the matrix's row 3, taken whole) moves the box far to the left, right, top or bottom.
  for (int side = 0; side < 4; ++side) {
    core::Mat4 body = core::identity();
    (side < 2 ? body.row[3].x : body.row[3].y) = (side % 2 == 0 ? -100000.0f : 100000.0f);
    CHECK(!at(5.0f, body).drawn);
  }
  // With the game's own projection (the third lane of a corner is its depth over the view's depth, negative behind the eye): a box wholly behind the eye is hidden, and a corner behind the
  // eye counts as outside every side, so a box that straddles the eye is drawn while its front corners are in the window and hidden when they leave it.
  sim::Projection p;
  p.focal = 1.0f;
  p.xScale = p.yScale = 1.0f;
  p.centreX = p.centreY = 2048.0f;
  p.depthMin = 1.0f;
  p.depthMax = 16777215.0f;
  p.nearDistance = 1.0f;
  p.farDistance = 65535.0f;
  const core::Mat4 real = sim::worldToScreen(core::identity(), sim::viewToScreen(p));
  core::Mat4 behindEye = core::identity();
  behindEye.row[3].z = -100.0f;
  CHECK(through(5.0f, here, real).drawn && !through(5.0f, behindEye, real).drawn);
  const sim::CarBounds straddle{{-1.0f, 1.0f}, {-1.0f, 1.0f}, {-1.0f, 1.0f}};
  core::Mat4 frontBack = core::identity();
  CHECK(sim::carCull({0.0f, 0.0f, 5.0f, 16.0f}, frontBack, straddle, real, view, 10.0f, row).drawn);
  frontBack.row[3].x = -100000.0f;
  CHECK(!sim::carCull({0.0f, 0.0f, 5.0f, 16.0f}, frontBack, straddle, real, view, 10.0f, row).drawn);
}

// The matrix of the draw record: with no angles the car's position and the centre offset (negated, times 16, in the rows' own unit) make its translation.
void testBodyMatrix() {
  const core::Mat4 m = sim::bodyMatrix({0.0f, 0.0f, 0.0f, 1.0f}, {100.0f, 200.0f, 300.0f, 16.0f}, {0.0f, -0.3f, 1.0f, 1.0f}, 16.0f, 1.0f);
  CHECK(m.row[0].x == 1.0f && m.row[1].y == 1.0f && m.row[2].z == 1.0f && m.row[3].w == 1.0f);
  CHECK(m.row[3].x == 100.0f && m.row[3].y == 200.0f + 0.3f * 16.0f && m.row[3].z == 300.0f - 16.0f);
}

void testHash() {
  sim::DrawSelection a;
  a.blocks.count = 2;
  a.blocks.blocks[0] = 5;
  a.blocks.blocks[1] = 6;
  const std::uint64_t base = sim::hashDrawSelection(a);
  sim::DrawSelection b = a;
  b.blocks.blocks[1] = 7;
  CHECK(sim::hashDrawSelection(b) != base);
  b = a;
  b.blocks.nearCount = 1;
  CHECK(sim::hashDrawSelection(b) != base);
  b = a;
  b.handedToCarPass[3] = true;
  CHECK(sim::hashDrawSelection(b) != base);
  b = a;
  b.fog.colour[2] = 9;
  CHECK(sim::hashDrawSelection(b) != base);
  b = a;
  b.fog.farWord = 5;
  CHECK(sim::hashDrawSelection(b) != base);
  b = a;
  b.posed = true;
  CHECK(sim::hashDrawSelection(b) != base);
  b = a;
  b.blocks.blocks[5] = 9;   // past the count: not read
  CHECK(sim::hashDrawSelection(b) == base);
}

}  // namespace

int main() {
  testSlot();
  testCounts();
  testHanded();
  testSelectBlocks();
  testStep();
  testStepView();
  testDemoStep();
  testLight();
  testFog();
  testFogRampStart();
  testProjection();
  testCarCull();
  testBodyMatrix();
  testHash();
  if (g_failures == 0) std::printf("draw selection tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
