// The sound driver's reverb modes on the user's disc (KAMATA_DISC_FOLDER; skipped with code 77 without it): RSPU2DRV.IRX is the size the release row says, its ten modes read, and modes 2 and 3 (the
// two the game sets, 0x295AF8) hold the values of docs/formats/SOUND_DRIVER.md 3; the host's loader reads the same.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "assets/file_system.h"
#include "assets/game_files.h"
#include "assets/sound/reverb_modes.h"
#include "check.h"
#include "driver_reverb_modes.h"
#include "host/sound_assets.h"
#include "host/sound_wants.h"

int g_failures = 0;

namespace {

using namespace kamata;
using assets::kReverbFieldCount;

constexpr const auto& kModeTwo = test::kDriverModeTwo;
constexpr const auto& kModeThree = test::kDriverModeThree;

bool same(const assets::ReverbMode& mode, std::uint32_t units, const std::array<std::uint16_t, kReverbFieldCount>& fields) {
  if (mode.workUnits != units) return false;
  for (std::size_t f = 0; f < kReverbFieldCount; ++f)
    if (static_cast<std::uint16_t>(mode.fields[f]) != fields[f]) return false;
  return true;
}

}  // namespace

int main() {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  if (folder == nullptr || *folder == 0) {
    std::printf("SKIP assets reverb modes (disc): KAMATA_DISC_FOLDER is not set\n");
    return 77;
  }
  auto game = assets::GameFiles::open(folder);
  CHECK(game.ok());
  if (!game.ok()) return 1;
  const assets::SoundRelease& release = game.value->release().sound;
  const auto file = assets::readWholeFile(game.value->files(), release.driverFile);
  CHECK(file.ok() && file.value.size() == 136157);
  if (!file.ok()) return 1;
  const auto modes = assets::readReverbModes(file.value, release);
  if (!modes.ok()) std::printf("reverb modes: %s\n", modes.error.c_str());
  CHECK(modes.ok());
  if (!modes.ok()) return 1;
  CHECK(modes.value.modes.size() == assets::kReverbModeCount);
  CHECK(same(modes.value.modes[2], 0x3E8, kModeTwo));
  CHECK(same(modes.value.modes[3], 0x908, kModeThree));

  host::SoundWants wants;
  const auto loaded = host::loadSoundAssets(*game.value, wants);
  CHECK(loaded.ok());
  if (loaded.ok()) CHECK(same(loaded.value.reverbModes.modes[2], 0x3E8, kModeTwo) && same(loaded.value.reverbModes.modes[3], 0x908, kModeThree));
  const auto loadedByDefault = host::loadSoundAssets(*game.value, host::SoundWants{});
  CHECK(loadedByDefault.ok() && same(loadedByDefault.value.reverbModes.modes[3], 0x908, kModeThree));   // wanted by default
  const auto direct = host::loadReverbModes(*game.value);
  CHECK(direct.ok() && direct.value.modes.size() == assets::kReverbModeCount);
  wants.reverbModes = false;
  const auto without = host::loadSoundAssets(*game.value, wants);
  CHECK(without.ok() && without.value.reverbModes.empty());   // not wanted: not read

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("assets reverb modes (disc): all checks passed\n");
  return 0;
}
