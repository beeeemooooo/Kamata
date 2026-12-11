#include "render/frontend/prepare_scene.h"

#include <vector>

#include "render/frontend/detail/scene_builder.h"
#include "render/frontend/detail/scene_parts.h"
#include "render/frontend/scene_animation.h"
#include "render/frontend/texture_crop.h"

namespace kamata::render {

core::Outcome<PreparedScene> prepareSceneAndCrops(const assets::RenderAssets& assets, MipRule rule, bool menuFloor, const assets::CinematicCharacter* character, CropOptions crop) {
  using Result = core::Outcome<PreparedScene>;
  detail::SceneBuilder builder;
  detail::TextureTable textures = detail::buildTextures(assets.courseTextures);
  if (auto s = detail::addCourse(builder, assets.course, textures, rule); !s.ok()) return Result::failure(s.error);
  if (auto s = detail::addProps(builder, assets.course, textures); !s.ok()) return Result::failure(s.error);
  const std::vector<bool> translucent = textures.translucent;   // (what the materials' state was chosen from: the animated variants are checked against it)
  builder.scene().textures = std::move(textures.textures);  // the cars' textures follow the course's
  const std::optional<MaterialId> sweep = detail::addTurntableSweepMaterial(builder, assets);   // before the cars and the menu models, which build the sweep's parts with it
  if (auto s = detail::addCars(builder, assets, sweep); !s.ok()) return Result::failure(s.error);
  if (auto s = detail::addScenery(builder, assets.scenery); !s.ok()) return Result::failure(s.error);
  if (auto s = detail::addMenuModels(builder, assets.menuModels, sweep); !s.ok()) return Result::failure(s.error);
  detail::addEffects(builder, assets);
  if (auto s = detail::addCharacter(builder, assets.characterDraw, character); !s.ok()) return Result::failure(s.error);
  if (menuFloor) detail::addMenuFloor(builder, assets);
  PreparedScene prepared{builder.take(), {}};
  // The course's textures, indexed in the assets, are the scene's first ids (`buildTextures`, in the keys' order): each expanded in the rectangle its draws sample, the others cut to theirs.
  std::vector<IndexedTexture> indexed;
  indexed.reserve(assets.courseTextures.size());
  for (std::size_t i = 0; i < assets.courseTextures.size(); ++i) indexed.push_back({TextureId{static_cast<std::uint32_t>(i)}, &assets.courseTextures.textures()[i]});
  auto crops = applyTextureCrops(prepared.scene, indexed, crop);
  if (!crops.ok()) return Result::failure("the textures' crop: " + crops.error);
  prepared.crops = crops.value;
  if (auto s = addAnimatedVariants(prepared.scene, assets.courseTextures, assets.courseVariants, translucent, prepared.crops, crop); !s.ok()) return Result::failure("the animated textures: " + s.error);   // after the crops: each variant is cut with the crop's own rule
  return Result::success(std::move(prepared));
}

core::Outcome<Scene> prepareScene(const assets::RenderAssets& assets, MipRule rule, bool menuFloor, const assets::CinematicCharacter* character, CropOptions crop) {
  auto prepared = prepareSceneAndCrops(assets, rule, menuFloor, character, crop);
  if (!prepared.ok()) return core::Outcome<Scene>::failure(prepared.error);
  return core::Outcome<Scene>::success(std::move(prepared.value.scene));
}

}  // namespace kamata::render
