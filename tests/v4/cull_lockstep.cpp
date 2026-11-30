// The projection, the draw record's matrix and the cars' cull and level of detail in lockstep with the oracle (K3 plan 3A; docs/behaviour/draw-select.md 6). Three checks, each from
// the oracle's memory at the end of every tick of the race's own view, never from a stage of ours:
//   1. `sim::viewToScreen` and `worldToScreen` from the camera block's nine words and the world-to-view matrix, against 0x1DE0E30 and 0x1DE0D20 (bit for bit);
//   2. `sim::bodyMatrix` of the car the car pass drew last (the draw record's matrix at 0x1DE11C0 keeps the last car's), against that record;
//   3. `sim::carCull` of every car the car pass is given, against Fukami's scene capture: a `CarDraw` record for the car in the field (counter + 1) is a car that was drawn and its level
//      is the cull's, no record is a car that was culled. The table of records is made by tools/census/draw/car_draw_table.py from the capture (kind 14 records).
//
//   cull_lockstep <ticks.kotk> <disc folder or CHD> <cardraw.tsv> [--show K]
//   The model of a car is its entry's in the race the hub's words in the trace name (the car's word at +0x4B0 is a slot of the draw's table, not a model number); the check that
//   the model fits the car is the centre offset (+0x498). In the capture, field = counter + 1 (the check prints the cars that agree at 0 to 3).
//   exit 0 when every compared tick is exact, 1 when one differs, 2 on an error, 77 skipped
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "load/disc_game.h"
#include "select_memory.h"
#include "sim/body_matrix.h"
#include "sim/car_build.h"
#include "sim/car_cull.h"
#include "sim/draw_select_particles.h"
#include "sim/race_mode_rules.h"
#include "sim/view_projection.h"
#include "trace_image.h"
#include "trace_reads.h"

namespace {

namespace sm = kamata::v4::select_memory;
namespace sim = kamata::sim;
using kamata::v4::trace_reads::matrixAt;
using kamata::v4::trace_reads::selectionOf;
using kamata::v4::trace_reads::vectorAt;
namespace core = kamata::core;
constexpr int kExitSkip = 77;
constexpr std::uint32_t kProjectionBlock = 0x1DE0CB0, kViewToScreen = 0x1DE0E30, kWorldToScreen = 0x1DE0D20, kWorldToView = 0x1DE0CE0, kRecordMatrix = 0x1DE11C0, kProfile = 0x333B80;
constexpr std::uint32_t kCarCentre = 0x490, kCarRideScale = 0x4A8, kCarUnit = 0x4AC, kCarModelWord = 0x4B0, kCarAngles = 0x20;
constexpr std::uint32_t kFieldOffset = 1;          // the capture's field of the oracle's tick `counter` (the best of 0 to 3: the check prints the cars that agree at each and fails unless 1 is exact and beats its neighbours)
constexpr std::uint32_t kFirstRaceTick = 3607;     // the capture's records before the race are the menus'

sim::CarBounds boundsOf(const sim::CarModel& m) { return {{m.sideFirst, m.sideSecond}, {m.roofHeight, m.cornerHeight}, {m.reachRear, m.reachFront}}; }

bool sameBits(const core::Mat4& a, const core::Mat4& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

bool sameBits(const core::Mat4& ours, const kamata::v4::TraceImage& trace, std::uint32_t at) { return sameBits(ours, matrixAt(trace, at)); }

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::printf("usage: cull_lockstep <ticks.kotk> <disc folder or CHD> <cardraw.tsv> [--show K]\n");
    return 2;
  }
  unsigned show = 6;
  for (int i = 4; i < argc; ++i)
    if (std::strcmp(argv[i], "--show") == 0 && i + 1 < argc) show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  for (int i = 1; i <= 3; i += 2) {
    std::ifstream probe(argv[i], std::ios::binary);
    if (!probe) {
      std::printf("SKIP: no file at %s\n", argv[i]);
      return kExitSkip;
    }
  }
  std::ifstream drawn(argv[3]);
  if (!drawn) {
    std::printf("SKIP: no table of the capture's CarDraw records at %s\n", argv[3]);
    return kExitSkip;
  }
  // field, car address, record, level, profile: the records of view 0 (profile 0) by field and car.
  std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> levels;
  std::uint32_t firstField = ~0u, lastField = 0;
  for (std::string line; std::getline(drawn, line);) {
    std::istringstream in(line);
    std::uint32_t field, car, record, level, profile;
    if (!(in >> field >> car >> record >> level >> profile) || profile != 0) continue;
    levels[{field, car}] = level;
    firstField = std::min(firstField, field);
    lastField = std::max(lastField, field);
  }
  auto game = kamata::load::DiscGame::open(argv[2]);
  if (!game.ok()) {
    std::printf("SKIP: %s\n", game.error.c_str());
    return kExitSkip;
  }
  kamata::v4::TraceImage trace;
  std::string error;
  if (!trace.open(argv[1], error)) {
    std::printf("ERROR: %s\n", error.c_str());
    return 2;
  }
  sim::DrawData data;
  bool haveData = false;
  kamata::load::GridEntries entries{};   // the cars' entries of the race the trace is of: the model of each pool car
  std::map<std::int32_t, sim::CarModel> models;
  std::uint64_t ticks = 0, projectionTicks = 0, viewExact = 0, screenExact = 0, recordTicks = 0, recordExact = 0, cullCars = 0, cullExact = 0, levelCars = 0, levelExact = 0, drawnCars = 0;
  std::uint64_t centreTicks = 0, centreExact = 0;
  std::array<std::uint64_t, 4> agreeAtOffset{};   // cars whose cull the capture agrees with at field = counter + d, for d = 0 to 3
  std::uint32_t firstProjection = 0, firstRecord = 0, firstCull = 0;
  unsigned shownCull = 0;
  std::uint32_t counter = 0;
  while (trace.next(counter)) {
    ++ticks;
    if (counter < kFirstRaceTick || trace.read32(sm::kPlayerList) == 0) continue;
    const sim::DrawSelectInput in = sm::readInput(trace);
    if (in.particles.gameMode == 0) continue;
    if (!haveData) {
      const kamata::load::RaceSelection selection = selectionOf(trace);
      auto race = game.value->raceData(selection);
      if (!race.ok()) {
        std::printf("ERROR: the race's data: %s\n", race.error.c_str());
        return 2;
      }
      entries = race.value.entries;
      auto loaded = game.value->viewData(selection);
      if (!loaded.ok()) {
        std::printf("ERROR: %s\n", loaded.error.c_str());
        return 2;
      }
      data = std::move(loaded.value.draw);
      haveData = true;
    }
    // 1. The projection and the world-to-screen matrix from the words of the camera block.
    sim::Projection p;
    float* words[9] = {&p.focal, &p.xScale, &p.yScale, &p.centreX, &p.centreY, &p.depthMin, &p.depthMax, &p.nearDistance, &p.farDistance};
    for (std::uint32_t w = 0; w < 9; ++w) *words[w] = sm::readFloat(trace, kProjectionBlock + 4 * w);
    const core::Mat4 worldToView = matrixAt(trace, kWorldToView);
    const core::Mat4 viewToScreen = sim::viewToScreen(p);
    const core::Mat4 worldToScreen = sim::worldToScreen(worldToView, viewToScreen);
    ++projectionTicks;
    const bool viewSame = sameBits(viewToScreen, trace, kViewToScreen), screenSame = sameBits(worldToScreen, trace, kWorldToScreen);
    if (viewSame) ++viewExact;
    if (screenSame) ++screenExact;
    if ((!viewSame || !screenSame) && firstProjection == 0) firstProjection = counter;
    // The cars the car pass is given, in the original's order (the viewer first when it is handed, then the computer cars).
    const auto handed = sim::handedToCarPass(in.particles);
    std::array<std::int32_t, sim::kMaxRaceCars + 1> order{};
    std::int32_t count = 0;
    if (handed[static_cast<std::size_t>(in.particles.viewer)]) order[static_cast<std::size_t>(count++)] = in.particles.viewer;
    for (std::int32_t k = 0; k < in.particles.otherCount; ++k)
      if (handed[static_cast<std::size_t>(in.particles.others[static_cast<std::size_t>(k)])]) order[static_cast<std::size_t>(count++)] = in.particles.others[static_cast<std::size_t>(k)];
    const std::uint32_t profileWord = trace.read32(kProfile);
    const std::uint32_t field = counter + kFieldOffset;
    const bool inCapture = field >= firstField && field <= lastField;
    core::Mat4 lastBody;
    for (std::int32_t k = 0; k < count; ++k) {
      const std::int32_t index = order[static_cast<std::size_t>(k)];
      const std::uint32_t car = sm::kCarPool + sm::kCarStride * static_cast<std::uint32_t>(index);
      const std::int32_t modelNumber = entries[static_cast<std::size_t>(index)].model;
      if (!models.count(modelNumber)) {
        const auto loaded = game.value->carModel(modelNumber);
        if (!loaded.ok()) {
          std::printf("ERROR: %s\n", loaded.error.c_str());
          return 2;
        }
        models[modelNumber] = loaded.value;
      }
      const sim::CarModel& model = models[modelNumber];
      const core::Vec4 position = vectorAt(trace, car), angles = vectorAt(trace, car + kCarAngles), centre = vectorAt(trace, car + kCarCentre);
      const core::Mat4 body = sim::bodyMatrix(angles, position, centre, sm::readFloat(trace, car + kCarRideScale), sm::readFloat(trace, car + kCarUnit));
      lastBody = body;
      // What the step derives (the car build's centre offset and ride scale, the body's unit 1.0) against the words the original keeps in the car.
      const core::Vec4 builtCentre = sim::centreOffsetOf(model, sim::kGameCarBuildConstants);
      ++centreTicks;
      if (std::memcmp(&builtCentre, &centre, 3 * sizeof(float)) == 0 && sim::kRideScale == sm::readFloat(trace, car + kCarRideScale) && sm::readFloat(trace, car + kCarUnit) == 1.0f) ++centreExact;
      if (!inCapture || profileWord > 2) continue;
      const sim::CarBounds bounds = boundsOf(model);
      const core::Mat4 theirScreen = matrixAt(trace, kWorldToScreen);
      const sim::CarCull cull = sim::carCull(position, body, bounds, theirScreen, worldToView, p.focal, data.cull.lodRows[profileWord]);
      for (std::uint32_t d = 0; d < agreeAtOffset.size(); ++d) {
        const auto at = levels.find({counter + d, car});
        if (cull.drawn == (at != levels.end()) && (!cull.drawn || static_cast<std::uint32_t>(cull.level) == at->second)) ++agreeAtOffset[d];
      }
      const auto found = levels.find({field, car});
      const bool theirDrawn = found != levels.end();
      ++cullCars;
      if (cull.drawn == theirDrawn) ++cullExact;
      if (theirDrawn) ++drawnCars;
      if (theirDrawn && cull.drawn) {
        ++levelCars;
        if (static_cast<std::uint32_t>(cull.level) == found->second) ++levelExact;
      }
      const bool wrong = cull.drawn != theirDrawn || (theirDrawn && static_cast<std::uint32_t>(cull.level) != found->second);
      if (wrong && firstCull == 0) firstCull = counter;
      if (wrong && shownCull < show) {
        ++shownCull;
        std::printf("tick %u: car %d model %d: ours %s level %d depth %.9g, capture %s level %d\n", counter, index, modelNumber, cull.drawn ? "drawn" : "culled", cull.level, static_cast<double>(cull.depth),
                    theirDrawn ? "drawn" : "culled", theirDrawn ? static_cast<int>(found->second) : -1);
      }
    }
    // 2. The last car's matrix in the draw record.
    if (count > 0) {
      ++recordTicks;
      if (sameBits(lastBody, trace, kRecordMatrix)) ++recordExact;
      else if (firstRecord == 0) firstRecord = counter;
    }
  }
  if (!trace.problem().empty()) {
    std::printf("ERROR: the trace is damaged: %s\n", trace.problem().c_str());
    return 2;
  }
  std::printf("%llu ticks in the trace: view-to-screen %llu of %llu exact, world-to-screen %llu of %llu exact", static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(viewExact),
              static_cast<unsigned long long>(projectionTicks), static_cast<unsigned long long>(screenExact), static_cast<unsigned long long>(projectionTicks));
  if (firstProjection != 0) std::printf(" (first difference at counter %u)", firstProjection);
  std::printf("; the cars' centre offset, ride scale and unit as the step derives them %llu of %llu exact", static_cast<unsigned long long>(centreExact), static_cast<unsigned long long>(centreTicks));
  std::printf("; the draw record's matrix %llu of %llu exact", static_cast<unsigned long long>(recordExact), static_cast<unsigned long long>(recordTicks));
  if (firstRecord != 0) std::printf(" (first difference at counter %u)", firstRecord);
  std::printf("; cull against the capture's fields %u to %u: %llu of %llu cars (%llu drawn) agree on drawn or culled, level %llu of %llu", firstField, lastField, static_cast<unsigned long long>(cullExact),
              static_cast<unsigned long long>(cullCars), static_cast<unsigned long long>(drawnCars), static_cast<unsigned long long>(levelExact), static_cast<unsigned long long>(levelCars));
  if (firstCull != 0) std::printf(" (first difference at counter %u)", firstCull);
  std::printf("; agreeing cars at field = counter + 0, 1, 2, 3: %llu, %llu, %llu, %llu\n", static_cast<unsigned long long>(agreeAtOffset[0]), static_cast<unsigned long long>(agreeAtOffset[1]), static_cast<unsigned long long>(agreeAtOffset[2]), static_cast<unsigned long long>(agreeAtOffset[3]));
  const bool ok = viewExact == projectionTicks && screenExact == projectionTicks && projectionTicks != 0 && centreExact == centreTicks && recordExact == recordTicks && cullExact == cullCars && levelExact == levelCars && cullCars != 0 && agreeAtOffset[kFieldOffset] == cullCars && agreeAtOffset[kFieldOffset] > agreeAtOffset[0] && agreeAtOffset[kFieldOffset] > agreeAtOffset[2];
  return ok ? 0 : 1;
}
