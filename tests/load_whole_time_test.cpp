// The whole load of a race from the user's own disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD; exit 77, skipped, without one): K2 gate item 5, a figure to be at most 4.0 seconds
// from the CHD. `load::DiscGame` opens the game and reads the executable; `raceData` makes `SimData`; `renderAssets` lifts the course (geometry, props, textures expanded to
// 8-bit RGBA with their mip levels), the cars' models and their painted texture files, on the threads given. Each stage is timed; the whole is the sum of the stages of the
// run that gave the best total. The render assets must be the same on 1 and N threads (their digest). With KAMATA_LOAD_LIMIT_SECONDS the best total must not exceed it.
//
//   kamata_load_whole_time [--runs N] [--threads N]
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "assets/render_assets.h"
#include "core/hash.h"
#include "load/disc_game.h"

namespace {

namespace load = kamata::load;
namespace assets = kamata::assets;

constexpr int kExitSkip = 77;

double secondsSince(std::chrono::steady_clock::time_point start) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); }

std::uint64_t mix(std::uint64_t h, std::uint64_t v) { return kamata::core::fnv1a64(&v, sizeof v, h); }

// A digest of what the renderer is given: the textures by key (levels and words), the number of materials, the meshes' sizes, and the cars' textures.
std::uint64_t digestOf(const assets::RenderAssets& a) {
  std::uint64_t h = kamata::core::kFnvOffset;
  for (const assets::CourseTexture& texture : a.courseTextures.textures()) {   // indexed until the renderer expands them (docs/status/k8/memory.md P1)
    for (const auto& level : texture.levels) {
      h = mix(h, level.width);
      h = mix(h, level.height);
      h = kamata::core::fnv1a64(level.indices.data(), level.indices.size(), h);
      h = kamata::core::fnv1a64(level.palette.data(), level.palette.size() * sizeof(std::uint32_t), h);
      h = kamata::core::fnv1a64(level.colours.data(), level.colours.size() * sizeof(std::uint32_t), h);
    }
  }
  h = mix(h, a.materials.rows().size());
  for (const auto& block : a.course.geometry.blocks) {
    for (const auto& pass : block.passes) h = mix(mix(h, pass.mesh.vertices.size()), pass.mesh.indices.size());
  }
  for (const auto& [model, geometry] : a.carModels) h = mix(mix(h, static_cast<std::uint64_t>(model)), geometry.body.size() + geometry.wheels.size() + geometry.trails.size());
  for (const auto& texture : a.carTextures) {
    h = mix(mix(h, texture.width), texture.height);
    for (const auto& level : texture.levels) h = kamata::core::fnv1a64(level.data(), level.size() * sizeof(std::uint32_t), h);
  }
  for (const assets::RenderCar& car : a.cars) {
    for (const auto& states : car.levels) {
      for (const assets::RenderCarState& state : states) {
        h = mix(mix(h, state.chainsPlayed), state.textures.size());
        for (const auto& [key, index] : state.textures) h = mix(mix(h, key.base), index);
      }
    }
  }
  return h;
}

struct Stages {
  double open = 0, race = 0, render = 0;
  double total() const { return open + race + render; }
};

}  // namespace

int main(int argc, char** argv) {
  unsigned runs = 2, threads = 8;
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--runs") == 0) runs = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
    if (std::strcmp(argv[i], "--threads") == 0) threads = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty()) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return kExitSkip;
  }
  // The owner's recorded race: course group 2 (the course of key 6), the first player and 13 computer cars.
  load::RaceSelection selection{.mode = kamata::core::RaceMode::GrandPrix, .classWord = 2, .group = 2, .courseSub = 0, .carCount = 14, .playerCount = 1, .computerCars = 13};
  selection.players[0].ownColours = {{{163, 48, 32}, {190, 190, 190}, {20, 20, 20}, {20, 20, 20}}};
  selection.players[0].number = 99;
  selection.players[0].colour = -1;

  std::uint64_t reference = 0;
  Stages best;
  best.open = best.race = best.render = 1e9;
  for (unsigned r = 0; r < runs; ++r) {
    Stages stages;
    auto start = std::chrono::steady_clock::now();
    auto game = load::DiscGame::open(disc);
    stages.open = secondsSince(start);
    if (!game.ok()) {
      std::printf("ERROR: open: %s\n", game.error.c_str());
      return 2;
    }
    start = std::chrono::steady_clock::now();
    auto race = game.value->raceData(selection);
    stages.race = secondsSince(start);
    if (!race.ok()) {
      std::printf("ERROR: race data: %s\n", race.error.c_str());
      return 2;
    }
    start = std::chrono::steady_clock::now();
    auto made = game.value->renderAssets(selection, race.value.entries, threads);
    stages.render = secondsSince(start);
    if (!made.ok()) {
      std::printf("ERROR: render assets: %s\n", made.error.c_str());
      return 2;
    }
    const std::uint64_t digest = digestOf(made.value);
    std::printf("run %u (%u threads): open %.3f s, race data %.3f s, render assets %.3f s, total %.3f s; %zu textures, %zu materials, %zu car textures, digest %s\n", r, threads, stages.open,
                stages.race, stages.render, stages.total(), made.value.courseTextures.size(), made.value.materials.rows().size(), made.value.carTextures.size(),
                kamata::core::toHex16(digest).c_str());
    if (r == 0) {
      reference = digest;
      auto game1 = load::DiscGame::open(disc);
      auto race1 = game1.ok() ? game1.value->raceData(selection) : decltype(race)::failure(game1.error);
      auto one = race1.ok() ? game1.value->renderAssets(selection, race1.value.entries, 1) : decltype(made)::failure(race1.error);
      if (!one.ok() || digestOf(one.value) != digest) {
        std::printf("FAILED: the render assets differ on 1 thread%s%s\n", one.ok() ? "" : ": ", one.ok() ? "" : one.error.c_str());
        return 1;
      }
    } else if (digest != reference) {
      std::printf("FAILED: the render assets differ between runs\n");
      return 1;
    }
    if (stages.total() < best.total()) best = stages;
  }
  std::printf("best whole load: %.3f s (open %.3f, race data %.3f, render assets %.3f)\n", best.total(), best.open, best.race, best.render);
  if (const char* limit = std::getenv("KAMATA_LOAD_LIMIT_SECONDS"); limit && *limit && best.total() > std::strtod(limit, nullptr)) {
    std::printf("FAILED: over the limit of %s s\n", limit);
    return 1;
  }
  return 0;
}
