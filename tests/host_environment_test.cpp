// The host's environment variables and the room of the menus' floor, without a disc or a GPU: KAMATA_CHARACTER_SKIN and KAMATA_DEBUG_CAMERA_CYCLE are read once by `resolveEnvironment` and a value that is
// not one of theirs is refused, naming the variable and the value; the menus' floor has a transform in a frame for each tile and platform the screens draw.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "check.h"
#include "host/character_skin_policy.h"
#include "host/menu_floor.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "render/frontend/menu_floor_frame.h"

int g_failures = 0;

namespace {

using namespace kamata;

// Null unsets the variable. (On Windows an empty value unsets it too; the reader treats an empty variable as unset, so both platforms read the same.)
#if defined(_WIN32)
void setVariable(const char* name, const char* value) { _putenv_s(name, value == nullptr ? "" : value); }
#else
void setVariable(const char* name, const char* value) {
  if (value == nullptr) unsetenv(name);
  else setenv(name, value, 1);
}
#endif

void thePolicyIsParsed() {
  CHECK(host::characterSkinPolicyOf(nullptr).ok() && host::characterSkinPolicyOf(nullptr).value == host::CharacterSkinPolicy::Auto);
  CHECK(host::characterSkinPolicyOf("").value == host::CharacterSkinPolicy::Auto && host::characterSkinPolicyOf("auto").value == host::CharacterSkinPolicy::Auto);
  CHECK(host::characterSkinPolicyOf("cpu").ok() && host::characterSkinPolicyOf("cpu").value == host::CharacterSkinPolicy::Cpu);
  const auto refused = host::characterSkinPolicyOf("gpu");
  CHECK(!refused.ok() && refused.error.find("KAMATA_CHARACTER_SKIN=gpu") != std::string::npos);
  CHECK(!host::characterSkinPolicyOf("CPU").ok());   // (exact words)
}

void theEnvironmentIsResolvedOrRefused() {
  host::RaceOptions options;
  setVariable("KAMATA_CHARACTER_SKIN", nullptr);
  setVariable("KAMATA_DEBUG_CAMERA_CYCLE", nullptr);
  CHECK(host::resolveEnvironment(options).ok() && options.characterSkin == host::CharacterSkinPolicy::Auto && !options.debugCameraCycle);
  setVariable("KAMATA_CHARACTER_SKIN", "cpu");
  setVariable("KAMATA_DEBUG_CAMERA_CYCLE", "1");
  CHECK(host::resolveEnvironment(options).ok() && options.characterSkin == host::CharacterSkinPolicy::Cpu && options.debugCameraCycle);
  setVariable("KAMATA_CHARACTER_SKIN", "gpu");
  const auto skin = host::resolveEnvironment(options);
  CHECK(!skin.ok() && skin.error.find("KAMATA_CHARACTER_SKIN=gpu") != std::string::npos);
  setVariable("KAMATA_CHARACTER_SKIN", nullptr);
  setVariable("KAMATA_DEBUG_CAMERA_CYCLE", "yes");
  const auto camera = host::resolveEnvironment(options);
  CHECK(!camera.ok() && camera.error.find("KAMATA_DEBUG_CAMERA_CYCLE=yes") != std::string::npos);
  setVariable("KAMATA_DEBUG_CAMERA_CYCLE", "0");
  CHECK(host::resolveEnvironment(options).ok() && !options.debugCameraCycle);
  setVariable("KAMATA_DEBUG_CAMERA_CYCLE", nullptr);
}

void theFloorsRoomIsTheScreens() {
  // The frame holds a transform for each of the floor's tiles and platforms (the executor's room): the screen's tiles a tick and a platform for each of the race's cars.
  CHECK(host::kMenuFloorTilesPerTick == 15 && host::kMenuFloorMaxPlatforms == 14);
  CHECK(render::kMaxMenuFloorTiles == host::kMenuFloorTilesPerTick && render::kMaxMenuFloorPlatforms == host::kMenuFloorMaxPlatforms);
}

}  // namespace

int main() {
  thePolicyIsParsed();
  theEnvironmentIsResolvedOrRefused();
  theFloorsRoomIsTheScreens();
  if (g_failures == 0) std::printf("host_environment: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
