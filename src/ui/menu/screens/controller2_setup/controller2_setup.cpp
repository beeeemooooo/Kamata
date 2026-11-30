#include "ui/menu/screens/controller2_setup/controller2_setup.h"

#include "ui/menu/kit/ext/controller_page.h"
#include "ui/menu/kit/ext/options_list.h"

namespace kamata::ui::menu {

// The dispatcher's case 7: the sliding list `0x290B98(1)`, then `0x2BA8E0(1)`, the controller page of port 1 (kit/ext/controller_page.h). Walked on W4x (the VS probe's connected port 1); a state the page does not port (10 to 24) is reported as `Unported`.
MenuResult stepController2Setup(MenuKit& kit, std::size_t row) {
  options::slidingList(kit, 1, 0x24F5FC);
  const controller_page::Outcome outcome = controller_page::step(kit, kit.state().screen[row].data(), 1);
  if (outcome.kind != controller_page::Outcome::Kind::Running) return unportedScreen(2, 7, outcome.state);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
