// The cars' light trails in lockstep with the oracle (K3b B3d; docs/behaviour/render-trails.md 1.2 and 1.3). From the oracle's memory at the end of every tick of the race's own view:
//   the state is loaded from the image at the end of t; the trail table is put back to what the update left before the draw wrote it (the fade of the table at the end of t - 1: `stepTrailFade`),
//   the ring's reset flags are the oracle's at the end of t - 1, and `sim::stepView` makes the camera, the selection and the trails. Then, against the image at the end of t:
//     the ring's counter (0x334E50), every level and finished flag of view 0's table, every reset flag (+0x46), and the matrix the draw wrote for each car handed to the car pass
//     (the oracle's `body x worldToScreen`, +12000 on its depth translation, against ours scaled back by the pull and carried to the screen: a float order apart, so by a relative bound).
//   The sparks' spot (D446) is proved here too: the listener's two flags and player 0's node, from the oracle's end of t - 1 through `stepView` (`sim::storeListenerSpot`), against the oracle's at the end of t,
//   in the intro's ticks as well.
//   The intro's ticks (gameMode 0) are compared too where the run takes them: the counter is pinned at 1 by the viewer's refresh there (render-trails.md 1.3).
//
//   v4_trails_lockstep <ticks.kotk> <replay.krpl> [--first-tick N] [--ticks N] [--show K]
//   exit 0 every compared fact of every compared tick equal (the matrices within the bound), 1 a fact differs, 2 an error, 77 skipped
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "camera_memory.h"
#include "disc_race_data.h"
#include "host/replay_input.h"
#include "read_file.h"
#include "select_memory.h"
#include "sim/car_draw_frames.h"
#include "sim/light_trails.h"
#include "sim/trail_levels.h"
#include "sim/race_run.h"
#include "sim/trail_fade_stage.h"
#include "sim_image.h"
#include "trace_image.h"

namespace {

namespace cm = kamata::v4::camera_memory;
namespace sm = kamata::v4::select_memory;
namespace sim = kamata::sim;
namespace core = kamata::core;
namespace host = kamata::host;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kBank = 0x1DE1440, kSlotStride = 0x280, kEntryStride = 0x50, kCounter = 0x334E50, kPlayerStatusIndex = 0x1DE0EF0, kPlayerStatusStride = 0x2C;
constexpr double kMatrixBound = 1e-4;   // relative to the matrix's largest lane: the oracle's product order differs from ours

std::uint8_t byteAt(const kamata::v4::TraceImage& trace, std::uint32_t address) { return static_cast<std::uint8_t>(trace.read32(address & ~3u) >> (8 * (address & 3u))); }

// What the trails keep in the oracle's memory (view 0), at one tick's end.
struct Bank {
  std::uint32_t counter = 0;
  std::array<sim::TrailLevels, sim::kTrailSlots> levels{};
  std::array<std::uint8_t, sim::kTrailSlots> reset{};
  std::array<std::array<core::Mat4, sim::kTrailEntries>, sim::kTrailSlots> matrices{};
};

Bank bankOf(const kamata::v4::TraceImage& trace) {
  Bank b;
  b.counter = trace.read32(kCounter);
  for (std::uint32_t slot = 0; slot < sim::kTrailSlots; ++slot) {
    const std::uint32_t base = kBank + slot * kSlotStride;
    for (std::uint32_t c = 0; c < sim::kTrailChannels; ++c) {
      for (std::uint32_t e = 0; e < sim::kTrailEntries; ++e) b.levels[slot].levels[c][e] = byteAt(trace, base + e * kEntryStride + 0x40 + c);
      b.levels[slot].finished[c] = byteAt(trace, base + 0x43 + c);
    }
    b.reset[slot] = byteAt(trace, base + 0x46);
    for (std::uint32_t e = 0; e < sim::kTrailEntries; ++e)
      for (std::uint32_t row = 0; row < 4; ++row) {
        const std::uint32_t at = base + e * kEntryStride + 16 * row;
        b.matrices[slot][e].row[row] = {cm::readFloat(trace, at), cm::readFloat(trace, at + 4), cm::readFloat(trace, at + 8), cm::readFloat(trace, at + 12)};
      }
  }
  return b;
}

double largestLane(const core::Mat4& m) {
  double largest = 0;
  for (const core::Vec4& r : m.row) largest = std::max({largest, std::fabs(static_cast<double>(r.x)), std::fabs(static_cast<double>(r.y)), std::fabs(static_cast<double>(r.z)), std::fabs(static_cast<double>(r.w))});
  return largest;
}

double largestDifference(const core::Mat4& a, const core::Mat4& b) {
  double d = 0;
  for (int r = 0; r < 4; ++r) {
    const core::Vec4& x = a.row[r];
    const core::Vec4& y = b.row[r];
    d = std::max({d, std::fabs(static_cast<double>(x.x) - y.x), std::fabs(static_cast<double>(x.y) - y.y), std::fabs(static_cast<double>(x.z) - y.z), std::fabs(static_cast<double>(x.w) - y.w)});
  }
  return d;
}

struct Tally {
  std::uint64_t compared = 0, differing = 0, firstTick = 0;
};

void note(Tally& t, std::uint32_t tick, bool equal, const std::string& what, unsigned& shown, unsigned show) {
  ++t.compared;
  if (equal) return;
  if (t.differing++ == 0) t.firstTick = tick;
  if (shown < show) {
    std::printf("tick %u: %s\n", tick, what.c_str());
    ++shown;
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: v4_trails_lockstep <ticks.kotk> <replay.krpl> [--first-tick N] [--ticks N] [--show K]\n");
    return 2;
  }
  std::uint32_t firstTick = 0;
  std::uint64_t maxTicks = UINT64_MAX;
  unsigned show = 8;
  for (int i = 3; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--first-tick") == 0) firstTick = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--ticks") == 0) maxTicks = std::strtoull(argv[i + 1], nullptr, 10);
    if (std::strcmp(argv[i], "--show") == 0) show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  std::vector<std::uint8_t> replayBytes;
  const std::string where = kamata::v1::discFromEnvironment();
  {
    std::ifstream probe(argv[1], std::ios::binary);
    if (!probe || !kamata::v1::readFileBytes(argv[2], replayBytes) || where.empty()) {
      std::printf("SKIP: needs the trace, the replay and KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
      return kExitSkip;
    }
  }
  const auto replay = host::openPadDriverReplay(replayBytes);
  if (!replay.ok()) {
    std::printf("ERROR: the replay: %s\n", replay.error.c_str());
    return 2;
  }
  auto disc = kamata::v1::DiscGame::open(where);
  if (!disc.ok()) {
    std::printf("ERROR: %s\n", disc.error.c_str());
    return 2;
  }
  const auto selection = replay.value.start.selection;
  auto data = disc.value->raceData(selection);
  auto viewData = disc.value->viewData(selection);
  if (!data.ok() || !viewData.ok()) {
    std::printf("ERROR: the loader: %s\n", (!data.ok() ? data.error : viewData.error).c_str());
    return 2;
  }
  kamata::v4::TraceImage trace;
  std::string error;
  if (!trace.open(argv[1], error)) {
    std::printf("ERROR: %s\n", error.c_str());
    return 2;
  }

  sim::ViewRun run;
  sim::CameraState previousCamera;   // the oracle's camera at the end of the tick before
  Bank previous = bankOf(trace);     // the oracle's bank at the end of the tick before (the image is zero before the first tick)
  std::array<sim::PlayerSecondRecord, sim::kPlayerSecondRecords> previousSpot{};   // the oracle's listener words at the end of the tick before
  Tally spotTally, counterTally, introCounterTally, levelsTally, flagsTally, resetTally, matrixTally, depthTally;
  double worstMatrix = 0, worstScreen = 0, worstDepth = 0;
  std::uint64_t ticks = 0, compared = 0, intro = 0, refused = 0, handedCars = 0, liveLevels = 0;
  unsigned shown = 0;
  std::uint32_t counter = 0;
  std::int32_t introCounter = 0;   // the oracle's flyover counter at the end of the tick before
  while (trace.next(counter)) {
    ++ticks;
    const Bank before = previous;
    previous = bankOf(trace);
    const bool raceExists = trace.read32(sm::kPlayerList) != 0;
    const sim::CameraState oracleCamera = cm::readState(trace);
    const std::uint32_t car = trace.read32(cm::kAllCars);
    const bool wasPosed = previousCamera.posed;
    const sim::CameraState cameraBefore = previousCamera;
    previousCamera = oracleCamera;
    previousCamera.posed = true;   // the flyover's camera is posed from its first tick; before the trace's first the image is zero
    previousCamera.hasOwnNode = trace.read32(sm::kGameMode) == 0;
    const std::int32_t introCounterBefore = introCounter;   // the counter the flyover's tick posed from: the clock's at the end of the tick before
    introCounter = static_cast<std::int32_t>(trace.read32(cm::kIntroClock));
    const auto spotBefore = previousSpot;
    for (std::uint32_t player = 0; player < previousSpot.size(); ++player) previousSpot[player] = cm::readListenerSpot(trace, player);
    if (!raceExists || counter < firstTick || compared >= maxTicks) continue;
    std::vector<std::string> loadProblems;
    auto state = kamata::v1::loadState({trace.ram(), trace.scratchpad()}, loadProblems);
    if (!sim::isViewed(*state) || car == 0) continue;
    const bool introTick = trace.read32(sm::kGameMode) == 0;
    if (introTick && introCounter == 0 && introCounterBefore == 0) continue;   // before the flyover's first tick the menus and the load have the same mode word: no race, no camera
    // What the update left before the draw: the table of the end of t - 1, faded (0x229168), and the reset flags the draw has not taken yet.
    std::array<std::array<sim::TrailLevels, sim::kTrailSlots>, sim::kTrailViews> table{};
    table[0] = before.levels;
    std::array<std::int8_t, sim::kStatusSlotsMax> indices{};
    for (std::size_t i = 0; i < indices.size(); ++i) indices[i] = state->status[i].index;
    std::uint32_t faded = before.counter;
    if (!sim::stepTrailFade(faded, sim::statusSlotsListed(indices), table)) {
      std::printf("ERROR: tick %u: more status slots than the table holds\n", counter);
      return 2;
    }
    for (std::size_t player = 0; player < spotBefore.size(); ++player) {   // what the tree saw; the view stage stores the words the next tick reads
      state->playerSeconds[player].listenerSet = spotBefore[player].listenerSet;
      state->playerSeconds[player].listenerNode = spotBefore[player].listenerNode;
    }
    state->facts.trailLevels = table;
    state->words.trailCounter = faded;
    run.camera = cameraBefore;
    run.camera.posed = wasPosed;
    run.selection = {};
    for (std::size_t s = 0; s < run.trails.rings.size(); ++s) run.trails.rings[s].resetPending = before.reset[s] != 0;
    try {
      std::optional<sim::IntroTick> clock;
      if (introTick) clock = sim::IntroTick{sim::IntroPhase::Running, introCounterBefore};   // the clock's step of the tick, as `stepIntro` leaves it
      run.carFrames = sim::carDrawFrames(*state, *data.value, run.carFrames.serial);   // the tick's draw frames, made by the caller of `stepView`
      sim::stepView(*state, *data.value, viewData.value, run, clock);
    } catch (const sim::SimFault& fault) {
      ++refused;
      if (shown < show) std::printf("tick %u: refused: %s\n", counter, fault.what());
      continue;
    }
    ++compared;
    intro += introTick ? 1 : 0;
    const Bank& after = previous;
    note(spotTally, counter,
         state->playerSeconds[0].listenerSet == previousSpot[0].listenerSet && state->playerSeconds[0].listenerNode == previousSpot[0].listenerNode && state->playerSeconds[1].listenerSet == previousSpot[1].listenerSet,
         "listener: flags " + std::to_string(state->playerSeconds[0].listenerSet) + "," + std::to_string(state->playerSeconds[1].listenerSet) + " node " + std::to_string(state->playerSeconds[0].listenerNode) + " against the oracle's " +
             std::to_string(previousSpot[0].listenerSet) + "," + std::to_string(previousSpot[1].listenerSet) + " node " + std::to_string(previousSpot[0].listenerNode), shown, show);
    note(introTick ? introCounterTally : counterTally, counter, state->words.trailCounter == after.counter,
         "counter " + std::to_string(state->words.trailCounter) + " against the oracle's " + std::to_string(after.counter), shown, show);
    // (the flyover's ticks are compared like the race's: the camera is posed)
    for (std::size_t slot = 0; slot < sim::kTrailSlots; ++slot) {
      const sim::TrailLevels& ours = state->facts.trailLevels[0][slot];
      const sim::TrailLevels& theirs = after.levels[slot];
      note(levelsTally, counter, std::memcmp(ours.levels.data(), theirs.levels.data(), sizeof ours.levels) == 0, "levels of slot " + std::to_string(slot) + " differ", shown, show);
      note(flagsTally, counter, std::memcmp(ours.finished.data(), theirs.finished.data(), sizeof ours.finished) == 0, "finished flags of slot " + std::to_string(slot) + " differ", shown, show);
      note(resetTally, counter, (run.trails.rings[slot].resetPending ? 1 : 0) == (after.reset[slot] != 0 ? 1 : 0), "reset flag of slot " + std::to_string(slot) + " differs", shown, show);
      for (const auto& channel : theirs.levels)
        for (const std::uint8_t level : channel) liveLevels += level != 0 ? 1 : 0;
    }
    if (run.selection.posed) {
      const sim::Projection projection = sim::projectionOf(run.camera, viewData.value.draw.cull.projectionYScale, viewData.value.draw.cull.projectionDepthMax);
      const core::Mat4 toScreen = sim::viewToScreen(projection);
      const float pull = sim::trailPull(projection, viewData.value.draw.cull.trailDepthBias);
      for (std::size_t i = 0; i < run.selection.handedToCarPass.size(); ++i) {
        if (!run.selection.handedToCarPass[i]) continue;
        ++handedCars;
        const std::size_t slot = (*data.value).carBodies[i].player;
        const std::size_t e = run.trails.cars[i].newest;
        core::Mat4 local = run.trails.rings[slot].entries[e].localToView;
        for (core::Vec4& row : local.row) row = {row.x / pull, row.y / pull, row.z / pull, row.w};
        core::Mat4 screen = core::rotateRows(toScreen, local);
        screen.row[3].z += viewData.value.draw.cull.trailDepthBias;
        const core::Mat4& theirs = after.matrices[slot][e];
        const double relative = largestDifference(screen, theirs) / std::max(1.0, largestLane(theirs));
        worstMatrix = std::max(worstMatrix, relative);
        // A lamp's point through the oracle's matrix and through ours (the pulled view-space one, then the projection alone): the same pixel, the same depth.
        const core::Vec4 lamp = {7.69f, -3.88f, 53.94f, 1.0f};
        const core::Vec4 a = core::transform(theirs, lamp), b = core::transform(toScreen, core::transform(run.trails.rings[slot].entries[e].localToView, lamp));
        if (a.w > 0.5f && b.w > 0.5f) {   // a point under half a focal length from the camera plane magnifies the float order of the two products
          const double dx = std::fabs(a.x / a.w - b.x / b.w), dy = std::fabs(a.y / a.w - b.y / b.w), dz = std::fabs(a.z / a.w - b.z / b.w) / std::max(1.0, std::fabs(static_cast<double>(a.z / a.w)));
          worstScreen = std::max({worstScreen, dx, dy});
          worstDepth = std::max(worstDepth, dz);
          note(depthTally, counter, dx < 0.05 && dy < 0.05 && dz < 1e-4, "car " + std::to_string(i) + ": a lamp's pixel differs by " + std::to_string(dx) + ", " + std::to_string(dy) + " and its depth by " + std::to_string(dz) + " (relative)", shown, show);
        }
        note(matrixTally, counter, relative <= kMatrixBound, "car " + std::to_string(i) + " slot " + std::to_string(slot) + " entry " + std::to_string(e) + ": the matrix is " + std::to_string(relative) + " of its largest lane from the oracle's", shown, show);
      }
    }
  }
  const auto line = [](const char* name, const Tally& t) {
    std::printf("%-24s %8llu compared, %llu differ%s\n", name, static_cast<unsigned long long>(t.compared), static_cast<unsigned long long>(t.differing),
                t.differing != 0 ? (", first at tick " + std::to_string(t.firstTick)).c_str() : "");
  };
  std::printf("ticks %llu, compared %llu (%llu in the intro), refused %llu; cars handed to the car pass %llu; oracle levels above zero (race ticks) %llu\n", static_cast<unsigned long long>(ticks),
              static_cast<unsigned long long>(compared), static_cast<unsigned long long>(intro), static_cast<unsigned long long>(refused), static_cast<unsigned long long>(handedCars), static_cast<unsigned long long>(liveLevels));
  line("listener flags and node", spotTally);
  line("counter (race)", counterTally);
  line("counter (intro)", introCounterTally);
  line("levels", levelsTally);
  line("finished flags", flagsTally);
  line("reset flags", resetTally);
  line("matrices", matrixTally);
  line("lamp pixel and depth", depthTally);
  std::printf("worst lamp pixel difference %.3g (pixels of the chip's window, 1/16 of a column), worst relative depth difference %.3g\n", worstScreen, worstDepth);
  std::printf("worst matrix difference, relative to the largest lane: %.3g (bound %.0e)\n", worstMatrix, kMatrixBound);
  const bool equal = spotTally.differing + counterTally.differing + introCounterTally.differing + levelsTally.differing + flagsTally.differing + resetTally.differing + matrixTally.differing + depthTally.differing == 0 && compared > 0;
  return equal ? 0 : 1;
}
