#pragma once
// Shot 2's lens flare (`0x23C078`, which calls `0x23C728` thirteen times and a fourteenth; docs/behaviour/cinematic.md 4.5): the projected place of a light and, along the line from it through the screen's centre, thirteen
// textured pictures of sizes and strengths that depend on how far the light is from the centre, and one at the light. The arguments are the quad function's: a size, a place in the chip's 12.4 window, a colour, a picture
// and a strength. The game's soft double routines (`0x2D1xxx`) are plain doubles here.
#include <vector>

#include "core/vec4.h"
#include "ui/cinematic/cinematic_plan.h"
#include "view/cinematic_frame.h"

namespace kamata::ui {

// The scene's clip matrix of `0x22CB88` (`0x2CAA08`) as the flare reads it (`0x1DF06F0`): the lens times each scale across and down, the screen's centre, and the depth terms from the near plane 0.1 [measured], the far plane, 1.0 and
// 16,777,215.
core::Mat4 flareClipMatrix(float lens, const CinematicConstants& constants);

// The tick's pictures. `pose` is the camera's pose (camera to world, the eye in row 3): the world-to-view rotation is its transpose. A light behind the camera has a negative w and its pictures are as the game's divide leaves them.
std::vector<view::CinematicFlareSprite> cinematicFlare(const CinematicFlarePlan& plan, const CinematicConstants& constants, float lens, const core::Mat4& pose);

}  // namespace kamata::ui
