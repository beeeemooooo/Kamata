#include "host/cinematic_run.h"

#include <utility>

#include "assets/game_files.h"
#include "host/cinematic_plan.h"

namespace kamata::host {

core::Outcome<ui::CinematicPlan> loadCinematicPlan(const std::string& disc) {
  using Result = core::Outcome<ui::CinematicPlan>;
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) return Result::failure("the cinematic: " + game.error);
  auto loaded = cinematicLoadOf(*game.value);
  if (!loaded.ok()) return Result::failure("the cinematic's plan: " + loaded.error);
  if (const core::Status checked = ui::checkCinematicPlan(loaded.value.plan); !checked.ok()) return Result::failure("the cinematic's plan: " + checked.error);
  return Result::success(std::move(loaded.value.plan));
}

core::Outcome<std::unique_ptr<CinematicScene>> loadCinematicScene(const std::string& disc, const render::Settings& settings, unsigned threads, const std::optional<TextureCompressionLoad>& compression) {
  using Result = core::Outcome<std::unique_ptr<CinematicScene>>;
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) return Result::failure("the cinematic: " + game.error);
  auto loaded = cinematicLoadOf(*game.value);   // (the plan's tables are read with the city's: 0.01 s)
  if (!loaded.ok()) return Result::failure("the cinematic's plan: " + loaded.error);
  auto scene = CinematicScene::load(*game.value, loaded.value, settings, threads, compression);
  if (!scene.ok()) return Result::failure("the cinematic's city: " + scene.error);
  return Result::success(std::move(scene.value));
}

}  // namespace kamata::host
