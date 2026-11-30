#pragma once
// The 99 trial's two pages of the table of the five best runs (the record's `trial_rank` / `trial_rank_ext`, the game's `0x1E2F2A8`): the name entry (state 0xE of `0x271BE8`, its page `0x270C78`) and the table
// itself (state 0xF). The rules of the table (the place, the insert, the name's trim) are `career/rules/trial_rank.h`; the results handler owns the state machine.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::trial99_table {

// The pages, called from the page function (`0x270C78`) after its common part: `laps` is the run's laps, `place` the word `0x1E30854`.
void drawNameEntry(MenuKit& kit, std::int32_t laps, std::int32_t place);
void drawTable(MenuKit& kit);

// A time as the pages show it (format `0x32CB28`: hours, minutes, seconds, milliseconds); the list page of the results uses it too.
std::uint32_t clockText(MenuKit& kit, std::int32_t milliseconds);

}  // namespace kamata::ui::menu::trial99_table
