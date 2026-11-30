#pragma once
// What the two character tools (`character-soup-hash`, `character-skin-check`) read from the disc the same way: the opening cinematic's character, how its passes are drawn, the stand-in materials that keep which passes
// a part has (the tools read the skinned vertices and the draws' ranges, not the pictures), the static geometry, and the screen that steps the cinematic's frames.
#include <cstdint>
#include <memory>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_draw.h"
#include "assets/game_files.h"
#include "core/library_random.h"
#include "core/outcome.h"
#include "render/frontend/scene.h"
#include "ui/cinematic/cinematic_screen.h"
#include "view/cinematic_frame.h"

namespace kamata::tool {

struct LoadedCharacter {
  assets::CinematicCharacter character;
  assets::CinematicCharacterDraw draw;
  render::SceneCharacter materials;   // with the geometry
  render::SceneMesh mesh;             // the geometry's rows and indices
  ui::CinematicPlan plan;
};

// Reads everything from `game`. Fails with the reader's own message.
core::Outcome<LoadedCharacter> loadCharacter(assets::GameFiles& game);

// The game's tick the character's shots start from (the screen is stepped from it).
inline constexpr std::uint32_t kCinematicFirstTick = 360;

// The frames of the ticks from `kCinematicFirstTick` to `last` that show the character, every `stride`th, with the game's tick of each in `ticks`.
std::vector<view::CinematicFrame> characterFrames(const ui::CinematicPlan& plan, std::uint32_t last, std::uint32_t stride, std::vector<std::uint32_t>& ticks);

}  // namespace kamata::tool
