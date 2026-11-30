#include <map>
#include <string>

#include "render/frontend/detail/part_meshes.h"
#include "render/frontend/detail/scene_parts.h"
#include "view/view_facts.h"

namespace kamata::render::detail {

namespace {

namespace geo = assets::geometry;

constexpr std::size_t kLastTypeNumber = view::kSceneryTypeCount - 1;   // the game's types are 0 to 0x13 (docs/behaviour/scenery-objects.md 2.1)

// A type's pictures appended to the scene's textures, found by the key a range names.
using TypeTextures = std::map<geo::TextureKey, TextureId>;

TypeTextures appendTypeTextures(Scene& scene, const assets::RenderTextures& pictures) {
  TypeTextures ids;
  for (const auto& [key, texture] : pictures.all()) {
    ids.emplace(key, TextureId{static_cast<std::uint32_t>(scene.textures.size())});
    scene.textures.push_back(toSceneTexture(texture));
  }
  return ids;
}

// The scene's texture of each range of `part`, none for an untextured range. Fails for a key the type's pictures lack.
core::Outcome<std::vector<TextureId>> resolveTextures(const geo::CarPart& part, const TypeTextures& ids, std::uint32_t type, std::uint32_t number) {
  using Result = core::Outcome<std::vector<TextureId>>;
  std::vector<TextureId> out;
  for (const geo::CarRange& range : part.mesh.ranges) {
    if (!range.draw.material.primitive.textured) {
      out.push_back(kNoTexture);
      continue;
    }
    const auto at = ids.find(range.draw.material.texture);
    if (at == ids.end()) return Result::failure("scenery type " + std::to_string(type) + ", part " + std::to_string(number) + " names a texture (texels at block " + std::to_string(range.draw.material.texture.base) + ") its pictures lack");
    out.push_back(at->second);
  }
  return Result::success(std::move(out));
}

core::Status addType(SceneBuilder& builder, const assets::RenderScenery& scenery, const assets::RenderSceneryType& type) {
  if (type.type > kLastTypeNumber) return core::failed("a scenery type " + std::to_string(type.type) + ", above the game's last (" + std::to_string(kLastTypeNumber) + ")");
  if (std::size_t{type.firstPart} + type.parts > scenery.parts.size()) {
    return core::failed("scenery type " + std::to_string(type.type) + " draws parts up to " + std::to_string(type.firstPart + type.parts - 1) + " of a set of " + std::to_string(scenery.parts.size()));
  }
  const TypeTextures ids = appendTypeTextures(builder.scene(), type.textures);
  SceneSceneryType& out = builder.scene().scenery.types[type.type];
  out.present = true;
  for (std::uint32_t i = 0; i < type.parts; ++i) {
    const geo::CarPart& part = scenery.parts[type.firstPart + i];
    const auto textures = resolveTextures(part, ids, type.type, type.firstPart + i);
    if (!textures.ok()) return core::failed(textures.error);
    const MeshId mesh = addPartMesh(builder, part);
    auto base = partDraws(builder, mesh, part, textures.value, ModelPass::SceneryBase);
    if (!base.ok()) return core::failed("scenery type " + std::to_string(type.type) + ": " + base.error);
    MeshDraws environment;
    if (type.environment) {
      auto reflected = environmentDraws(builder, mesh, part, ModelPass::SceneryEnvironment);
      if (!reflected.ok()) return core::failed("scenery type " + std::to_string(type.type) + ": " + reflected.error);
      environment = std::move(reflected.value);
    }
    out.parts.push_back({std::move(base.value), std::move(environment)});
  }
  return core::done();
}

}  // namespace

core::Status addMenuModels(SceneBuilder& builder, const std::vector<assets::RenderMenuModel>& engines, std::optional<MaterialId> sweep) {
  for (std::size_t slot = 0; slot < engines.size(); ++slot) {
    const assets::RenderMenuModel& engine = engines[slot];
    // The base draw's state is the model's own (`RenderMenuModel::base`): the host that added it names the capture that shows it.
    if (engine.base == assets::MenuModelBase::Unset) return core::failed("menu model " + std::to_string(slot) + ": its base draw's state is not set (RenderMenuModel::base)");
    const ModelPass basePass = engine.base == assets::MenuModelBase::Blended ? ModelPass::MenuBase : ModelPass::SceneryBase;
    const TypeTextures ids = appendTypeTextures(builder.scene(), engine.textures);
    SceneMenuModel out;
    std::vector<MeshDraws> swept;   // the turntable sweep replays every part of the model's set (`0x224770`), when the scene has the sweep
    for (std::size_t i = 0; i < engine.parts.size(); ++i) {
      const geo::CarPart& part = engine.parts[i];
      const auto textures = resolveTextures(part, ids, static_cast<std::uint32_t>(slot), static_cast<std::uint32_t>(i));
      if (!textures.ok()) return core::failed("menu engine " + std::to_string(slot) + ": " + textures.error);
      const MeshId mesh = addPartMesh(builder, part);
      // `0x266E00` (and `0x22A0D0`, the turntable's engine) draws every part in its base pass (`basePass`), then again in the scenery's environment pass (the blocks of types 6 to 9; every range of the engines
      // read so far: docs/formats/MENU_ENGINE.md 3), added with the part's own strength.
      auto base = partDraws(builder, mesh, part, textures.value, basePass);
      if (!base.ok()) return core::failed("menu engine " + std::to_string(slot) + ": " + base.error);
      auto reflected = environmentDrawsAtStrength(builder, mesh, part, ModelPass::SceneryEnvironment, part.reflectionStrength);
      if (!reflected.ok()) return core::failed("menu engine " + std::to_string(slot) + ": " + reflected.error);
      out.parts.push_back({std::move(base.value), std::move(reflected.value)});
      if (sweep) swept.push_back(sweepDraws(mesh, part, *sweep));
    }
    builder.scene().menus.models.push_back(std::move(out));
    if (sweep) builder.scene().menus.sweep.models.push_back(std::move(swept));
  }
  return core::done();
}

core::Status addScenery(SceneBuilder& builder, const assets::RenderScenery& scenery) {
  builder.scene().scenery.types.resize(kLastTypeNumber + 1);
  for (const assets::RenderSceneryType& type : scenery.types) {
    if (auto s = addType(builder, scenery, type); !s.ok()) return s;
  }
  return core::done();
}

}  // namespace kamata::render::detail
