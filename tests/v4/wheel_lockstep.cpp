// The frontend's wheel frames against the original's draw record, from the oracle's memory at the end of every tick of the race's own view (docs/behaviour/view.md 1,
// docs/status/k3-wheels.md). The car pass (0x201540) leaves the matrix of the last car it drew at 0x1DE11C0 and its wheels' matrices in the draw record: the spinning wheels' at
// 0x1DE1240, 0x1DE1280, 0x1DE12C0, 0x1DE1300 and the fixed pieces' at 0x1DE1340, 0x1DE1380, 0x1DE13C0, 0x1DE1400. The facts are made the way the race's adapter will make them:
// `sim::carDrawFrame` over the car's angles and position, the model's build (so the centre offset, the ride scale and the unit are the build's, not read from the car) and the
// wheels' height words, with the spin and steer from the wheel records; the frames are composed by `render::detail::frameWorld`, the function the frame itself calls. The pose is
// compared bit for bit. The wheel frames' translation and rotation are compared apart; the rotation is the largest difference of an element of the three rotation rows (about the
// angle in radians for small angles, not an angle). The game also turns each wheel by a camber of a few degrees and aims the front pair's steering through 0x207570, which the
// facts do not carry yet, so the rotation has a measured residual and a bound. The shadow's frame (the record's +0x50) and depth (+4), from `sim::shadowFrame` and `render::detail::shadowWorld`,
// are compared bit for bit (docs/behaviour/car-draw-passes.md 4.4).
//
//   wheel_lockstep <ticks.kotk> <disc folder or CHD>
//   exit 0 when the translation of every wheel is within kTranslationBound and the rotation within kRotationBound, 1 when not, 2 on an error, 77 skipped
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>

#include "load/data_tables_load.h"
#include "load/disc_game.h"
#include "load/game_constants_load.h"
#include "render/frontend/detail/car_frames.h"
#include "render/frontend/detail/shadow_world.h"
#include "select_memory.h"
#include "sim/car_build.h"
#include "sim/car_draw_frame.h"
#include "sim/draw_select_particles.h"
#include "sim/race_mode_rules.h"
#include "sim/shadow_frame.h"
#include "sim/wheel_aim.h"
#include "trace_image.h"
#include "trace_reads.h"

namespace {

namespace sm = kamata::v4::select_memory;
namespace sim = kamata::sim;
using kamata::v4::trace_reads::matrixAt;
using kamata::v4::trace_reads::selectionOf;
using kamata::v4::trace_reads::vectorAt;
namespace core = kamata::core;
namespace view = kamata::view;
namespace render = kamata::render;
constexpr int kExitSkip = 77;
constexpr std::uint32_t kFirstRaceTick = 3607;   // the ticks before the race are the menus'
constexpr std::uint32_t kCarClass = 0x4B4;   // the car word the camber depends on
constexpr std::uint32_t kRecordMatrix = 0x1DE11C0, kCarAngles = 0x20, kWheels = 0x4C0, kWheelStride = 0x1E0, kWheelSpin = 0x50, kWheelSteer = 0x54;
// The shadow (docs/behaviour/car-draw-passes.md 4.4): the record's depth (+4) and frame (+0x50), whose translation's y the draw has moved down by 16 x the depth when it drew the shadow; the car's ground
// height, and each wheel's anchor (+0x10), mount height (+0x164) and suspension travel (+0x1A4).
constexpr std::uint32_t kRecordDepth = 0x1DE11B4, kRecordShadow = 0x1DE1200, kCarGroundHeight = 0xC48, kWheelAnchor = 0x10, kWheelMountY = 0x164, kWheelTravel = 0x1A4;
constexpr std::array<std::uint32_t, 4> kSpinningRecord = {0x1DE1240, 0x1DE1280, 0x1DE12C0, 0x1DE1300};
constexpr std::array<std::uint32_t, 4> kFixedRecord = {0x1DE1340, 0x1DE1380, 0x1DE13C0, 0x1DE1400};
// What the facts may differ from the record by: the translation is the position of a wheel in the car's units (measured: bit for bit); the rotation, with the camber and
// the front pair's aim (`sim::wheelAim`) in the facts, equals the record's to a float's rounding of the steering's turn (measured 6e-8 on the front spinning frames, 0 on the others). A
// wrong sign of the spin, the steering or the camber is far above the bound (0.03 and more).
constexpr float kTranslationBound = 1.0e-3f, kRotationBound = 1.0e-5f;

// What one kind of wheel frame (front or rear, spinning or fixed) has been seen to differ by.
struct Delta {
  std::uint64_t frames = 0, exact = 0;
  float translation = 0.0f, rotation = 0.0f;
  std::uint32_t firstOver = 0;

  void add(const core::Mat4& ours, const core::Mat4& theirs, std::uint32_t counter) {
    ++frames;
    float t = 0.0f, r = 0.0f;
    for (int row = 0; row < 4; ++row) {
      const float a[4] = {ours.row[row].x, ours.row[row].y, ours.row[row].z, ours.row[row].w}, b[4] = {theirs.row[row].x, theirs.row[row].y, theirs.row[row].z, theirs.row[row].w};
      for (int lane = 0; lane < 4; ++lane) {
        const float d = std::fabs(a[lane] - b[lane]);
        if (row == 3) t = std::max(t, d);
        else r = std::max(r, d);
      }
    }
    if (std::memcmp(&ours, &theirs, sizeof ours) == 0) ++exact;
    if ((t > kTranslationBound || r > kRotationBound) && firstOver == 0) firstOver = counter;
    translation = std::max(translation, t);
    rotation = std::max(rotation, r);
  }
  bool within() const { return frames != 0 && translation <= kTranslationBound && rotation <= kRotationBound; }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: wheel_lockstep <ticks.kotk> <disc folder or CHD>\n");
    return 2;
  }
  {
    std::ifstream probe(argv[1], std::ios::binary);
    if (!probe) {
      std::printf("SKIP: no file at %s\n", argv[1]);
      return kExitSkip;
    }
  }
  auto game = kamata::load::DiscGame::open(argv[2]);
  if (!game.ok()) {
    std::printf("SKIP: %s\n", game.error.c_str());
    return kExitSkip;
  }
  // The words 0x201540 turns the frames by and 0x207570's limits and table, from the disc's executable (the trace holds no data section).
  const auto constants = kamata::load::loadGameConstants(game.value->image(), game.value->release().loader);
  const auto atanTable = kamata::load::loadAtanTable(game.value->image());
  if (!constants.ok() || !atanTable.ok()) {
    std::printf("ERROR: %s\n", (constants.ok() ? atanTable.error : constants.error).c_str());
    return 2;
  }
  const auto atanOf = [&table = atanTable.value](std::int32_t index) { return table.at(static_cast<std::size_t>(index)); };
  const sim::WheelAimConstants& aimConstants = constants.value.wheelAim;
  const sim::OrientationLimits& aimLimits = constants.value.orientation;
  kamata::v4::TraceImage trace;
  std::string error;
  if (!trace.open(argv[1], error)) {
    std::printf("ERROR: %s\n", error.c_str());
    return 2;
  }
  kamata::load::GridEntries entries{};
  bool haveEntries = false;
  std::map<std::int32_t, sim::BuiltCar> builds;
  std::array<std::array<Delta, 2>, 2> deltas{};   // [front, rear][spinning, fixed]
  Delta steered;                                  // the front pair's spinning frames while the wheel is steered (the aim through 0x207570)
  Delta shadowDelta;                              // the shadow's frame against the record's +0x50
  std::uint64_t shadowFrames = 0, depthExact = 0, shadowDrawn = 0;
  std::uint64_t ticks = 0, cars = 0, staticExact = 0, poseFrames = 0, poseExact = 0;
  std::uint32_t counter = 0;
  float spanX[2] = {1e30f, -1e30f}, spanZ[2] = {1e30f, -1e30f};
  while (trace.next(counter)) {
    if (counter < kFirstRaceTick || trace.read32(sm::kPlayerList) == 0) continue;
    const sim::DrawSelectInput in = sm::readInput(trace);
    if (in.particles.gameMode == 0) continue;
    if (!haveEntries) {
      auto race = game.value->raceData(selectionOf(trace));
      if (!race.ok()) {
        std::printf("ERROR: the race's data: %s\n", race.error.c_str());
        return 2;
      }
      entries = race.value.entries;
      haveEntries = true;
    }
    // The car the car pass drew last (the viewer first when it is handed, then the computer cars): the one the record holds.
    const auto handed = sim::handedToCarPass(in.particles);
    std::int32_t last = -1;
    if (handed[static_cast<std::size_t>(in.particles.viewer)]) last = in.particles.viewer;
    for (std::int32_t k = 0; k < in.particles.otherCount; ++k)
      if (handed[static_cast<std::size_t>(in.particles.others[static_cast<std::size_t>(k)])]) last = in.particles.others[static_cast<std::size_t>(k)];
    if (last < 0) continue;
    ++ticks;
    const std::uint32_t car = sm::kCarPool + sm::kCarStride * static_cast<std::uint32_t>(last);
    const std::int32_t modelNumber = entries[static_cast<std::size_t>(last)].model;
    if (!builds.count(modelNumber)) {
      const auto model = game.value->carModel(modelNumber);
      if (!model.ok()) {
        std::printf("ERROR: %s\n", model.error.c_str());
        return 2;
      }
      builds[modelNumber] = sim::buildCarGeometry(model.value, sim::kGameCarBuildConstants, last);
    }
    const sim::BuiltCar& built = builds[modelNumber];
    const core::Mat4 poseRecord = matrixAt(trace, kRecordMatrix);
    {
      const core::Vec4 at = vectorAt(trace, car);
      spanX[0] = std::min(spanX[0], at.x); spanX[1] = std::max(spanX[1], at.x); spanZ[0] = std::min(spanZ[0], at.z); spanZ[1] = std::max(spanZ[1], at.z);
    }
    view::CarFacts facts{};
    std::array<float, 4> rideValues{}, steering{};
    for (std::uint32_t w = 0; w < 4; ++w) rideValues[w] = sm::readFloat(trace, car + kWheels + kWheelStride * w + 4);   // the y lane of the wheel record's first vector
    const sim::CarDrawFrame drawn = sim::carDrawFrame(vectorAt(trace, car + kCarAngles), vectorAt(trace, car), built, rideValues);
    facts.pose = drawn.pose;
    ++poseFrames;
    if (std::memcmp(&facts.pose, &poseRecord, sizeof facts.pose) == 0) ++poseExact;
    for (std::uint32_t w = 0; w < 4; ++w) {
      const std::uint32_t wheel = car + kWheels + kWheelStride * w;
      const core::Vec4 record = vectorAt(trace, wheel);   // the wheel record's first vector: what the draw adds
      facts.wheels[w].anchor = drawn.wheelAnchors[w];
      ++cars;
      if (std::memcmp(&facts.wheels[w].anchor, &record, sizeof record) == 0) ++staticExact;
      facts.wheels[w].spin = sm::readFloat(trace, wheel + kWheelSpin);
      const float steer = w < 2 ? sm::readFloat(trace, wheel + kWheelSteer) : 0.0f;
      steering[w] = steer;
      const sim::WheelAim aim = sim::wheelAim(aimConstants, aimLimits, trace.read32(car + kCarClass), w, steer, atanOf);
      facts.wheels[w].yaw = aim.yaw;
      facts.wheels[w].camber = aim.camber;
    }
    {
      // The shadow: our frame and depth from the car's words, composed by the frame's own `shadowWorld`, against the record's. The record's frame has the end's drop in its translation's y when the
      // shadow was drawn (`0x223E98` moves it in place), so ours is compared with that drop added (and as it is when the depth is not above zero).
      sim::Wheels wheels{};
      sim::WheelBodies bodies{};
      for (std::uint32_t w = 0; w < 4; ++w) {
        const std::uint32_t wheel = car + kWheels + kWheelStride * w;
        wheels[w].anchor = vectorAt(trace, wheel + kWheelAnchor);
        wheels[w].suspension.travel = sm::readFloat(trace, wheel + kWheelTravel);
        bodies[w].mount.y = sm::readFloat(trace, wheel + kWheelMountY);
      }
      const sim::ShadowFrame frame = sim::shadowFrame(wheels, bodies, trace.read32(car + kCarClass), sm::readFloat(trace, car + kCarGroundHeight), constants.value.shadowFrame, constants.value.positionScale, atanOf);
      const float recordDepth = sm::readFloat(trace, kRecordDepth);
      ++shadowFrames;
      if (std::memcmp(&frame.depth, &recordDepth, sizeof recordDepth) == 0) ++depthExact;
      view::CarFacts shadowCar = facts;
      shadowCar.shadow = {true, frame.roll, frame.pitch, frame.drop, frame.endDrop};
      core::Mat4 ours = render::detail::shadowWorld(shadowCar, 0.0f);
      // The record's matrix keeps the frame's own y axis (the game's end comes from its translation alone); `shadowWorld` replaces that axis for our mesh's end, so the frame's is put back to compare.
      ours.row[1] = core::rotateRows(drawn.pose, core::rotateRows(core::rotationX(frame.pitch), core::rotateRows(core::rotationZ(frame.roll), core::identity()))).row[1];
      // The record's translation has the end's drop in it only when the car draw ran `0x223E98`: a car the cull (`0x226EB0`) did not draw leaves the frame as the car pass made it. The test does not
      // know the cull here, so it takes whichever of the two the record holds and counts them; the rotation and the x and z lanes are compared either way.
      const core::Mat4 record = matrixAt(trace, kRecordShadow);
      core::Mat4 ended = ours;
      ended.row[3].y = ours.row[3].y + frame.endDrop;
      if (frame.depth > 0.0f && std::memcmp(&ended.row[3], &record.row[3], sizeof record.row[3]) == 0) {
        ours = ended;
        ++shadowDrawn;
      }
      shadowDelta.add(ours, record, counter);
    }
    for (unsigned w = 0; w < 4; ++w) {
      const unsigned axle = w < 2 ? 0 : 1;
      const core::Mat4 spinning = render::detail::frameWorld(facts, render::CarFrame::SpinningWheel, w), fixed = render::detail::frameWorld(facts, render::CarFrame::FixedWheel, w);
      deltas[axle][0].add(spinning, matrixAt(trace, kSpinningRecord[w]), counter);
      deltas[axle][1].add(fixed, matrixAt(trace, kFixedRecord[w]), counter);
      if (axle == 0 && std::fabs(steering[w]) > 0.001f) steered.add(spinning, matrixAt(trace, kSpinningRecord[w]), counter);
    }
  }
  if (!trace.problem().empty()) {
    std::printf("ERROR: the trace is damaged: %s\n", trace.problem().c_str());
    return 2;
  }
  std::printf("%llu ticks with a car drawn; the wheel vectors from the model's build (x, z, w) and the record's own height word (y: the word is read, not derived) equal the record's %llu of %llu; the pose from the car's words and the build %llu of %llu equal the record's matrix\n", static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(staticExact),
              static_cast<unsigned long long>(cars), static_cast<unsigned long long>(poseExact), static_cast<unsigned long long>(poseFrames));
  std::printf("the last car drawn: bodyPosition x %.6g to %.6g, z %.6g to %.6g\n", static_cast<double>(spanX[0]), static_cast<double>(spanX[1]), static_cast<double>(spanZ[0]), static_cast<double>(spanZ[1]));
  const char* const axles[2] = {"front", "rear"};
  const char* const kinds[2] = {"spinning", "fixed"};
  bool ok = ticks != 0 && staticExact == cars && poseExact == poseFrames;
  for (int axle = 0; axle < 2; ++axle) {
    for (int kind = 0; kind < 2; ++kind) {
      const Delta& d = deltas[axle][kind];
      std::printf("%s %s: %llu frames, %llu bit-exact, largest translation delta %.6g, largest rotation element delta %.6g%s", axles[axle], kinds[kind], static_cast<unsigned long long>(d.frames),
                  static_cast<unsigned long long>(d.exact), static_cast<double>(d.translation), static_cast<double>(d.rotation), d.within() ? "" : " OVER THE BOUND");
      if (d.firstOver != 0) std::printf(" (first at counter %u)", d.firstOver);
      std::printf("\n");
      ok = ok && d.within();
    }
  }
  std::printf("front spinning while steered: %llu frames, largest rotation element delta %.6g (translation %.6g)\n", static_cast<unsigned long long>(steered.frames), static_cast<double>(steered.rotation),
              static_cast<double>(steered.translation));
  std::printf("shadow: %llu frames (%llu with the end's drop in the record: the car was drawn); the depth equals the record's %llu; the frame: %llu bit-exact, largest translation delta %.6g, largest rotation element delta %.6g%s",
              static_cast<unsigned long long>(shadowFrames), static_cast<unsigned long long>(shadowDrawn), static_cast<unsigned long long>(depthExact), static_cast<unsigned long long>(shadowDelta.exact),
              static_cast<double>(shadowDelta.translation), static_cast<double>(shadowDelta.rotation), shadowDelta.within() ? "" : " OVER THE BOUND");
  if (shadowDelta.firstOver != 0) std::printf(" (first at counter %u)", shadowDelta.firstOver);
  std::printf("\n");
  ok = ok && shadowDelta.within() && depthExact == shadowFrames;
  return ok ? 0 : 1;
}
