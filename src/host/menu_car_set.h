#pragma once
// The cars of a menu scene made into a scene of the renderer's (K8 R1, docs/status/k8/r1.md 1.4): for a plan (`MenuCarPlan`: the car table's rows of the list) the car assets by the loader the race and the cinematic
// use (`assets::addRenderCars`, one request a slot, painted from the course pack's colour table of the plan's group), the renderer's scene and the frame builder over it, and each slot's shape (the wheels' mounts and the
// centre offset of its model). Reads the user's disc; keeps nothing of the game outside memory. A set is one unit: the renderer's scene is fixed when its builder is made.
#include <memory>
#include <optional>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/release.h"
#include "assets/render_assets.h"
#include "core/outcome.h"
#include "host/frame_builder.h"
#include "host/menu_floor.h"
#include "host/menu_scene_facts.h"
#include "host/turntable_pose.h"
#include "render/frontend/settings.h"

namespace kamata::host {

// The light sets, the models' scales and the projection of the menus' scenes, from the executable at the release's addresses (`assets::MenuSceneRelease`) and the choices of ours.
core::Outcome<MenuSceneLook> readMenuSceneLook(const assets::ExecutableImage& image, const assets::MenuSceneRelease& release);

// A scene of nothing (no course, no car), for a recorder to be made over before the first set is built: the set's own scene then takes its place without a wait for the GPU (`FrameRecorder::replaceScene`).
core::Outcome<std::unique_ptr<FrameBuilder>> makeEmptyMenuFrames(const render::Settings& settings);

class MenuCarSet {
 public:
  // Reads the cars of `plan` and prepares the scene for pictures of `settings`' size, on `threads` threads. Fails, saying which part.
  // `colours`: the menus' colour table's words, which the scene's floor tiles take their vertex colours from. `compression`: the device's BC7 support and the store, for `settings.textureCompression`.
  static core::Outcome<std::unique_ptr<MenuCarSet>> make(assets::GameFiles& game, const assets::ExecutableImage& image, const std::vector<std::uint32_t>& colours, const MenuCarPlan& plan, const render::Settings& settings,
                                                         unsigned threads, const TextureCompressionLoad& compression);

  const MenuCarPlan& plan() const { return plan_; }
  std::span<const MenuCarShape> shapes() const { return shapes_; }
  std::span<const std::uint32_t> engines() const { return engines_; }   // the engines of the plan, by the slot the scene holds them in
  std::span<const std::uint32_t> awards() const { return awards_; }     // playtest 4: the awards of the plan, by slot from `firstAward()`
  std::uint32_t firstAward() const { return firstAward_; }                 // the scene slot of the first award (after the engines and the turntable's engine)
  const MenuTurntableScene* turntable() const { return turntable_ ? &*turntable_ : nullptr; }   // playtest 4: the turntable's paths and engine slot, for a plan with a turntable
  const MenuFloorArt& floorArt() const { return floor_; }
  FrameBuilder& frames() { return *frames_; }

 private:
  MenuCarSet() = default;
  // The steps of `make`, each appending to `assets` (the scene's slots in this order) and to this set's lists.
  core::Status addCars(assets::GameFiles& game, const assets::ExecutableImage& image, unsigned threads, assets::RenderAssets& assets);
  core::Status addEngines(assets::GameFiles& game, unsigned threads, assets::RenderAssets& assets);
  core::Status addTurntable(assets::GameFiles& game, unsigned threads, assets::RenderAssets& assets);
  core::Status addAwards(assets::GameFiles& game, unsigned threads, assets::RenderAssets& assets);

  MenuCarPlan plan_;
  std::vector<MenuCarShape> shapes_;
  std::vector<std::uint32_t> engines_;
  std::vector<std::uint32_t> awards_;
  std::uint32_t firstAward_ = 0;
  std::optional<MenuTurntableScene> turntable_;
  MenuFloorArt floor_;
  std::unique_ptr<FrameBuilder> frames_;
};

}  // namespace kamata::host
