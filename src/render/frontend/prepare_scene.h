#pragma once
// The scene's preparation (K3 plan 3.6 and its decision of 2026-11-07): the loader's `assets::RenderAssets` in, the renderer's tables out. Pure and
// deterministic: ids follow the data's own order (see scene.h), the result does not depend on any thread count or pointer value. `assets` made the
// pictures (the cars' expanded to RGBA8 with every level, by car and state of the texture cache; the course's indexed) and the cars' level-of-detail tables; this makes the
// renderer's own model (D56) and its ids: the cars' parts per car and level, each part's textures resolved here, each texture cut to the rectangle its draws sample (texture_crop.h;
// docs/status/k8/memory.md P1). Fails with a message that names the thing that does not fit: a texture a draw names that the table lacks, a car part the levels of detail name that a model of the
// race lacks, a texture a car's part names that its state of the cache does not hold (checked for every car at every level, so a frame never meets one).
#include "assets/render_assets.h"
#include "core/outcome.h"
#include "render/frontend/mip_rule.h"
#include "render/frontend/scene.h"
#include "render/frontend/texture_crop_stats.h"

namespace kamata::render {

// The scene and what the texture crop did to it (the load's line says it).
struct PreparedScene {
  Scene scene;
  TextureCropStats crops;
};

// `rule`: which level the course's pictures are read at (mip_rule.h): the race passes `Lifted`, the opening cinematic `FirstLevel`. `menuFloor`: the scene also holds the material of the menus' floor tiles
// (`Scene::menus.floor`); only a menu set asks for it, and a scene without it is what it was. `character`: the opening cinematic's parts, lent for the call (the scene's static rows of the character are made from
// them, `buildCharacterGeometry`); null in every race and menu set.
core::Outcome<PreparedScene> prepareSceneAndCrops(const assets::RenderAssets& assets, MipRule rule = MipRule::Lifted, bool menuFloor = false, const assets::CinematicCharacter* character = nullptr, CropOptions crop = {});

// The same scene, without the crop's account.
core::Outcome<Scene> prepareScene(const assets::RenderAssets& assets, MipRule rule = MipRule::Lifted, bool menuFloor = false, const assets::CinematicCharacter* character = nullptr, CropOptions crop = {});

}  // namespace kamata::render
