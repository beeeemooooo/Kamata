#pragma once
// What the flow's cinematic needs, made from the user's disc (register D871, D873): the plan its screen steps over (`loadCinematicPlan`, measured 0.01 s, made at the set-up) and the city's scene
// (`CinematicScene::load`, 0.85 s on 8 threads, `loadCinematicScene`). The window loads the scene on a worker through `live::CinematicStage`: the first one from the boot, during the logo (the game's background
// load runs it there, logo-screen.md), the next ones in the cinematic's own wait (owner 2026-11-24: load when the original game does it).
#include <memory>
#include <optional>
#include <string>

#include "core/outcome.h"
#include "host/cinematic_scene.h"
#include "render/frontend/settings.h"
#include "ui/cinematic/cinematic_plan.h"

namespace kamata::host {

// Opens the disc itself (a handle of its own: the loaders keep no shared state) and makes the plan, checked (`ui::checkCinematicPlan`). Fails, saying why.
core::Outcome<ui::CinematicPlan> loadCinematicPlan(const std::string& disc);

// The city's scene alone, at the first cinematic and again after it was dropped (docs/status/k8/memory.md P4; the game loads the attract's pack at each of its entries, `0x23DC98`): the same disc, the same scene.
// `compression`: as `CinematicScene::load`'s.
core::Outcome<std::unique_ptr<CinematicScene>> loadCinematicScene(const std::string& disc, const render::Settings& settings, unsigned threads, const std::optional<TextureCompressionLoad>& compression);

}  // namespace kamata::host
