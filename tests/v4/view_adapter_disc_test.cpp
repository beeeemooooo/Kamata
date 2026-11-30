// The precondition of the adapter's wheel step (docs/behaviour/view.md 8): the stage folds a wheel's step about a per-class unit, so the wrapped difference of two
// ticks' angles is the step only while every unit is at most pi. Read from the user's disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD); exit 77 (skipped, never
// passed) without one.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "check.h"
#include "core/angle.h"
#include "load/game_constants_load.h"

int g_failures = 0;

int main() {
  namespace assets = kamata::assets;
  namespace load = kamata::load;
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty()) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::printf("ERROR: %s\n", game.error.c_str());
    return 2;
  }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) {
    std::printf("ERROR: %s\n", bytes.error.c_str());
    return 2;
  }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) {
    std::printf("ERROR: %s\n", image.error.c_str());
    return 2;
  }
  const auto constants = load::loadGameConstants(image.value, game.value->release().loader);
  if (!constants.ok()) {
    std::printf("ERROR: %s\n", constants.error.c_str());
    return 2;
  }
  float largest = 0.0f;
  constexpr std::size_t kCarClasses = 18;   // the classes the cars take (game_constants.h); the table's last two entries are zero and belong to no car
  for (std::size_t carClass = 0; carClass < kCarClasses; ++carClass) {
    const float unit = constants.value.classUnits[carClass];
    CHECK(unit > 0.0f && unit <= kamata::core::kPi);   // the wheel's step stays below half a turn: the wrapped difference is the step
    if (unit > largest) largest = unit;
  }
  std::printf("view adapter disc: largest class unit %.6f (pi %.6f)\n", static_cast<double>(largest), static_cast<double>(kamata::core::kPi));
  if (g_failures != 0) return 1;
  std::printf("view adapter disc tests passed\n");
  return 0;
}
