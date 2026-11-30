// The status report's turntable paths over the user's disc (playtest 4, docs/formats/TURNTABLE_PATH.md): the 21 car paths (R5.ALL 0x346 + model) and the 22 engine paths (0x35B + engine) parse, every car path runs
// 1200 frames by the car's rule (`0x229700`) and every engine path 900 by the engine's (`0x22A078`): the game's turntable count the oracle's W7 trace holds (0x4B0 from tick 1241, 0x384 from 1701). Car 0's path is pinned
// shot by shot (lengths, steps, lamp events) as read on this disc, 2026-11-21. Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <vector>

#include "assets/game_files.h"
#include "assets/turntable_path.h"
#include "check.h"
#include "disc_env.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kFirstCarPath = 0x346, kCarPaths = 21, kFirstEnginePath = 0x35B, kEnginePaths = 22;

}  // namespace

int main() {
  const char* disc = tests::discFromEnvironment();
  if (disc == nullptr) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  auto game = GameFiles::open(std::filesystem::path(disc));
  CHECK(game.ok());
  if (!game.ok()) return 1;
  std::size_t cars = 0, engines = 0, overlapping = 0;
  for (std::uint32_t entry = kFirstCarPath; entry < kFirstEnginePath + kEnginePaths; ++entry) {
    const bool car = entry < kFirstEnginePath;
    const auto file = game.value->archive().readUnpacked(entry);
    CHECK(file.ok());
    if (!file.ok()) continue;
    const auto path = parseTurntablePath(file.value, car);
    CHECK(path.ok());
    if (!path.ok()) {
      std::printf("entry 0x%X: %s\n", entry, path.error.c_str());
      continue;
    }
    if (car) {
      ++cars;
      CHECK(turntableCarFrames(path.value) == 1200);
      for (const TurntableShot& shot : path.value.shots) overlapping += shot.length > shot.step ? 1 : 0;
    } else {
      ++engines;
      CHECK(turntableEngineFrames(path.value) == 900);
      CHECK(path.value.lampEvents.empty());
    }
  }
  std::printf("turntable paths: %zu cars, %zu engines; %zu car shots overlap the next (a dissolve)\n", cars, engines, overlapping);
  CHECK(cars == kCarPaths && engines == kEnginePaths);
  // Car 0: seven shots, four lamp events.
  const auto file = game.value->archive().readUnpacked(kFirstCarPath);
  CHECK(file.ok());
  if (file.ok()) {
    const auto path = parseTurntablePath(file.value, true);
    CHECK(path.ok());
    if (path.ok()) {
      std::vector<std::int32_t> lengths, steps;
      for (const TurntableShot& shot : path.value.shots) {
        lengths.push_back(shot.length);
        steps.push_back(shot.step);
      }
      CHECK((lengths == std::vector<std::int32_t>{150, 280, 270, 230, 300, 290, 120}));
      CHECK((steps == std::vector<std::int32_t>{60, 210, 220, 190, 230, 170, 120}));
      CHECK(path.value.shots[0].from.vectors[0].z == -100.0f && path.value.shots[0].from.scalar == 30.0f);
      CHECK(path.value.lampEvents.size() == 4 && path.value.lampEvents[0].frame == 510 && path.value.lampEvents[0].field == 1 && path.value.lampEvents[0].value == 1);
    }
  }
  if (g_failures == 0) std::printf("turntable path disc tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
