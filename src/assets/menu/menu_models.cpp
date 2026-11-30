#include "assets/menu/menu_models.h"

#include <string>
#include <utility>

#include "assets/release.h"

namespace kamata::assets {

core::Outcome<MenuModels> readMenuModels(GameFiles& game, const ExecutableImage& image) {
  using Result = core::Outcome<MenuModels>;
  ImageReader reader(image);
  const float squeeze = reader.f32(game.release().loader.globalPointer - kLetterSqueezeBelowGlobalPointer);
  if (!reader.status().ok()) return Result::failure("the models' squeeze: " + reader.status().error);
  const std::uint32_t entry = game.release().menu.blockEntries[kModelBlockIndex];
  const auto bytes = game.archive().readUnpacked(entry);
  if (!bytes.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + bytes.error);
  auto meshes = readMenuMeshPack(bytes.value);
  if (!meshes.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + meshes.error);
  MenuModels models;
  models.entry = entry;
  models.verticalSqueeze = squeeze;
  models.meshes = std::move(meshes.value);
  return Result::success(std::move(models));
}

}  // namespace kamata::assets
