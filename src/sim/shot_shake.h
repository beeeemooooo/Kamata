#pragma once
// The shake of a shot of the camera path (0x242C88, which 0x2429D0 calls with the eye and the level whenever the effects record's bit 2 is set; docs/formats/CAMERA_PATH.md 5, docs/behaviour/intro-camera.md 6).
// Two draws of the C library's `rand` make a pair of offsets, `(draw + 0xC0000001) * shakeRandomScale` as a signed integer turned to float; the pair is smoothed against the last tick's (the game's two
// words at gp - 0x6A44 and gp - 0x6A40: `ShakeState`) by `0.03125` of the new and the rest of the old, and the smoothed pair is kept. It is turned into the world by the inverse of the camera's world-to-view
// matrix as the previous tick's pose left it (0x1DE0CE0: this tick's pose is made from the shaken points, after), and added to the eye as it is; the target takes it times the eye's distance to the target
// (before the shake) times `shakeDistanceScale` times the level plus one. The draws are unconditional, before the one branch (the level), so a shot with the shake advances the stream by two whatever its level.
// Plain float in the game's order. The flyover (intro_camera_step.h), the demo's camera and the replay's (demo_camera_step.h) play it.
#include <cstdint>

#include "core/library_random.h"
#include "core/matrix_inverse.h"
#include "core/shake_pair.h"
#include "core/vec4.h"
#include "sim/camera_constants.h"
#include "sim/intro_camera.h"
#include "sim/intro_effects.h"

namespace kamata::sim {

// The game's two persistent words (gp - 0x6A44 and gp - 0x6A40), `core::ShakePair`: the smoothed offsets the last shaking tick left. The game keeps one pair for the whole run, so the flow carries it from race to race
// (`ViewRun::shake` holds it while a race or the demo runs, as `SimState::libraryRandom` holds the stream).
using ShakeState = core::ShakePair;

// What a shaking shot reads and writes besides the shot: the library's stream, the smoothed pair and the camera's world-to-view matrix of the tick before.
struct ShotShake {
  core::LibraryRandomStream& random;
  ShakeState& state;
  const core::Mat4& previousWorldToView;
};

inline constexpr std::uint32_t kShakeDrawBias = 0xC0000001u;   // 0x242CC8, 0x242CD0: the draw added to this (a 32-bit wrap) is the signed integer the offset is made from
inline constexpr float kShakeSmoothing = 0.03125f;             // 0x242D04: the new pair's share of the smoothed one

inline float shakeOffsetOf(core::LibraryRandomStream& random, float scale) {
  const auto signedDraw = static_cast<std::int32_t>(random.value() + kShakeDrawBias);
  return static_cast<float>(signedDraw) * scale;
}

// 0x242C88: the eye and the target of `view` shaken. `level` is the record's shake level (0 to 7).
inline void shakeView(IntroView& view, std::uint32_t level, const ShotShake& shake, const CameraConstants& constants) {
  const float x = shakeOffsetOf(shake.random, constants.shakeRandomScale);
  const float y = shakeOffsetOf(shake.random, constants.shakeRandomScale);
  // 0x2CA410: the smoothed pair, `new * 0.03125 + old * (1 - 0.03125)` in every lane (the lanes of z and w are 0 and 1 in both).
  const core::Vec4 smoothed = core::blend({x, y, 0.0f, 1.0f}, {shake.state.x, shake.state.y, 0.0f, 1.0f}, kShakeSmoothing);
  shake.state = {smoothed.x, smoothed.y};
  // 0x2CA360 and 0x2CA220: the pair as a direction (w 0), turned by the inverse of the matrix.
  const core::Vec4 offset = core::transform(core::inverseOfFrame(shake.previousWorldToView), {smoothed.x, smoothed.y, 0.0f, 0.0f});
  const float distance = introDistance(view.eye, view.target);   // 0x242E00, before the eye moves
  float scale = distance * constants.shakeDistanceScale;
  if (level != 0) scale = scale * static_cast<float>(level + 1);
  view.eye = {view.eye.x + offset.x, view.eye.y + offset.y, view.eye.z + offset.z, view.eye.w};
  view.target = {view.target.x + offset.x * scale, view.target.y + offset.y * scale, view.target.z + offset.z * scale, view.target.w};
}

}  // namespace kamata::sim
