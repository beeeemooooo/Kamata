#pragma once
// The VS machine's pool, reached from a MenuState (D2009). The pool is the VS entry's registry row (`kPoolScreen`, kit/ext/vs_machine.h); the states and the host reach it through these two functions. They are here and
// not in the kit because they need the registry (the kit does not know it). The namespace is the kit's `vs`, where the pool's other accessors are.
#include <cstdint>

#include "ui/menu/kit/ext/vs_machine.h"
#include "ui/menu/kit/menu_state.h"

namespace kamata::ui::menu::kit::ext::vs {

// The entry's pool in the menu state. The registry must hold the entry (a contract violation otherwise: a state writing into another screen's pool is worse than a stop).
Pool& poolOf(MenuState& state);
const Pool& poolOf(const MenuState& state);

// The pool's word that stands for the game's address (a block word, a frame word or a player word). An address the pool does not hold is a contract violation.
std::uint32_t& wordByAddress(Pool& pool, std::uint32_t address);

}  // namespace kamata::ui::menu::kit::ext::vs
