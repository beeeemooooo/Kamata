// The demo camera in lockstep with the oracle (docs/behaviour/demo-camera.md 6): over the first demo race of the attract loop the camera's records are set from the oracle's end of tick t - 1, the stage
// (`stepDemoCameraStage`) takes the tick's inputs from the end of tick t (the cars of the race, the race's words, the pad), one step, and its words are compared with the oracle's at the end of tick t,
// bit for bit: the demo's own block (the mode, the wrong-way flag, the two records, the followed car, the timer, the mask, the node, the sound driver's two bytes) and the camera block (focal, near, far, angles,
// eye, the world-to-view matrix). The trace is `fs-demo-stock` (`rrv-oracle/local/oracle-out`: the full-state ranges at stock settings, ticks 4602 to 11801 are the demo). The camera path and the course
// are the user's disc's.
//
// The random switch of the followed car draws from the C library's `rand`, whose state the trace does not hold (it lives in a heap record outside the ranges). At a tick where the oracle's car changes, the
// stage is given a stream whose one draw makes the oracle's choice (the draw that the choice implies modulo `cars - 1`; the check that the stage draws exactly once at that tick and never otherwise is the
// stream's state); at every other tick the stream holds a state whose draw would change the car, so a switch the oracle did not make is found. Labelled [assumed] in the document: the choice of the car
// is not checked against a real stream.
//
// With --listener the listener pose the silent branch of 0x2169E0 stores after the camera (`sim::shotListenerPose` / `carListenerPose`: the eye during a shot, else the race's first place) is compared too, with the oracle's table at 0x1E37370
// (the demo's and the replay's sound hear it in the next tick; playtest 4, 1).
//
//   demo_camera_lockstep <ticks.kotk> <disc folder or CHD> [--first-tick N] [--last-tick N] [--show K] [--listener]
//   exit 0 when every compared tick is exact, 1 when one differs, 2 on an error, 77 skipped
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "camera_memory.h"
#include "camera_words.h"
#include "core/hash.h"
#include "core/library_random.h"
#include "disc_race_data.h"
#include "load/disc_game.h"
#include "sim/demo_camera_step.h"
#include "sim/race_mode_rules.h"
#include "sim/silent_listener.h"
#include "trace_image.h"

namespace {

namespace cm = kamata::v4::camera_memory;
using kamata::v4::bitsOf;
using kamata::v4::Compared;
using kamata::v4::compared;

constexpr int kExitSkip = 77;

// The last first tick at which the oracle's word 0x333B60 (the free view 3's drift step) is still the one the executable left, as the loader reads it (`driftStepAtLoad`): the check of the two is made for a run that starts
// at or before this tick. The recordings are taken to hold no cut of the free view 3 before it (the cut flips the word's sign); a run starting later may meet a word the game has flipped already, which proves nothing about the loader.
constexpr std::uint32_t kLastTickOfLoadedDriftStep = 4262;

// The demo's own words in the order they are compared. The cut notice is compared as "set this tick": the sound driver clears it between the camera's ticks.
Compared demoWords(const kamata::sim::DemoCameraState& s) {
  Compared c;
  const auto add = [&](const std::string& name, std::uint32_t value) { c.words.push_back({name, value}); };
  add("demo.mode", static_cast<std::uint32_t>(s.mode));
  add("demo.wrongWay", s.wrongWay ? 1u : 0u);
  for (std::size_t i = 0; i < s.records.size(); ++i) {
    const std::string name = "demo.record" + std::to_string(i);
    const kamata::sim::DemoRecord& r = s.records[i];
    add(name + ".state", static_cast<std::uint32_t>(r.state));
    add(name + ".picked", r.picked ? 1u : 0u);
    add(name + ".counter", static_cast<std::uint32_t>(r.counter));
    add(name + ".eased", bitsOf(r.eased));
    add(name + ".section", r.section);
    add(name + ".entry", r.entry);
  }
  add("demo.car", static_cast<std::uint32_t>(s.car));
  add("demo.timer", static_cast<std::uint32_t>(s.timer));
  add("demo.disabled", s.disabled);
  add("demo.node", static_cast<std::uint32_t>(s.node));
  add("freeTrack.drift", bitsOf(s.freeTrack.drift));
  add("freeTrack.heading", bitsOf(s.freeTrack.heading));
  add("freeTrack.idle", static_cast<std::uint32_t>(s.freeTrack.idle));
  add("freeTrack.distance", bitsOf(s.freeTrack.distance));
  add("freeTrack.driftStep", bitsOf(s.freeTrack.driftStep));
  add("demo.cutNotice", s.cutNotice);
  add("demo.shotNotice", s.shotNotice);
  return c;
}

// The multiplicative inverse of the generator's multiplier modulo 2^32, by Newton's iteration: x = x (2 - a x), five rounds from x = a.
std::uint32_t inverseMultiplier() {
  const std::uint32_t a = 0x41C64E6Du;
  std::uint32_t x = a;
  for (int i = 0; i < 5; ++i) x *= 2u - a * x;
  return x;
}

// A stream whose next draw is `value` (31 bits): the state before it is the inverse step of the recurrence.
kamata::core::LibraryRandomStream streamDrawing(std::uint32_t value) {
  return {(value - 0x3039u) * inverseMultiplier()};
}

// How many draws lead from `start` to `end` (a tick makes at most three: the switch and the shake's pair), or -1 when `end` is not within them.
int drawsBetween(kamata::core::LibraryRandomStream start, const kamata::core::LibraryRandomStream& end) {
  for (int draws = 0; draws <= 3; ++draws) {
    if (start.state == end.state) return draws;
    static_cast<void>(start.value());
  }
  return -1;
}

}  // namespace

int main(int argc, char** argv) {
  namespace load = kamata::load;
  if (argc < 3) {
    std::printf("usage: demo_camera_lockstep <ticks.kotk> <disc folder or CHD> [--first-tick N] [--last-tick N] [--show K] [--print-free-track]\n");
    return 2;
  }
  std::uint32_t firstTick = 4602, lastTick = 11801;
  unsigned show = 8;
  bool printFreeTrack = false;   // --print-free-track: the free view 3's data words as the loader reads them
  bool checkListener = false;    // --listener: the listener pose `0x2169E0(0, 0)` stores after the camera (`sim::shotListenerPose` / `carListenerPose`) against the oracle's table at 0x1E37370 at the end of the tick
  for (int i = 3; i < argc; ++i) {
    if (std::strcmp(argv[i], "--print-free-track") == 0) printFreeTrack = true;
    if (std::strcmp(argv[i], "--listener") == 0) checkListener = true;
  }
  for (int i = 3; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--first-tick") == 0) firstTick = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--last-tick") == 0) lastTick = static_cast<std::uint32_t>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--show") == 0) show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  {
    std::ifstream probe(argv[1], std::ios::binary);
    if (!probe) {
      std::printf("SKIP: no trace at %s\n", argv[1]);
      return kExitSkip;
    }
  }
  auto opened = load::DiscGame::open(argv[2]);
  if (!opened.ok()) {
    std::printf("SKIP: %s\n", opened.error.c_str());
    return kExitSkip;
  }
  kamata::v4::TraceImage trace;
  std::string error;
  if (!trace.open(argv[1], error)) {
    std::printf("ERROR: %s\n", error.c_str());
    return 2;
  }
  std::unique_ptr<kamata::sim::ViewData> view;
  std::unique_ptr<kamata::sim::SimData> data;
  kamata::sim::DemoCameraState before;
  kamata::sim::CameraState beforeCamera;
  std::uint64_t compareTicks = 0, exact = 0, different = 0, firstDifferent = 0, switches = 0, wrongDraws = 0, listenerTicks = 0, listenerShotTicks = 0;
  std::uint64_t digest = kamata::core::kFnvOffset;
  std::map<std::string, std::uint64_t> byWord;
  unsigned shown = 0;
  std::uint32_t counter = 0, first = 0, last = 0;
  while (trace.next(counter)) {
    const std::uint32_t carCount = trace.read32(cm::kCarCount);
    const kamata::sim::CameraState oracleCamera = cm::readState(trace);
    if (carCount != 0 && !view && counter + 1 >= firstTick && counter <= lastTick) {   // loaded one tick early, so that the first compared tick has `before` decoded with the path
      {
        const kamata::load::RaceSelection selection = kamata::v1::selectionOf(trace.ram());
        auto v = opened.value->viewData(selection);
        auto r = opened.value->raceData(selection);
        if (!v.ok() || !r.ok()) {
          std::printf("ERROR: the race the trace holds: %s\n", v.ok() ? r.error.c_str() : v.error.c_str());
          return 2;
        }
        view = std::make_unique<kamata::sim::ViewData>(std::move(v.value));
        data = std::move(r.value.data);
        // The trace holds the free view 3's state words and the drift step's word but not its data block: the loader's `driftStepAtLoad` is checked against the oracle's 0x333B60 at the first tick of the
        // run (the word has not been written before the first cut), the data words are printed on request (`--print-free-track`, as the loader reads them from the executable).
        if (bitsOf(view->camera.freeTrack.driftStepAtLoad) != bitsOf(cm::readFloat(trace, cm::kFreeTrackDriftStep)) && firstTick <= kLastTickOfLoadedDriftStep) {
          std::printf("ERROR: the loader's initial drift step %08x is not the oracle's word 0x333B60 (%08x)\n", bitsOf(view->camera.freeTrack.driftStepAtLoad), bitsOf(cm::readFloat(trace, cm::kFreeTrackDriftStep)));
          return 2;
        }
        if (printFreeTrack) {
          const auto block = kamata::sim::freeTrackBlock(std::as_const(view->camera.freeTrack));
          for (std::size_t i = 0; i < block.size(); ++i) std::printf("freeTrack[%zu] %.9g %08x\n", i, *block[i], bitsOf(*block[i]));
          std::printf("freeTrack[quadLaneScale] %.9g %08x\n", view->camera.freeTrack.quadLaneScale, bitsOf(view->camera.freeTrack.quadLaneScale));
          std::printf("freeTrack[driftStepAtLoad] %.9g %08x\n", view->camera.freeTrack.driftStepAtLoad, bitsOf(view->camera.freeTrack.driftStepAtLoad));
        }
      }
    }
    if (counter >= firstTick && counter <= lastTick && carCount != 0) {
      // The words the tick's step reads, at the end of the tick: the cars, the hub's words, the pad.
      std::vector<kamata::sim::DemoCar> cars;
      for (std::uint32_t i = 0; i < carCount; ++i) cars.push_back(cm::readDemoCar(trace, trace.read32(cm::kAllCars + 4 * i)));
      kamata::sim::DemoCameraInput in;
      in.raceMode = kamata::sim::checkedRaceMode(static_cast<std::int32_t>(trace.read32(cm::kRaceMode)));
      in.reverse = static_cast<std::int32_t>(trace.read32(cm::kReverse));
      in.positionScale = cm::readFloat(trace, cm::kPositionScale);
      in.pad = cm::readDemoPad(trace);
      in.frameWord = trace.read32(cm::kFrameWord);
      in.timeStep = cm::readFloat(trace, cm::kTimeStep);
      in.atanTable = data->atanTable;
      in.locate = data->constants.locate;   // the loaded value: the trace does not hold the data section
      in.cars = cars;
      const kamata::sim::DemoCameraState oracle = cm::readDemoState(trace, view->demo);
      // The random draw: the stage must make exactly one where the oracle's car changed, and none elsewhere.
      const bool switched = oracle.car != before.car;
      const std::int32_t others = carCount > 2 ? static_cast<std::int32_t>(carCount) - 1 : 1;
      const std::int32_t count = static_cast<std::int32_t>(carCount);
      kamata::core::LibraryRandomStream random = switched ? streamDrawing(static_cast<std::uint32_t>(((oracle.car - before.car - 1) % count + count) % count)) : streamDrawing(others);   // a value whose residue changes the car
      const kamata::core::LibraryRandomStream start = random;
      kamata::sim::DemoCameraState ours = before;
      ours.cutNotice = 0;   // the sound driver has cleared the byte since
      kamata::sim::CameraState oursCamera = beforeCamera;
      kamata::sim::ShakeState shakeScratch;   // no shot of the four demos shakes
      kamata::sim::stepDemoCameraStage(ours, oursCamera, view->demo, data->course, view->camera, in, random, shakeScratch);
      // A shot with the shake draws two values a tick (D1132), so the switch is the odd draw: one where the car changed, none elsewhere, besides the shake's pair.
      const int draws = drawsBetween(start, random);
      if (draws < 0 || (draws % 2 == 1) != switched) ++wrongDraws;
      if (switched) ++switches;
      Compared a = demoWords(ours), b = demoWords(oracle);
      const Compared ca = compared(oursCamera, false), cb = compared(oracleCamera, false);
      a.words.insert(a.words.end(), ca.words.begin(), ca.words.end());
      b.words.insert(b.words.end(), cb.words.begin(), cb.words.end());
      if (checkListener) {   // the silent branch's pose: the camera's eye during a shot, else the race's first place (`allCars[0]`: +0x10 and +0xD0), the angles negated
        const std::uint32_t firstPlace = trace.read32(cm::kAllCars);
        const kamata::sim::ListenerPose pose = kamata::sim::demoShotShows(ours) ? kamata::sim::shotListenerPose(oursCamera)
                                                                                 : kamata::sim::carListenerPose(oursCamera, cm::readVec4(trace, firstPlace + cm::kCarPosition), cm::readVec4(trace, firstPlace + cm::kCarVelocity));
        const auto add = [](Compared& c, const std::string& name, const kamata::core::Vec4& v) {
          const float lanes[4] = {v.x, v.y, v.z, v.w};
          for (int k = 0; k < 4; ++k) c.words.push_back({name + "." + "xyzw"[k], bitsOf(lanes[k])});
        };
        add(a, "listener.position", pose.position);
        add(a, "listener.direction", pose.direction);
        add(a, "listener.velocity", pose.velocity);
        add(b, "listener.position", oracleCamera.listener.position);
        add(b, "listener.direction", oracleCamera.listener.direction);
        add(b, "listener.velocity", oracleCamera.listener.velocity);
        ++listenerTicks;
        if (kamata::sim::demoShotShows(ours)) ++listenerShotTicks;   // the eye branch; the others are the first place's
      }
      bool same = true;
      for (std::size_t i = 0; i < a.words.size(); ++i) {
        digest = kamata::core::fnv1a64(&b.words[i].second, sizeof(std::uint32_t), digest);
        if (a.words[i].second == b.words[i].second) continue;
        same = false;
        ++byWord[a.words[i].first];
        if (shown < show) std::printf("tick %u: %s ours %08x oracle %08x\n", counter, a.words[i].first.c_str(), a.words[i].second, b.words[i].second);
      }
      if (!same && shown < show) ++shown;
      if (compareTicks == 0) first = counter;
      last = counter;
      ++compareTicks;
      if (same) ++exact;
      else {
        if (different == 0) firstDifferent = counter;
        ++different;
      }
    }
    // The oracle's block at the end of this tick is the next tick's start. The first demo tick starts from the block as the game left it before the demo: the zero block (the demo's own words are all 0 at
    // tick 4601, observed), and the camera block as it is.
    before = cm::readDemoState(trace, view ? view->demo : kamata::sim::DemoPath{});
    beforeCamera = oracleCamera;
    beforeCamera.posed = true;
    beforeCamera.hasOwnNode = true;
  }
  if (!trace.problem().empty()) {
    std::printf("ERROR: the trace is damaged: %s\n", trace.problem().c_str());
    return 2;
  }
  std::printf("%llu demo ticks compared (counters %u to %u; trace hash %016llx): %llu exact, %llu differ", static_cast<unsigned long long>(compareTicks), first, last, static_cast<unsigned long long>(trace.traceHash()),
              static_cast<unsigned long long>(exact), static_cast<unsigned long long>(different));
  if (different != 0) std::printf(" (first at counter %llu)", static_cast<unsigned long long>(firstDifferent));
  std::printf("\n%llu switches of the followed car (the stage drew exactly where the oracle switched: %llu ticks where it did not)\noracle words digest %016llx\n", static_cast<unsigned long long>(switches),
              static_cast<unsigned long long>(wrongDraws), static_cast<unsigned long long>(digest));
  for (const auto& [name, count] : byWord) std::printf("  %-28s %llu ticks\n", name.c_str(), static_cast<unsigned long long>(count));
  if (checkListener)
    std::printf("listener pose compared at %llu ticks (in the counts above): %llu with a shot showing (the camera's eye), %llu the first place's car\n", static_cast<unsigned long long>(listenerTicks),
                static_cast<unsigned long long>(listenerShotTicks), static_cast<unsigned long long>(listenerTicks - listenerShotTicks));
  return different == 0 && wrongDraws == 0 && compareTicks != 0 && (!checkListener || listenerTicks != 0) ? 0 : 1;
}
