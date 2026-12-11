// The opening cinematic's scene reads its course pictures at the first level (D970): over the disc's own city every textured, mipmapped material of the scene has maxMipLevel 0.
// The race's rule (MipRule::Lifted, the lifted levels) is checked on made-up data in scene_unit. Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <cstdio>

#include "assets/game_files.h"
#include "check.h"
#include "disc_env.h"
#include "host/cinematic_plan.h"
#include "host/cinematic_scene.h"
#include "render/frontend/settings.h"

int g_failures = 0;

using namespace kamata;

int main() {
  const char* disc = tests::discFromEnvironment();
  if (disc == nullptr) {
    std::printf("host_cinematic_scene_mip_disc: skipped, no KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::fprintf(stderr, "%s\n", game.error.c_str());
    return 1;
  }
  const auto loaded = host::cinematicLoadOf(*game.value);
  if (!loaded.ok()) {
    std::fprintf(stderr, "the plan: %s\n", loaded.error.c_str());
    return 1;
  }
  render::Settings settings;
  settings.renderWidth = 160;
  settings.renderHeight = 120;
  auto scene = host::CinematicScene::load(*game.value, loaded.value, settings, 8, std::nullopt);
  if (!scene.ok()) {
    std::fprintf(stderr, "%s\n", scene.error.c_str());
    return 1;
  }
  std::size_t mipmapped = 0, deeper = 0;
  for (const render::Material& m : scene.value->frames().scene().materials) {
    if (m.texture == render::kNoTexture || !m.mipmapped) continue;
    ++mipmapped;
    deeper += m.maxMipLevel != 0 ? 1 : 0;
  }
  CHECK(mipmapped > 0);   // the city has mipmapped pictures (the road of shot 2), so the check looks at something
  CHECK(deeper == 0);
  if (g_failures == 0) std::printf("host_cinematic_scene_mip_disc: all checks passed (%zu mipmapped materials at the first level)\n", mipmapped);
  return g_failures == 0 ? 0 : 1;
}
