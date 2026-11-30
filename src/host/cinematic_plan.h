#pragma once
// The cinematic's plan from the user's game: the conversion of what `assets` read (script, shot rules and records, camera tracks, projection words, the race's far plane) into the plain input of `ui::CinematicScreen`.
// The host's (the way `host::titleConstantsOf` is): the screen's caller, `kamatatool cinematic-run` and the lockstep tests all make the plan with this one function.
#include "assets/cinematic_textures.h"
#include "assets/game_files.h"
#include "core/outcome.h"
#include "ui/cinematic/cinematic_plan.h"

namespace kamata::host {

// What the plan's pictures name: the plan and the set of pictures its card and flare indices (`ui::CinematicCardPicture::picture`, `ui::CinematicFlarePlan::pictures`) refer to, converted from the game's chains at load.
struct CinematicLoad {
  ui::CinematicPlan plan;
  assets::CinematicTextures pictures;
};

core::Outcome<CinematicLoad> cinematicLoadOf(assets::GameFiles& game);

// The plan alone, for the callers that draw no pictures.
core::Outcome<ui::CinematicPlan> cinematicPlanOf(assets::GameFiles& game);

}  // namespace kamata::host
