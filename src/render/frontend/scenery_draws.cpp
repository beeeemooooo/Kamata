#include <string>

#include "render/frontend/detail/car_environment.h"
#include "render/frontend/detail/draw_append.h"
#include "render/frontend/detail/draw_builders.h"
#include "view/interpolate.h"

namespace kamata::render::detail {

namespace {

void addItems(CommandStream& stream, PassKind pass, const MeshDraws& mesh, std::uint32_t transform, std::uint32_t constants) {
  for (const MeshItem& item : mesh.items) appendDraw(stream, pass, mesh, item, transform, kUntinted, constants);
}

core::Status addObject(CommandStream& stream, const Scene& scene, const view::CameraFacts& camera, const view::SceneryObjectFacts& object, const view::SceneryObjectFacts& before) {
  if (object.type >= scene.scenery.types.size() || !scene.scenery.types[object.type].present) {
    return core::failed("a scenery object of type " + std::to_string(object.type) + " is in the race, and the scene does not hold that type");
  }
  const SceneSceneryType& type = scene.scenery.types[object.type];
  if (object.partCount != type.parts.size() || before.partCount != object.partCount) {
    return core::failed("a scenery object of type " + std::to_string(object.type) + " has " + std::to_string(object.partCount) + " parts, and the scene's type has " + std::to_string(type.parts.size()));
  }
  for (std::size_t part = 0; part < type.parts.size(); ++part) {
    const std::uint32_t transform = pushTransform(stream, object.parts[part], before.parts[part]);
    stream.constants.push_back(sceneryConstantsOf(camera, object.light, object.parts[part], scene.reflection.sky, stream.frame, EnvironmentMatrix::Race));
    stream.constants.back().rtOwner = rtOwnerOf(RtKind::Scenery, object.slot, static_cast<std::uint16_t>(part));   // (RT3: a ray from this part skips it; not hashed)
    const auto constants = static_cast<std::uint32_t>(stream.constants.size() - 1);
    addItems(stream, PassKind::SceneObjects, type.parts[part].draws, transform, constants);
    addItems(stream, PassKind::SceneObjectEnvironment, type.parts[part].environment, transform, constants);
  }
  return core::done();
}

}  // namespace

core::Status addMenuModelDraws(CommandStream& stream, const Scene& scene, const view::CameraFacts& camera, const MenuFloorFrame& floor) {
  for (const MenuModelFrame& engine : floor.models) {
    if (engine.slot >= scene.menus.models.size()) return core::failed("a menu model of slot " + std::to_string(engine.slot) + " is asked for, and the scene holds " + std::to_string(scene.menus.models.size()));
    if (!scene.reflection.hasMenu) return core::failed("a menu model is asked for, and the scene holds no menu reflection maps");
    if (engine.map == MenuModelMap::Award && !scene.reflection.hasMenuAward) return core::failed("a menu award is asked for, and the scene holds no awards' map");
    const std::uint32_t transform = pushTransform(stream, engine.world, engine.world);   // one matrix and one light for every part
    // The environment pass reads the map `0x22C440` registered (the engines' 745, or the awards' 748; `0x266E00` plays it before its pass) through the view matrix (`0x2227A0`: docs/formats/MENU_REFLECTION.md 3).
    const TextureId map = engine.map == MenuModelMap::Award ? scene.reflection.menuAward : scene.reflection.menuEngine;
    stream.constants.push_back(sceneryConstantsOf(camera, engine.light, engine.world, map, stream.frame, EnvironmentMatrix::View));
    const auto constants = static_cast<std::uint32_t>(stream.constants.size() - 1);
    for (const SceneSceneryPart& part : scene.menus.models[engine.slot].parts) {
      addItems(stream, PassKind::SceneObjects, part.draws, transform, constants);
      addItems(stream, PassKind::SceneObjectEnvironment, part.environment, transform, constants);
    }
  }
  return core::done();
}

core::Status addSceneryDraws(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const view::ViewFacts* before) {
  for (std::size_t i = 0; i < drawn.scenery.count; ++i) {
    const view::SceneryObjectFacts& object = drawn.scenery.objects[i];
    const view::SceneryObjectFacts* last = before != nullptr ? view::sameSceneryObject(before->scenery, object) : nullptr;
    if (auto s = addObject(stream, scene, drawn.camera, object, last != nullptr ? *last : object); !s.ok()) return s;
  }
  return core::done();
}

}  // namespace kamata::render::detail
