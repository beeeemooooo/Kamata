#pragma once
// The fades of the race-start flyover (docs/behaviour/intro.md 7; the draws of 0x241158 through 0x21E968): a black fade in over the flyover's first 30 ticks, and, once its end has started, the
// white fade the end plays. Each is a full-screen blend of one colour over the picture at an alpha from 0 to 128 (the GS's 0x80 is one). The function is pure: it reads what the clock left
// (`IntroTick`, and the clock's `skip` after the step) and decides nothing the simulation keeps, so the view's adapter takes the facts from it.
#include <array>
#include <cstdint>

#include "sim/intro_clock.h"

namespace kamata::sim {

inline constexpr std::int32_t kIntroFadeInTicks = 30;   // the black fade in runs while the counter is below this (0x241158: `c < 0x1E`)
inline constexpr std::int32_t kIntroFadeInAlpha = 127;  // its alpha at counter 0 (0x7F), falling to 0 over the ticks
inline constexpr std::int32_t kIntroFadeAlphaOne = 128; // the alpha a fade is opaque at (0x80)

// One fade: the colour the picture goes to and how far, 0 (none) to `kIntroFadeAlphaOne`.
struct IntroFade {
  std::array<std::uint8_t, 3> colour{};
  std::int32_t alpha = 0;
};

// The two fades a tick of the flyover draws, in the order the game draws them (the black one first, the white over it): both can run on one tick, when Start is pressed in the first 29 ticks.
struct IntroFades {
  std::array<IntroFade, 2> layers;
};

// The handlers' fades of 0x78 ticks (the demo wrapper's `0x2191F8` and the replay handler's `0x216620`, both through `0x21E968`): with `counter` ticks of the fade left, the fade in from `colour` at
// `counter * 0x7F / 0x78` and the fade out to black at `0x7F - counter * 0x7F / 0x78`.
inline constexpr std::int32_t kHandlerFadeTicks = 0x78;
inline constexpr std::int32_t kHandlerFadeAlphaMax = 0x7F;
inline IntroFade handlerFadeIn(const std::array<std::uint8_t, 3>& colour, std::int32_t counter) { return {colour, counter * kHandlerFadeAlphaMax / kHandlerFadeTicks}; }
inline IntroFade handlerFadeOut(std::int32_t counter) { return {{0, 0, 0}, kHandlerFadeAlphaMax - counter * kHandlerFadeAlphaMax / kHandlerFadeTicks}; }

// `tick` is the clock's step of this tick and `skipAfter` the clock's `skip` after it. The black fade is by the counter the tick posed by; the white one is drawn by the tick's `skip` before
// its step: the ticks the end is fading (`Fading`) and the one that finishes it (`Ended`, drawn full) show it, the tick the end starts does not.
inline IntroFades introFades(const IntroTick& tick, std::int32_t skipAfter) {
  IntroFades out;
  if (tick.poseCounter >= 0 && tick.poseCounter < kIntroFadeInTicks) out.layers[0].alpha = (kIntroFadeInTicks - tick.poseCounter) * kIntroFadeInAlpha / kIntroFadeInTicks;
  std::int32_t skipBefore = 0;
  if (tick.phase == IntroPhase::Fading) skipBefore = skipAfter - 1;
  else if (tick.phase == IntroPhase::Ended) skipBefore = kIntroEndFadeTicks;
  if (skipBefore > 0) {
    out.layers[1].colour = {255, 255, 255};
    out.layers[1].alpha = (skipBefore << 7) / kIntroEndFadeTicks;
  }
  return out;
}

}  // namespace kamata::sim
