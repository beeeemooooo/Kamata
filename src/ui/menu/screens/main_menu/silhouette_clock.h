#pragma once
// The main menu's silhouette clock: what the figure viewer (`0x2360A0` set-up, `0x2364F0` each tick; docs/formats/MENU_FIGURE_PACK.md, local study `silhouette_spec.md` A and B) keeps from tick to tick, as plain
// data the screen keeps in its pool, and its one step. Pure: the host poses and draws the figure from the words the step returns (`view::silhouette_word`).
//
// - The set-up picks the first motion from the menu's frame counter (`0x24F0B0`: `[0x1E30814] % 5`, a signed division; `0x2360A0` keeps a negative remainder as 0) and zeroes the track frame (work + 0xA74C,
//   `0x2302C8`'s fourth argument) and the tick counter (`DAT_00334EF8`, which the camera's row counter `0x1E24D60` follows: both start at 0 there and step once a tick).
// - Each tick (`0x2364F0`): the camera's row and the pose are those of the counters as they stand (`0x22CC50`, `0x230658` poses frame c), then the frame steps (`c + 1`, back to 0 at the motion's frame count:
//   `0x230820` to `0x23083C`), the composite's fade is taken from the stepped value (`0x236590` to `0x2365D0`: a ramp of 48 up from the motion's start and down to its end, 0 on the tick that wraps), and when
//   the frame wrapped the next motion is bound, `(m + 1) % 5`, from frame 0 (`0x236600` to `0x23662C`: after the draw, so the cut falls on a tick of fade 0).
#include <array>
#include <cstdint>

#include "view/menu_scene_kinds.h"

namespace kamata::ui::menu {

inline constexpr std::uint32_t kSilhouetteMotions = view::silhouette_word::kMotions;
inline constexpr std::int32_t kSilhouetteFadeRamp = 48;   // the ramp's length and the fade's top (`0x236590` to `0x2365D0`)

struct SilhouetteClock {
  std::uint32_t motion = 0;   // `DAT_00334B78`
  std::uint32_t frame = 0;    // work + 0xA74C: the frame the next tick poses
  std::uint32_t ticks = 0;    // `DAT_00334EF8`: ticks since the set-up
};

// What a tick draws: the motion and frame it poses, the ticks since the set-up the camera's row is taken from, and the composite's fade (0 to 48).
struct SilhouetteTick {
  std::uint32_t motion = 0, frame = 0, ticks = 0;
  std::int32_t fade = 0;
};

// The set-up `0x2360A0` with the menu's frame counter at that tick.
constexpr SilhouetteClock startSilhouette(std::uint32_t menuFrame) {
  const std::int32_t remainder = static_cast<std::int32_t>(menuFrame) % static_cast<std::int32_t>(kSilhouetteMotions);
  return {remainder < 0 ? 0u : static_cast<std::uint32_t>(remainder), 0, 0};
}

// One tick of `0x2364F0`. `frames` holds each motion's frame count (the rotation track's: the host reads them from the pack); a count of 0 (no reader ran) wraps on every tick, as the game's `c >= count`
// test would, so a figure without its data draws at fade 0.
constexpr SilhouetteTick stepSilhouette(SilhouetteClock& clock, const std::array<std::uint32_t, kSilhouetteMotions>& frames) {
  SilhouetteTick tick{clock.motion, clock.frame, clock.ticks, 0};
  const std::uint32_t count = frames[clock.motion % kSilhouetteMotions];
  std::uint32_t stepped = clock.frame + 1;
  const bool wrapped = stepped >= count;
  if (wrapped) stepped = 0;
  const auto c = static_cast<std::int32_t>(stepped);
  const std::int32_t toEnd = static_cast<std::int32_t>(count) - c - 1;
  if (c < kSilhouetteFadeRamp) tick.fade = c;
  else if (toEnd < kSilhouetteFadeRamp) tick.fade = toEnd < 0 ? 0 : toEnd;
  else tick.fade = kSilhouetteFadeRamp;
  clock.frame = stepped;
  clock.ticks += 1;
  if (wrapped) clock.motion = (clock.motion + 1) % kSilhouetteMotions;
  return tick;
}

}  // namespace kamata::ui::menu
