#pragma once
// The title's picture function `0x24A030(counter)` and the draw functions it calls, as the arguments they are given (docs/behaviour/title-screen.md 4): pure arithmetic of the counter, over the
// constants of the title (`TitleConstants`). Fills the picture's part of `view::TitleFrame`.
#include <cstdint>

#include "ui/title/title_constants.h"
#include "view/title_frame.h"

namespace kamata::ui {

inline constexpr std::int32_t kTitleSceneStart = 30;    // the counter at which the scene starts to be drawn
inline constexpr std::int32_t kTitleFadeInTicks = 180;  // 0xB4: the colour fill's fall from 0x80 to 0
inline constexpr std::int32_t kTitlePhaseModulus = 0x708;
inline constexpr std::int32_t kTitlePhaseOffset = 0x21C;

// The sprite `index` of the game's table, with the alpha given.
view::TitleSprite titleSprite(const TitleConstants& constants, int index, std::uint8_t alpha);

// The alpha of sprite `index` at `t` ticks after the scene began (the game's argument of `0x2494C8`: counter - 30), or -1 when it is not drawn: `delta = t - delay`; PRESS START (index 3) blinks with a
// period of 0x50 (a triangle of `delta mod 0x50` about 0x28), each ramps in over 30 ticks at `delta * 128 / 30`.
int titleSpriteAlpha(const TitleConstants& constants, int index, std::int32_t t);

// The picture's arguments for the counter's value after the tick's increment (the argument of `0x24A030`).
void fillTitlePicture(view::TitleFrame& frame, const TitleConstants& constants, std::uint32_t counter);

}  // namespace kamata::ui
