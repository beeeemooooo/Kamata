#pragma once
// The packed colour of a team colour index (rule RL06's pure part; the game's `0x274B08`): the colour index is remapped by the emblem choice, the colour is read
// from the record's team-colour table of the chosen colour slot, each channel is lifted by 30, and the three are packed with the top bit set (a colour word
// the menus' draws use, for example a swatch: the callers `0x24DE90` and `0x274588` take its alpha off and add their own). The model entry choice and the
// paint loads of `0x274240` are loader code and not here.
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

// The index is remapped by `emblem_index`: with 1 it becomes 1 when above 1 and 0 otherwise; with 0 it becomes 1 when it is 1 and 0 otherwise; with any
// other value it stays. The colour read is `team_colours[colour_slot][remapped]`: both must be in range (colour_slot 0..2, remapped 0..3); outside that the
// game reads bytes beyond the table, which no rule uses, and this returns 0. The result is the sum the game forms (a red of 226 or more carries into green).
std::uint32_t packed_team_colour(const Record& record, std::uint32_t index);

}  // namespace kamata::career
