#include "ui/menu/screens/vs_entry/vs_pool.h"

#include "core/contract.h"
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu::kit::ext::vs {

namespace {

std::size_t poolRow() {
  const int row = findScreenByName(kPoolScreen);
  if (row < 0) core::contractViolation("the registry has no VS entry: the VS states have no pool");
  return static_cast<std::size_t>(row);
}

}  // namespace

Pool& poolOf(MenuState& state) { return state.screen[poolRow()]; }

const Pool& poolOf(const MenuState& state) { return state.screen[poolRow()]; }

std::uint32_t& wordByAddress(Pool& pool, std::uint32_t address) {
  for (std::size_t i = 0; i < kPoolAddresses.size(); ++i)
    if (kPoolAddresses[i] == address) return pool[i];
  core::contractViolation("the VS pool holds no word at the address asked for");
}

}  // namespace kamata::ui::menu::kit::ext::vs
