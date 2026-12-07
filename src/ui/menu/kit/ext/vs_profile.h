#pragma once
// D2009, the VS menu: a player's profile in the VS block (`0x2B36D8`, `0x2B0F38`). The frame lane implements them (vs_profile.cpp); the player lane's pages call them too.
#include "career/record.h"
#include "ui/menu/kit/ext/vs_machine.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::vs {

// `0x2B36D8(player)`: the default profile of a player ("RIDGECITY PRESET", the preset colours from the executable's table at 0x3055F8) into the player's profile (`kProfileName` + 0x110 * player) and the per-player
// bytes at `kPlayerBytes`. The executable's table is read through `kit.exeByte`.
void defaultProfile(MenuKit& kit, Pool& pool, int player);

// `0x2B0F38(player, record)`: the player's profile from the career record: the name, the car states, the points, the gearbox choice, the emblem, the colour slot and the three colour groups of the record's team
// colours, into the same places `defaultProfile` writes; then the profile's flag is 0.
void copyProfile(Pool& pool, int player, const career::Record& record);

}  // namespace kamata::ui::menu::kit::ext::vs
