// The loader's time and its determinism across thread counts, over the user's own disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD; exit 77, skipped, without
// one). `loadRaceData` makes `SimData` for a race of the demo's kind and one of the owner's kind; each is made first alone, then by 1, 2, 4 and 8 threads at once,
// every thread opening the game itself (a `GameFiles` is not shared between threads). Every `SimData` must hash the same as the first, whatever the thread
// count; the wall time of a load alone and of the whole batch are printed (the K2 gate's load time is a figure to read, not an assertion: it depends on the
// machine, docs/K2_PLAN.md section 1). The part of `SimData` that comes from the snapshot, the sound's entry and range tables, is not made and not hashed.
//
//   kamata_load_time [--runs N]
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include "assets/file_system.h"
#include "assets/game_files.h"
#include "core/hash.h"
#include "assets/executable_image.h"
#include "load/race_data_load.h"
#include "sim/sim_data.h"

namespace {

namespace load = kamata::load;
namespace assets = kamata::assets;
namespace sim = kamata::sim;

constexpr int kExitSkip = 77;

template <class T>
std::uint64_t hashOf(const T& value, std::uint64_t seed) {
  static_assert(std::is_trivially_copyable_v<T>);
  return kamata::core::fnv1a64(&value, sizeof value, seed);
}
template <class T>
std::uint64_t hashVector(const std::vector<T>& values, std::uint64_t seed) {
  seed = hashOf(values.size(), seed);
  for (const T& v : values) seed = hashOf(v, seed);
  return seed;
}

// The hash of what the loader makes (not the sound's entry and range tables).
std::uint64_t hashSimData(const sim::SimData& d) {
  std::uint64_t h = kamata::core::kFnvOffset;
  for (const auto& s : d.specs) h = hashOf(s, h);
  for (const auto& s : d.handlings) h = hashOf(s, h);
  for (const auto& s : d.engines) h = hashOf(s, h);
  h = hashVector(d.course.nodes, h);
  h = hashVector(d.course.segments, h);
  h = hashVector(d.course.lanes, h);
  h = hashVector(d.course.flags, h);
  h = hashOf(d.course.ring, h);
  for (const auto& m : d.carModels) h = hashOf(m, h);
  h = hashOf(d.startGrid, h);
  for (const auto& l : d.lineUp) h = hashOf(l, h);
  h = hashOf(d.classCount, h);
  h = hashOf(d.timeLimitMinutes, h);
  h = hashVector(d.rules.timeExtensions, h);
  h = hashOf(d.sound.pan, h);
  h = hashVector(d.atanTable, h);
  return hashOf(d.constants, h);
}

struct Loaded {
  bool ok = false;
  std::string error;
  std::uint64_t hash = 0;
};

// One complete load, as a thread of its own makes it: open the game, read the executable, make the race.
Loaded loadOnce(const std::string& disc, const load::RaceSelection& selection) {
  Loaded out;
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    out.error = game.error;
    return out;
  }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) {
    out.error = bytes.error;
    return out;
  }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) {
    out.error = image.error;
    return out;
  }
  const load::EntryReader readEntry = load::archiveEntryReader(*game.value);
  const auto race = load::loadRaceData(game.value->release(), image.value, selection, readEntry);
  if (!race.ok()) {
    out.error = race.error;
    return out;
  }
  out.ok = true;
  out.hash = hashSimData(*race.value.data);
  return out;
}

double secondsSince(std::chrono::steady_clock::time_point start) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); }

}  // namespace

int main(int argc, char** argv) {
  unsigned runs = 3;
  for (int i = 1; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--runs") == 0) runs = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty()) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return kExitSkip;
  }
  struct Case {
    const char* name;
    load::RaceSelection selection;
  };
  const Case cases[] = {{"demo (mode 8, group 3, ten cars)", {.mode = kamata::core::RaceMode::Demo, .group = 3, .carCount = 10, .computerCars = 10}},
                        {"race (mode 0, group 2, a player and 13 cars)", {.mode = kamata::core::RaceMode::GrandPrix, .classWord = 2, .group = 2, .carCount = 14, .playerCount = 1, .computerCars = 13}}};
  int failures = 0;
  for (const Case& c : cases) {
    std::vector<double> alone;
    Loaded reference;
    for (unsigned r = 0; r < runs; ++r) {
      const auto start = std::chrono::steady_clock::now();
      const Loaded made = loadOnce(disc, c.selection);
      alone.push_back(secondsSince(start));
      if (!made.ok) {
        std::printf("ERROR: %s: %s\n", c.name, made.error.c_str());
        return 2;
      }
      if (r == 0) reference = made;
      else if (made.hash != reference.hash) ++failures;
    }
    std::sort(alone.begin(), alone.end());
    std::printf("%s: SimData hash %s; one load alone: best %.3f s, median %.3f s over %u runs\n", c.name, kamata::core::toHex16(reference.hash).c_str(), alone.front(),
                alone[alone.size() / 2], runs);
    for (const unsigned threads : {1u, 2u, 4u, 8u}) {
      std::vector<Loaded> results(threads);
      const auto start = std::chrono::steady_clock::now();
      std::vector<std::thread> pool;
      for (unsigned t = 0; t < threads; ++t) pool.emplace_back([&, t] { results[t] = loadOnce(disc, c.selection); });
      for (std::thread& t : pool) t.join();
      const double wall = secondsSince(start);
      unsigned equal = 0;
      for (const Loaded& r : results) equal += r.ok && r.hash == reference.hash ? 1u : 0u;
      if (equal != threads) ++failures;
      std::printf("  %u concurrent load%s: %u of %u equal to the first, wall %.3f s\n", threads, threads == 1 ? "" : "s", equal, threads, wall);
    }
  }
  std::printf(failures == 0 ? "all loads equal\n" : "FAILED: %d loads differ\n", failures);
  return failures == 0 ? 0 : 1;
}
