#pragma once
// The team colour page (docs/behaviour/menus/new_entry_names.md, factory.md): the drawing `0x2845F0` and the copy of a preset into the record, shared by the New Entry name screen (screen 0x13, state 3) and the
// factory (screen 0x16, state 3), which run the same functions. Free functions over `MenuKit&` in the kit's `ext/`.
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::colour_page {

inline constexpr int kPresetCount = static_cast<int>(exe::kPresetCount);   // the cards, and the choices of the page's list
inline constexpr int kSlideTicks = 0x14;                                  // the cards' slide: the counter's value when the page starts, and its length

// 0x2845F0: the heading, the two names, the preset's letter, and the four cards sliding in from the sides (the selection is the block's `0x1E3082C`, the one before it `0x1E30834`), then the backdrop `0x284EE8`.
// Steps the counter `0x1E3081C`. A sub-mode `0x1E30828` of -1 (the cards still loading) draws no cards: the New Entry screen calls it in every sub-mode, the factory only above 0.
void draw(MenuKit& kit);

// The loop at the end of the colour decisions: the record's `team_colours[colour_slot]` becomes the four colours of the preset `colour_preset` (twelve bytes of the executable's table `0x3055F8`).
void storePreset(MenuKit& kit, const exe::ExeTables& tables);

}  // namespace kamata::ui::menu::kit::ext::colour_page
