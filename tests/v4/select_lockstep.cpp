// The draw selection in lockstep with the oracle's stock-settings trace (K3 plan 3A; docs/behaviour/draw-select.md): at the end of every tick the selection's inputs are read from
// the oracle's memory (the viewed car's node, the camera's heading, the race's lists, never S1's stage), the stages run, and the results are compared with the words the original's
// draw left in the same memory: the visible block list (0x1DE08A0, the count, the near count and the numbers: integers, exact) and every car's particle permission (+0xD7E).
// The course's lists are the ones the loader makes from the disc, so this also checks the lists the renderer will draw from. The trace is a run of the oracle at stock settings
// (ratio 4:3, car_lod 1, draw_distance 0) whose ranges hold the view blocks (0x1DE0000..0x1DE7FFF) and the cars: `rrv-oracle/local/oracle-out/fs-race-stock`; the hub's course words in it choose the course.
//
//   select_lockstep <ticks.kotk> <disc folder or CHD> [--show K] [--first-tick N]
//   The demo race is not compared: its view is the replay camera's (0x241BB8, K6) and the car it follows is not in the permission rule (docs/behaviour/draw-select.md 3).
//   exit 0 when every compared tick is exact, 1 when one differs, 2 on an error, 77 skipped
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

#include "core/hash.h"
#include "assets/release.h"
#include "load/disc_game.h"
#include "select_memory.h"
#include "sim/draw_select.h"
#include "trace_image.h"

namespace {

namespace sm = kamata::v4::select_memory;
namespace sim = kamata::sim;
constexpr int kExitSkip = 77;
constexpr unsigned kCourses = 15;                    // the courses the disc holds: every one's view data, with its fog row, must load

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: select_lockstep <ticks.kotk> <disc folder or CHD> [--show K]\n");
    return 2;
  }
  unsigned show = 6;
  std::uint32_t firstTick = 2884;   // the first tick the draw ran in (the oracle's tick 2883 ends before it: the permission words are still the set-up's)
  for (int i = 3; i < argc; ++i) {
    if (std::strcmp(argv[i], "--first-tick") == 0 && i + 1 < argc) firstTick = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--show") == 0 && i + 1 < argc) show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  for (int i = 1; i <= 1; ++i) {
    std::ifstream probe(argv[i], std::ios::binary);
    if (!probe) {
      std::printf("SKIP: no file at %s\n", argv[i]);
      return kExitSkip;
    }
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
  {
    // Every course of the disc loads its view data (the fog's jump table decoded from the executable's own stubs for each course's key, the keyframes validated).
    unsigned loaded = 0;
    for (std::int32_t group = 0; group < 7; ++group)
      for (std::int32_t sub = 0; sub < 3; ++sub) {
        kamata::load::RaceSelection pair;
        pair.group = group;
        pair.courseSub = sub;
        if (kamata::assets::courseIndexOf(game.value->release(), group, sub).ok()) {
          const auto view = game.value->viewData(pair);
          if (!view.ok()) {
            std::printf("ERROR: the view data of group %d sub %d: %s\n", group, sub, view.error.c_str());
            return 2;
          }
          ++loaded;
        }
      }
    std::printf("the view data of %u courses loads (light and fog included)\n", loaded);
    if (loaded != kCourses) return 1;
  }
  sim::DrawData data;
  bool haveData = false;
  std::uint64_t ticks = 0, blockTicks = 0, blockExact = 0, particleTicks = 0, particleExact = 0, refused = 0, shiftWrong = 0;
  std::uint64_t firstBlockDifferent = 0, firstParticleDifferent = 0, nearTicks = 0;
  std::uint64_t digest = kamata::core::kFnvOffset;
  unsigned shown = 0, shownBlocks = 0, shownLight = 0;
  std::uint64_t lightTicks = 0, tintExact = 0, matricesExact = 0, firstTintDifferent = 0, firstMatricesDifferent = 0;
  std::uint64_t fogTicks = 0, fogDistancesExact = 0, fogColourTicks = 0, fogColourExact = 0, fogIntroTicks = 0, fogIntroExact = 0, firstFogDifferent = 0, courseKeyWrong = 0;
  unsigned shownFog = 0;
  std::uint32_t courseKey = 0;
  std::uint32_t counter = 0;
  while (trace.next(counter)) {
    ++ticks;
    if (counter < firstTick || trace.read32(sm::kPlayerList) == 0) continue;   // before the draw first ran, or before the race is set up
    if (!haveData) {
      // The race the recording is of: the hub's words in the trace's own memory choose the course (the tree recording's first snapshot is the menu's, not the race's).
      kamata::load::RaceSelection selection;
      selection.group = static_cast<std::int32_t>(trace.read32(sm::kCourseGroup));
      selection.courseSub = static_cast<std::int32_t>(trace.read32(sm::kCourseSub));
      auto view = game.value->viewData(selection);
      if (!view.ok()) {
        std::printf("ERROR: %s\n", view.error.c_str());
        return 2;
      }
      data = std::move(view.value.draw);
      haveData = true;
      courseKey = kamata::assets::courseKeyOf(game.value->release(), selection.group, selection.courseSub);
      std::printf("course group %d sub %d: %zu sections of %zu octants, %zu light records, constants 2pi %.9g, octant %.9g\n", selection.group, selection.courseSub, data.sections(), sim::kVisibilityOctants,
                  data.light.directions.size(), static_cast<double>(data.constants.fullTurn), static_cast<double>(data.constants.octantTurn));
    }
    sim::DrawSelectInput in = sm::readInput(trace);
    if (in.particles.gameMode == 0) in.viewerNode = static_cast<std::int32_t>(trace.read32(sm::kIntroNode));   // the flyover stands at the node its camera was found at (0x241BB8)
    if (trace.read32(sm::kNodeShift) != static_cast<std::uint32_t>(data.nodeShift)) ++shiftWrong;
    // The particle permission: the cars handed to the car pass against each car's word.
    try {
      auto handed = sim::handedToCarPass(in.particles);
      if (in.detail == 3) {   // the two-player race's second view is the last pass of the tick: the permission words are both views' (each player's car is the other's other car), so the first view's list joins it
        sim::ParticleViewInput first = in.particles;
        first.viewer = in.particles.others[0];
        first.others[0] = in.particles.viewer;
        const auto firstHanded = sim::handedToCarPass(first);
        for (std::size_t car = 0; car < handed.size(); ++car) handed[car] = handed[car] || firstHanded[car];
      }
      bool same = true;
      for (std::int32_t car = 0; car < sim::kMaxRaceCars; ++car) {
        const bool theirs = sm::particlesAllowed(trace, car) != 0;
        if (handed[static_cast<std::size_t>(car)] == theirs) continue;
        same = false;
        if (shown < show)
          std::printf("tick %u: car %d particlesAllowed ours %d oracle %d (viewer %d, game mode %d, camera mode %d)\n", counter, car, handed[static_cast<std::size_t>(car)] ? 1 : 0, theirs ? 1 : 0,
                      in.particles.viewer, in.particles.gameMode, in.particles.cameraMode);
      }
      ++particleTicks;
      if (same) {
        ++particleExact;
      } else {
        if (firstParticleDifferent == 0) firstParticleDifferent = counter;
        if (shown < show) ++shown;
      }
    } catch (const sim::SimFault&) {
      ++refused;
    }
    // The light: the tint of every car 0x22AC88 lit (its three colour words, +0x460), and the two matrices the last one left at 0x1DE0EB0 and 0x1DE0D60.
    try {
      std::array<std::int32_t, sim::kMaxRaceCars + 1> lit{};
      std::int32_t count = 0;
      lit[static_cast<std::size_t>(count++)] = in.particles.viewer;
      for (std::int32_t i = 0; i < in.particles.otherCount; ++i) lit[static_cast<std::size_t>(count++)] = in.particles.others[static_cast<std::size_t>(i)];
      bool tintSame = true, matricesSame = true;
      sim::CarLight last;
      for (std::int32_t k = 0; k < count; ++k) {
        const std::uint32_t car = sm::kCarPool + sm::kCarStride * static_cast<std::uint32_t>(lit[static_cast<std::size_t>(k)]);
        const sim::CarLight ours = sim::carLight(data.light, trace.read32(car + sm::kCarNode), sm::readFloat(trace, car + sm::kCarAcross), sm::readFloat(trace, car + sm::kCarFraction));
        for (std::uint32_t lane = 0; lane < 3; ++lane)
          if (static_cast<std::uint32_t>(ours.tint[lane]) != trace.read32(car + sm::kCarTint + 4 * lane)) {
            if (tintSame && shownLight < show) std::printf("tick %u: car %d tint lane %u ours %d oracle %u\n", counter, lit[static_cast<std::size_t>(k)], lane, ours.tint[lane], trace.read32(car + sm::kCarTint + 4 * lane));
            tintSame = false;
          }
        last = ours;
      }
      for (std::uint32_t row = 0; row < 4; ++row)
        for (std::uint32_t lane = 0; lane < 4; ++lane) {
          const kamata::core::Vec4& d = last.directions.row[row];
          const kamata::core::Vec4& c = last.colours.row[row];
          const float dl[4] = {d.x, d.y, d.z, d.w}, cl[4] = {c.x, c.y, c.z, c.w};
          std::uint32_t db, cb;
          std::memcpy(&db, &dl[lane], 4);
          std::memcpy(&cb, &cl[lane], 4);
          if (db != trace.read32(sm::kLightDirections + 16 * row + 4 * lane) || cb != trace.read32(sm::kLightColours + 16 * row + 4 * lane)) matricesSame = false;
        }
      ++lightTicks;
      if (tintSame) ++tintExact;
      else if (firstTintDifferent == 0) firstTintDifferent = counter;
      if (matricesSame) ++matricesExact;
      else if (firstMatricesDifferent == 0) firstMatricesDifferent = counter;
      if (!tintSame || !matricesSame) ++shownLight;
    } catch (const sim::SimFault& fault) {
      ++refused;
      if (shownLight < show) std::printf("tick %u: light refused: %s\n", counter, fault.what());
    }
    // The fog: the two distances at every tick of the draw, the colour (and its copy) at the ticks of the race's own view; the intro's colour is by the intro camera's node (0x241BB8, K6's), which
    // the viewer's node only stands in for, so its ticks are counted apart.
    try {
      if (trace.read32(sm::kFogCourseKey) != courseKey) ++courseKeyWrong;
      const sim::Fog ours = sim::fogAt(data.fog, in.viewerNode, in.nodeCount, in.detail >= 2);   // the layouts 2 and 3 (the two-player race's views) read the split screen's fog columns
      const bool distances = static_cast<std::uint32_t>(ours.nearWord) == trace.read32(sm::kFogNear) && static_cast<std::uint32_t>(ours.farWord) == trace.read32(sm::kFogFar);
      bool colour = true;
      for (std::uint32_t lane = 0; lane < 4; ++lane)
        colour = colour && static_cast<std::uint32_t>(ours.colour[lane]) == trace.read32(sm::kFogColour + 4 * lane) && static_cast<std::uint32_t>(ours.colour[lane]) == trace.read32(sm::kFogColourCopy + 4 * lane);
      ++fogTicks;
      if (distances) ++fogDistancesExact;
      const bool race = in.particles.gameMode != 0;
      (race ? fogColourTicks : fogIntroTicks) += 1;
      if (colour) (race ? fogColourExact : fogIntroExact) += 1;
      if ((!distances || !colour) && firstFogDifferent == 0) firstFogDifferent = counter;
      if ((!distances || !colour) && shownFog < show) {
        ++shownFog;
        std::printf("tick %u: fog ours near %d far %d colour %d %d %d %d, oracle near %u far %u colour %u %u %u %u (node %d of %d)\n", counter, ours.nearWord, ours.farWord, ours.colour[0], ours.colour[1], ours.colour[2], ours.colour[3],
                    trace.read32(sm::kFogNear), trace.read32(sm::kFogFar), trace.read32(sm::kFogColour), trace.read32(sm::kFogColour + 4), trace.read32(sm::kFogColour + 8), trace.read32(sm::kFogColour + 12), in.viewerNode, in.nodeCount);
      }
    } catch (const sim::SimFault& fault) {
      ++refused;
      if (shownFog < show) std::printf("tick %u: fog refused: %s\n", counter, fault.what());
    }
    // The visible blocks, in the flyover from its node and its camera's heading too.
    {
      try {
        const sim::VisibleBlocks ours = sim::selectBlocks(data, in.viewerNode, in.nodeCount, in.heading, in.detail);
        const std::uint32_t count = trace.read32(sm::kVisibleCount), nearCount = trace.read32(sm::kVisibleNear);
        bool same = count == ours.count && nearCount == ours.nearCount;
        for (std::uint32_t i = 0; same && i < ours.count; ++i) same = trace.read32(sm::kVisibleBlocks + 4 * i) == ours.blocks[i];
        for (std::uint32_t i = 0; i < ours.count; ++i) digest = kamata::core::fnv1a64(&ours.blocks[i], sizeof(std::uint16_t), digest);
        ++blockTicks;
        if (ours.nearCount != 0) ++nearTicks;
        if (same) {
          ++blockExact;
        } else {
          if (firstBlockDifferent == 0) firstBlockDifferent = counter;
          if (shownBlocks < show) {
            std::printf("tick %u: blocks ours count %u near %u first %u, oracle count %u near %u first %u (node %d heading %.9g)\n", counter, ours.count, ours.nearCount, ours.blocks[0], count, nearCount,
                        trace.read32(sm::kVisibleBlocks), in.viewerNode, static_cast<double>(in.heading));
            ++shownBlocks;
            // Where the oracle's list is among the course's: a list that starts with the oracle's block numbers.
            for (std::size_t at = 0; at < data.visibility.size(); ++at) {
              const sim::VisibilityList& list = data.visibility[at];
              if (list.count == count && count != 0 && list.blocks.size() >= count) {
                bool match = true;
                for (std::uint32_t i = 0; match && i < count; ++i) match = list.blocks[i] == trace.read32(sm::kVisibleBlocks + 4 * i);
                if (match) std::printf("   the oracle's list is section %zu octant %zu\n", at / sim::kVisibilityOctants, at % sim::kVisibilityOctants);
              }
            }
            const sim::ListSlot slot = sim::listSlotOf(data.constants, in.viewerNode, data.nodeShift, in.nodeCount, in.heading);
            std::printf("   ours: section %d octant %d, node count %d\n", slot.section, slot.octant, in.nodeCount);
          }
        }
      } catch (const sim::SimFault& fault) {
        ++refused;
        if (shownBlocks < show) std::printf("tick %u: refused: %s\n", counter, fault.what());
      }
    }
  }
  if (!trace.problem().empty()) {
    std::printf("ERROR: the trace is damaged: %s\n", trace.problem().c_str());
    return 2;
  }
  std::printf("%llu ticks in the trace (trace hash %016llx): particle permission %llu of %llu exact", static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(trace.traceHash()),
              static_cast<unsigned long long>(particleExact), static_cast<unsigned long long>(particleTicks));
  if (firstParticleDifferent != 0) std::printf(" (first difference at counter %llu)", static_cast<unsigned long long>(firstParticleDifferent));
  {
    std::printf("; visible blocks %llu of %llu exact (%llu ticks with near blocks, digest of our lists %016llx)", static_cast<unsigned long long>(blockExact), static_cast<unsigned long long>(blockTicks),
                static_cast<unsigned long long>(nearTicks), static_cast<unsigned long long>(digest));
    if (firstBlockDifferent != 0) std::printf(" (first difference at counter %llu)", static_cast<unsigned long long>(firstBlockDifferent));
  }
  std::printf("; light: tint of every lit car %llu of %llu exact, the last car's two matrices %llu of %llu exact", static_cast<unsigned long long>(tintExact), static_cast<unsigned long long>(lightTicks),
              static_cast<unsigned long long>(matricesExact), static_cast<unsigned long long>(lightTicks));
  if (firstTintDifferent != 0) std::printf(" (tint differs first at counter %llu)", static_cast<unsigned long long>(firstTintDifferent));
  if (firstMatricesDifferent != 0) std::printf(" (matrices differ first at counter %llu)", static_cast<unsigned long long>(firstMatricesDifferent));
  std::printf("; fog: distances %llu of %llu exact, colour %llu of %llu exact in the race's view and %llu of %llu in the intro's", static_cast<unsigned long long>(fogDistancesExact), static_cast<unsigned long long>(fogTicks),
              static_cast<unsigned long long>(fogColourExact), static_cast<unsigned long long>(fogColourTicks), static_cast<unsigned long long>(fogIntroExact), static_cast<unsigned long long>(fogIntroTicks));
  if (firstFogDifferent != 0) std::printf(" (first difference at counter %llu)", static_cast<unsigned long long>(firstFogDifferent));
  std::printf("; the course word differs from the loader's key in %llu ticks", static_cast<unsigned long long>(courseKeyWrong));
  std::printf("; %llu refused; the node shift word differs from the course file's in %llu ticks\n", static_cast<unsigned long long>(refused), static_cast<unsigned long long>(shiftWrong));
  const bool ok = particleExact == particleTicks && particleTicks != 0 && tintExact == lightTicks && matricesExact == lightTicks && lightTicks != 0 && (blockExact == blockTicks && blockTicks != 0) && shiftWrong == 0 && fogDistancesExact == fogTicks && fogColourExact == fogColourTicks && fogTicks != 0 && courseKeyWrong == 0 && fogIntroExact == fogIntroTicks;
  return ok ? 0 : 1;
}
