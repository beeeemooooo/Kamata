#pragma once
// Which of a wheel's two parts the game draws in a picture (internal to the frontend; docs/formats/CAR_PAINT.md 6). The game's car draw (`0x227298`) projects three points of the
// wheel's own frame, in a plane across its axle, and takes the sign of the screen-space cross product of two of their edges: for one sign it draws the wheel part (tread and rim
// face), for the other the hub face (the tread alone). The wheels of the two sides use two point tables, mirror images, and the opposite rule. The division by w is the
// game's own (`FUN_0022c218`): a point behind the eye is not guarded there either.
#include <array>

#include "core/vec4.h"
#include "render/frontend/detail/matrix.h"
#include "render/frontend/scene.h"

namespace kamata::render::detail {

// The sign of the cross product of the game's screen space, whose y points down, from the one of normalised device coordinates, whose y points up.
constexpr float kScreenYDown = -1.0f;

// Whether wheel `wheel` (0 to 3) is drawn as its hub face in a picture drawn with `viewProjection`, the wheel's frame in the world being `wheelWorld`. The wheels 0 and 2 use the first
// table and show the hub face for a cross product of at most zero, the wheels 1 and 3 the second and a cross product of at least zero. `turnedRound`: the menus' reflection of a list car, which the list
// draws with the game's flag at gp -0x5898 set to 1 (`0x268560`, cleared at `0x268604`); the test reads it (`0x22748C`, `0x22757C`, `0x227670`, `0x227764`) and takes the other part for the same cross product
// (wheels 0 and 2: the hub face for a cross product above zero; wheels 1 and 3: below zero).
inline bool showsHubFace(const SceneWheelFacing& facing, unsigned wheel, const core::Mat4& wheelWorld, const core::Mat4& viewProjection, bool turnedRound = false) {
  const bool secondTable = (wheel & 1u) != 0;
  const core::Mat4 toClip = concat(wheelWorld, viewProjection);
  std::array<std::array<float, 2>, 3> screen{};
  for (std::size_t i = 0; i < 3; ++i) {
    const std::array<float, 3>& p = facing.points[secondTable ? 1 : 0][i];
    const core::Vec4 clip = core::transform(toClip, {p[0], p[1], p[2], 1.0f});
    screen[i] = {clip.x / clip.w, clip.y / clip.w};
  }
  const float cross = ((screen[1][0] - screen[0][0]) * (screen[2][1] - screen[0][1]) - (screen[1][1] - screen[0][1]) * (screen[2][0] - screen[0][0])) * kScreenYDown;
  if (turnedRound) return secondTable ? cross < 0.0f : cross > 0.0f;
  return secondTable ? cross >= 0.0f : cross <= 0.0f;
}

}  // namespace kamata::render::detail
