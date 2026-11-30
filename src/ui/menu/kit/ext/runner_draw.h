#pragma once
// Drawing helpers of the Grand Prix runner's class and round screen (docs/status/k8/requests/u1b-runner-support.md), free functions over `MenuKit&`: the text with a faded colour `0x276A18`, the colour table's
// darkening `0x257F50`, the class screen's backdrop `0x262298` and the little arrow boxes `0x262190`.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::runner {

// `0x276A18(font, x, y, colour id, alpha)`: saves the colour entry, lowers its alpha, draws the text in it and restores it. The text is what the game formatted into its shared buffer: `textRef`. The
// primitive is a tail call into the restore, so the restore carries the caller's own return address `site`; its inner calls carry the function's own.
void textFaded(MenuKit& kit, Site site, int font, int x, int y, int colourId, int alpha, std::uint32_t textRef);

// `0x276968(id, x, y, depth, flag, colour id, alpha)`: the same for a sprite (the course picture's frame). Its restore is a tail call, so it carries the caller's `site`.
void spriteFaded(MenuKit& kit, Site site, int id, int x, int y, std::uint32_t depth, int flag, int colourId, int alpha);

// `0x257F50(id, amount)`: darkens the red, green and blue bytes of a colour entry (not logged by the oracle).
void colourDarken(MenuKit& kit, int id, int amount);

// `0x262298(picture, frame)`: the class screen's backdrop. `picture` below 0 draws no picture sprite.
void classBackdrop(MenuKit& kit, int picture, int frame);

// `0x262190()`: the ten little arrow boxes of the round list (with `0x261FD0`'s packets).
void arrowBoxes(MenuKit& kit);

}  // namespace kamata::ui::menu::kit::ext::runner
