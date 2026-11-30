#include "sim/draw_select_step.h"

#include <cstddef>

#include "core/race_mode.h"
#include "sim/body_matrix.h"
#include "sim/car_build.h"
#include "sim/car_draw_frame.h"
#include "sim/cars_by_ref.h"
#include "sim/race_mode_rules.h"
#include "sim/view_projection.h"

namespace kamata::sim {
namespace {

// The view profile (0x218A7C, the word 0x333B80) picks a row of the table of levels of detail: 0 in the driver's view, 2 in the chase view; the demo's wrapper (0x2191F8) stores 4 for the followed car and 5 for
// the others while a shot makes the picture, 0 otherwise.
constexpr std::size_t kDriverProfile = 0, kChaseProfile = 2, kSplitProfile = 3, kDemoFollowedProfile = 4, kDemoOthersProfile = 5;   // 3: both halves of the two-player race (draw detail word 3, 0x218968)

std::int32_t viewedIndex(std::uint32_t ref, const char* what) { return static_cast<std::int32_t>(poolIndexChecked(ref, what)); }

// What a mode (a race, the demo) gives the selection core: the words the stages read, the cars handed to the car pass, the cars lit, each car's row of the level-of-detail table, and whether the viewer's trail slot is
// asked to refresh.
struct ModeInput {
  DrawSelectInput in;
  HandedCars handed;
  std::array<std::int32_t, kMaxRaceCars + 1> lit{};
  std::int32_t litCount = 0;
  std::array<std::size_t, kMaxRaceCars> lodRow{};
  std::int32_t viewer = -1;
  bool refreshesViewer = true;
  bool split = false;   // the two-player race's views: the split screen's fog columns
};

// The demo's selection has one view and no second player.
void checkDemoView(const Race& race) {
  if (raceModeOf(race) == core::RaceMode::TwoPlayers || race.playerCount > 1) throw SimFault("draw select: the demo's wrapper has one view and no second player");
}

// A race's view: view 0 always, view 1 only in the two-player race (two players).
void checkRaceView(const Race& race, std::int32_t view) {
  const bool two = raceModeOf(race) == core::RaceMode::TwoPlayers;
  if (view < 0 || view > 1 || (view == 1 && !two) || (two && race.playerCount != 2) || (!two && race.playerCount > 1)) throw SimFault("draw select: a view the race does not have (the mirror view of one player is not ported)");
}

// The words every mode reads the same way.
DrawSelectInput commonInput(const Course& course, const CameraState& camera, std::int32_t viewerNode) {
  DrawSelectInput in;
  in.viewerNode = camera.hasOwnNode ? camera.ownNode : viewerNode;   // the flyover and the demo stand at the node their camera was found at (0x241BB8)
  in.nodeCount = course.count();
  in.heading = camera.angles.y;
  return in;
}

// A race's view (0x218968): the viewer is the view's player's car, the cars lit besides it are the other player (the two-player race) and the computer list, and the level of detail is the view's profile.
ModeInput raceInput(const SimState& state, const Course& course, const CameraState& camera, std::int32_t view) {
  const Race& race = state.race;
  checkRaceView(race, view);
  const bool two = raceModeOf(race) == core::RaceMode::TwoPlayers;
  const bool splitting = two && race.gameMode != 0;   // the two views are on from the countdown: in the flyover the first pass is still the one picture's (layout 0)
  if (race.silence != 0) throw SimFault("draw select: the demo's and a replay's camera is not ported");
  const std::int32_t viewer = viewedIndex(race.playerList[static_cast<std::size_t>(view)], "draw select: the race's view follows no car of the pool");
  ModeInput m;
  m.viewer = viewer;
  m.in = commonInput(course, camera, static_cast<std::int32_t>(state.cars[static_cast<std::size_t>(viewer)].node));
  m.in.particles.gameMode = race.gameMode;
  m.in.particles.cameraMode = camera.mode;
  m.in.particles.lookBackPose = camera.lookBackPose;
  m.in.particles.viewer = viewer;
  if (race.computerCount < 0 || race.computerCount > kMaxRaceCars || static_cast<std::size_t>(race.computerCount) > std::size(race.computerList))
    throw SimFault("draw select: the race's computer list does not fit");
  // The cars handed over besides the viewer, in order: the other player (the two-player race: `0x201540(playerList[1 - view])` comes first), then the computer list.
  std::int32_t others = 0;
  if (two) m.in.particles.others[static_cast<std::size_t>(others++)] = viewedIndex(race.playerList[static_cast<std::size_t>(1 - view)], "draw select: the other player follows no car of the pool");
  if (race.computerCount + others > kMaxRaceCars) throw SimFault("draw select: the race's computer list and the other player do not fit");
  for (std::int32_t i = 0; i < race.computerCount; ++i)
    m.in.particles.others[static_cast<std::size_t>(others++)] = viewedIndex(race.computerList[static_cast<std::size_t>(i)], "draw select: the computer list names no car of the pool");
  m.in.particles.otherCount = others;
  m.handed = handedCarOrder(m.in.particles);
  m.lit[0] = viewer;   // the viewer first, then the other player and the computer cars
  m.litCount = 1;
  for (std::int32_t i = 0; i < others; ++i) m.lit[static_cast<std::size_t>(m.litCount++)] = m.in.particles.others[static_cast<std::size_t>(i)];
  m.lodRow.fill(splitting ? kSplitProfile : camera.mode == kDriverCamera ? kDriverProfile : kChaseProfile);
  m.refreshesViewer = true;
  m.split = splitting;
  if (splitting) m.in.detail = view == 0 ? 2 : 3;   // the layout id of the view (`0x220150`): the blocks' counts `0x21AF20` takes by it
  return m;
}

// The one-player race's rear-mirror view (`0x218968(1)`, docs/status/k8/playtest-4-race.md 3b; ours to switch on, `ViewRun::rearMirror`): the first view's cars and lights, the viewer not handed to the car pass (as in the
// view from the car: the mirror's camera mode 3 is not the handing's), the level of detail of the profile 1 and the blocks of the layout 1. PARKED (docs/status/k8/rear-mirror.md): the fog is the layout 0 row's (the layout 1 row's words are not loaded yet).
constexpr std::size_t kMirrorProfile = 1;
constexpr std::int32_t kMirrorLayout = 1;

ModeInput mirrorInput(const SimState& state, const Course& course, const CameraState& mirrorCamera) {
  if (raceModeOf(state.race) == core::RaceMode::TwoPlayers || state.race.playerCount > 1) throw SimFault("draw select: the rear mirror is the one-player race's");
  CameraState handing = mirrorCamera;
  handing.mode = kDriverCamera;   // (the cars handed over are the view from the car's)
  ModeInput m = raceInput(state, course, handing, 0);
  m.lodRow.fill(kMirrorProfile);
  m.refreshesViewer = false;
  m.in.detail = kMirrorLayout;
  return m;
}

// The demo race (0x2191F8): no player, the viewer is the followed car, every car of the race's list is lit and, in the list's order, handed to the car pass (the followed one only while a shot makes the picture).
ModeInput demoInput(const SimState& state, const Course& course, const CameraState& camera, const DemoDraw& demo) {
  const Race& race = state.race;
  checkDemoView(race);
  if (race.carCount < 0 || race.carCount > kMaxRaceCars || static_cast<std::size_t>(race.carCount) > std::size(race.allCars)) throw SimFault("draw select: the race's list of cars does not fit");
  ModeInput m;
  m.viewer = static_cast<std::int32_t>(demo.followed);
  m.in = commonInput(course, camera, static_cast<std::int32_t>(state.cars[demo.followed].node));
  m.litCount = race.carCount;
  for (std::int32_t i = 0; i < race.carCount; ++i) {
    const std::int32_t car = viewedIndex(race.allCars[static_cast<std::size_t>(i)], "draw select: the list of cars names no car of the pool");
    m.lit[static_cast<std::size_t>(i)] = car;
    if (car != m.viewer || demo.shot) m.handed.cars[static_cast<std::size_t>(m.handed.count++)] = car;
    m.lodRow[static_cast<std::size_t>(car)] = !demo.shot ? kDriverProfile : car == m.viewer ? kDemoFollowedProfile : kDemoOthersProfile;
  }
  m.refreshesViewer = false;   // the wrapper has no call of 0x218968's refresh of the trails' slot 0
  return m;
}

// The cull and level of detail of every car handed to the car pass (0x226EB0), for a camera that has a pose. The world-to-screen matrix is made once (0x220E10).
void viewCars(DrawSelection& next, const SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const CameraState& camera, const ModeInput& mode) {
  const Projection projection = projectionOf(camera, draw.cull.projectionYScale, draw.cull.projectionDepthMax);
  const core::Mat4 toScreen = worldToScreen(camera.worldToView, viewToScreen(projection));
  for (std::size_t i = 0; i < next.cars.size(); ++i) {
    if (!next.handedToCarPass[i]) continue;
    const LodRow& row = draw.cull.lodRows[mode.lodRow[i]];
    const Car& car = state.cars[i];
    const CarModel& model = data.carModels[i];
    const CarBounds bounds{{model.sideFirst, model.sideSecond}, {model.roofHeight, model.cornerHeight}, {model.reachRear, model.reachFront}};
    next.cars[i] = carCull(car.bodyPosition, frames[i].pose, bounds, toScreen, camera.worldToView, camera.focal, row);
  }
}

// The reflection facts of every car handed to the car pass, from where it is on the course.
void viewReflections(DrawSelection& next, const SimState& state, const Course& course, const ReflectionData& modes) {
  const CourseView view(course);
  for (std::size_t i = 0; i < next.reflection.size(); ++i) {
    if (!next.handedToCarPass[i]) continue;
    const Car& car = state.cars[i];
    next.reflection[i] = carReflection(modes, state.race, view, car);
  }
}

// The selection's core, the same for every mode: the light, the fog, the course blocks, the reflections and the cull, over what the mode gave.
void selectCore(DrawSelection& selection, const SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const CameraState& camera, const ModeInput& mode) {
  const Course& course = data.course;
  const DrawSelectInput& in = mode.in;
  DrawSelection next = selection;   // a refusal below leaves the selection as it was
  next.handedOrder = mode.handed;
  next.handedToCarPass = handedMask(mode.handed);
  next.posed = camera.posed;
  next.viewer = mode.viewer;
  next.refreshesViewer = mode.refreshesViewer;
  // The cars lit, in the original's order. The original's switch for the light (the word 0x334E44, 0 in a race) is not modelled.
  if (!draw.hasLight()) throw SimFault("draw select: the draw data holds no light (load::DiscGame::viewData makes it)");
  if (draw.light.nodeCount != static_cast<std::uint32_t>(in.nodeCount)) throw SimFault("draw select: the light file covers a different number of nodes than the course has");
  if (!draw.hasFog()) throw SimFault("draw select: the draw data holds no fog (load::DiscGame::viewData makes it)");
  next.fog = fogAt(draw.fog, in.viewerNode, in.nodeCount, mode.split);
  next.lit = {};
  next.light = {};
  for (std::int32_t k = 0; k < mode.litCount; ++k) {
    const auto index = static_cast<std::size_t>(mode.lit[static_cast<std::size_t>(k)]);
    const Car& car = state.cars[index];
    next.lit[index] = true;
    next.light[index] = carLight(draw.light, car.node, car.acrossOverWidth, car.carFraction);
  }
  // While the camera has no pose (a state no camera step has run over) nothing of the course is selected, whatever was before.
  next.blocks = {};
  next.listSection = next.listOctant = next.listDetail = 0;
  if (camera.posed) {
    if (draw.empty()) throw SimFault("draw select: the course has no visibility lists (load::loadDrawData has not been called)");
    const ListSlot slot = listSlotOf(draw.constants, in.viewerNode, draw.nodeShift, in.nodeCount, in.heading);
    next.blocks = selectBlocks(draw, slot, in.detail);
    next.listSection = slot.section;   // the list the blocks were taken from, for the view's own longer reach (host/course_reach.h)
    next.listOctant = slot.octant;
    next.listDetail = in.detail;
  }
  next.reflection = {};
  next.cars = {};
  if (camera.posed) {
    if (!draw.hasReflection()) throw SimFault("draw select: the draw data holds no reflection modes (load::DiscGame::viewData makes them)");
    viewReflections(next, state, course, draw.reflection);
    viewCars(next, state, data, frames, draw, camera, mode);
  }
  selection = next;
}

}  // namespace

void stepDrawSelection(DrawSelection& selection, const SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const CameraState& camera, std::int32_t view) {
  selectCore(selection, state, data, frames, draw, camera, raceInput(state, data.course, camera, view));
}

void stepMirrorDrawSelection(DrawSelection& selection, const SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const CameraState& mirrorCamera) {
  selectCore(selection, state, data, frames, draw, mirrorCamera, mirrorInput(state, data.course, mirrorCamera));
}

void stepDemoDrawSelection(DrawSelection& selection, const SimState& state, const SimData& data, const CarDrawFrames& frames, const DrawData& draw, const CameraState& camera, const DemoDraw& demo) {
  selectCore(selection, state, data, frames, draw, camera, demoInput(state, data.course, camera, demo));
}

void applyTint(SimState& state, const DrawSelection& selection) {
  for (std::size_t i = 0; i < selection.lit.size(); ++i) {
    if (!selection.lit[i]) continue;
    for (std::size_t lane = 0; lane < 3; ++lane) state.cars[i].tint[lane] = static_cast<std::uint32_t>(selection.light[i].tint[lane]);
  }
}

void grantParticles(SimState& state, const DrawSelection& selection) {
  for (std::size_t i = 0; i < selection.handedToCarPass.size(); ++i)
    if (selection.handedToCarPass[i]) state.cars[i].particlesAllowed = 1;
}

}  // namespace kamata::sim
