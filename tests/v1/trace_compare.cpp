// The first divergence of the race run from the disc against the oracle's stock trace (K3 S2 slice 3, docs/behaviour/pads.md 9). The run is `kamata --race --headless`'s (the loader's data,
// `setup`, the replay, no sound, no oracle input); the reference is a tick trace of the stock oracle (`ticks.kotk`, delta mode over the ranges K0 and R0 chose: the cars, the
// race words and the pads are inside them), replayed onto the memory image of a tree recording's first call so that `loadState` reads the oracle's state at the end of every tick.
// Every `State` field of the cars, the race record, the data section's words and the pad records is compared at every tick but the ones the plan's Reversal leaves out. The
// first tick at which one differs, the field and its values, and for each field the first tick it differs, are printed.
//
//   v1_trace_compare <replay.krpl> <ticks.kotk> <tree.kotr> [--ticks N] [--show K] [--keep-stream]
//   exit 0 when no compared field differs at any tick, 1 when one does (a measurement, not a failure of the run), 2 an error, 77 no file or no disc
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/replay.h"
#include "disc_race_data.h"
#include "host/race_start.h"
#include "host/replay_input.h"
#include "read_file.h"
#include "sim/events.h"
#include "sim/race_run.h"
#include "sim/setup.h"
#include "sim_image.h"
#include "state_walk.h"
#include "trace_fields.h"
#include "trace_image.h"

namespace {

namespace sim = kamata::sim;
namespace v1 = kamata::v1;
namespace host = kamata::host;

using namespace kamata::v1::trace;

}  // namespace

int main(int argc, char** argv) {
  const char *replayPath = nullptr, *tracePath = nullptr, *treePath = nullptr;
  std::size_t maxTicks = static_cast<std::size_t>(-1), show = 12;
  std::uint32_t offset = 0;  // the trace's tick that is the end of the replay's record t is frameWordStart + t + offset
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--ticks") == 0 && i + 1 < argc) maxTicks = static_cast<std::size_t>(std::strtoull(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--offset") == 0 && i + 1 < argc) offset = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10));
    else if (std::strcmp(argv[i], "--keep-stream") == 0) g_keepStream = true;
    else if (std::strcmp(argv[i], "--show") == 0 && i + 1 < argc) show = static_cast<std::size_t>(std::strtoull(argv[++i], nullptr, 10));
    else if (!replayPath) replayPath = argv[i];
    else if (!tracePath) tracePath = argv[i];
    else treePath = argv[i];
  }
  if (!treePath) {
    std::printf("usage: v1_trace_compare <replay.krpl> <ticks.kotk> <tree.kotr> [--ticks N] [--show K]\n");
    return 2;
  }
  std::vector<std::uint8_t> replayBytes, traceBytes, treeBytes;
  const std::string where = v1::discFromEnvironment();
  if (!v1::readFileBytes(replayPath, replayBytes) || !v1::readFileBytes(tracePath, traceBytes) || !v1::readFileBytes(treePath, treeBytes) || where.empty()) {
    std::printf("SKIP: needs the three files and KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  const auto replay = host::openPadDriverReplay(replayBytes);
  if (!replay.ok()) {
    std::printf("ERROR: the replay: %s\n", replay.error.c_str());
    return 2;
  }
  const host::RaceStart& start = replay.value.start;
  auto disc = v1::DiscGame::open(where);
  if (!disc.ok()) {
    std::printf("ERROR: %s\n", disc.error.c_str());
    return 2;
  }
  auto data = disc.value->raceData(start.selection);
  if (!data.ok()) {
    std::printf("ERROR: the loader: %s\n", data.error.c_str());
    return 2;
  }

  // The memory image: the first call of the tree recording, then the trace's deltas over it (the one checked reader of the trace, D70).
  v1::TraceImage image;
  if (const std::string problem = image.open(traceBytes, treeBytes); !problem.empty()) {
    std::printf("ERROR: %s: %s\n", tracePath, problem.c_str());
    return 2;
  }
  std::vector<Range> ranges;
  for (const v1::TraceRange& r : image.ranges()) ranges.push_back({r.address, r.length});

  auto view = disc.value->viewData(start.selection);
  if (!view.ok()) {
    std::printf("ERROR: the view's data: %s\n", view.error.c_str());
    return 2;
  }
  auto state = std::make_unique<sim::SimState>();
  sim::ViewRun viewRun;
  sim::Events events;
  std::size_t t = 0;
  std::map<std::string, std::pair<std::uint32_t, Difference>> first;  // per field (the record's number dropped): the first tick and the values
  std::uint32_t firstTick = 0, comparedTicks = 0;
  std::size_t comparedFields = 0, denormalTicks = 0;
  std::uint32_t firstOff = 0, firstFar = 0;
  std::string firstOffWhere, firstFarWhere;  // field comparisons made, over all ticks
  std::vector<std::string> loaderErrors;
  try {
    sim::Events setUpEvents;   // the set-up's sound requests: this comparison reads the cars' words, not the driver's calls
    sim::setup(*state, *data.value, start.config, start.seed, setUpEvents);
    for (std::uint32_t tick = 0; image.next(); ++tick) {
      if (tick < start.frameWordStart + offset || t >= replay.value.replay.tickCount() || t >= maxTicks) continue;
      if (tick != start.frameWordStart + offset + t) continue;
      const auto input = host::tickInputOf(replay.value, t);
      if (!input.ok()) {
        std::printf("ERROR: %s\n", input.error.c_str());
        return 2;
      }
      events.clear();
      sim::stepViewedRaceTick(*state, *data.value, view.value, viewRun, replay.value.setups, input.value, events);
      ++t;
      if (t == 1) continue;  // record 0 is the tick before the first call: the trace's tick `frameWordStart` is its end
      const auto theirs = v1::loadState(image.memory(), loaderErrors);
      ++comparedTicks;
      for (const Difference& d : differences(*state, *theirs, ranges, sim::isViewed(*state), comparedFields)) {
        if (d.flush || d.tiny) {
          ++denormalTicks;
          continue;
        }
        if (d.where.rfind("car ", 0) == 0 && d.where.find(" carPosition") != std::string::npos && d.size > 0.001f && firstOff == 0) {
          firstOff = tick;
          firstOffWhere = d.where + ", " + std::to_string(d.size) + " m";
        }
        if (d.where.rfind("car ", 0) == 0 && d.where.find(" carPosition") != std::string::npos && d.size > 1.0f && firstFar == 0) {
          firstFar = tick;
          firstFarWhere = d.where + ", " + std::to_string(d.size) + " m";
        }
        if (firstTick == 0) firstTick = tick;
        std::string key;  // the record's number dropped
        for (std::size_t at = 0; at < d.where.size();) {
          const std::size_t end = d.where.find(' ', at);
          const std::string word = d.where.substr(at, end == std::string::npos ? std::string::npos : end - at);
          if (word.find_first_not_of("0123456789") != std::string::npos) key += (key.empty() ? "" : " ") + word;
          at = end == std::string::npos ? d.where.size() : end + 1;
        }
        first.emplace(key, std::make_pair(tick, d));
      }
    }
  } catch (const sim::SimFault& fault) {
    std::printf("a function refused at record %zu: %s\n", t, fault.what());
    return 1;
  }
  if (!image.error().empty()) {
    std::printf("ERROR: %s\n", image.error().c_str());
    return 2;
  }
  std::printf("%u ticks compared, %zu field comparisons (%zu a tick: the fields the trace's ranges cover); ", comparedTicks, comparedFields, comparedTicks != 0 ? comparedFields / comparedTicks : 0, comparedTicks, start.frameWordStart + offset + 1, start.frameWordStart + offset + static_cast<std::uint32_t>(t) - 1);
  if (first.empty()) {
    std::printf("no compared field differs at any tick\n");
    return 0;
  }
  std::printf("the first divergence is at tick %u\n", firstTick);
  std::printf("  a car's position first differs by more than 1 mm at tick %u (%s), by more than 1 m at tick %u (%s); %zu field differences were a flush or tiny, below 1e-30 (arithmetic.md 6.12, D28: not counted)\n", firstOff, firstOffWhere.c_str(), firstFar, firstFarWhere.c_str(), denormalTicks);
  std::vector<std::pair<std::uint32_t, std::string>> order;
  for (const auto& [key, v] : first) order.emplace_back(v.first, key);
  std::sort(order.begin(), order.end());
  std::printf("%zu fields differ at some tick (first tick, field, ours, theirs):\n", order.size());
  for (std::size_t i = 0; i < order.size() && i < show; ++i) {
    const auto& v = first[order[i].second];
    std::printf("  %6u  %-44s ours %s  theirs %s\n", v.first, v.second.where.c_str(), v.second.ours.c_str(), v.second.theirs.c_str());
  }
  return 1;
}
