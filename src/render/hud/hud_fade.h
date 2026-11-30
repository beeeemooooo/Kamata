#pragma once
// The fade the HUD's signs and the message line share (`0x2585D8` over `0x2583F0`, docs/behaviour/hud.md 9.6): a ramp that rises over the first steps of a timer, holds, and falls over
// the last, its shape a table of 20 steps read from the executable. Pure, plain float.
#include <cstdint>

#include "assets/hud/hud_fade_table.h"

namespace kamata::render::hud {

using FadeTable = assets::HudFadeTable;

// `0x2585D8(timer, riseEnd, holdEnd, end, amplitude)`: 0 before the timer starts and from `end` on; over `[0, riseEnd)` the table's curve up to `amplitude`; `amplitude` through `holdEnd`;
// then the curve back down over the last `end - holdEnd` ticks. The value between two table steps is interpolated in hundredths, as the original does.
// `0x2583F0(position, length, amplitude)`: the curve alone, 0 below 0 and `amplitude` from `length` on.
float fadeRise(const FadeTable& table, std::int32_t position, std::int32_t length, std::int32_t amplitude);

constexpr std::int32_t kFullAmplitude = 0x7F;   // the amplitude of a full fade (the original's `0x7F`)
constexpr std::uint32_t kFullAlpha = 0x80;      // a colour table word's alpha before a fade takes anything off

// The alpha of a table word after a fade of curve value `curve` took `127 - curve` off its 0x80 (`0x257F00`: it subtracts, saturating at 0).
std::uint32_t fadedAlpha(float curve);

// `0x257F00(word, amount)`: a table word's alpha after `amount` is taken off it, saturating at 0; nothing to take leaves the word alone. (A fade's amounts are never negative.)
std::uint32_t takeAlpha(std::uint32_t alpha, std::int32_t amount);

float fadeRamp(const FadeTable& table, std::int32_t timer, std::int32_t riseEnd, std::int32_t holdEnd, std::int32_t end, std::int32_t amplitude);

}  // namespace kamata::render::hud
