#include "ui/menu/screens/controller1_setup/controller1_setup.h"

#include "ui/menu/kit/ext/controller_page.h"
#include "ui/menu/kit/ext/options_list.h"

namespace kamata::ui::menu {

// The dispatcher's case 6: the sliding list `0x290B98(0)`, then `0x2BA8E0(0)`, the controller page of port 0 (kit/ext/controller_page.h; its step draws the list again). A state the page does not port (10 to 24, the
// pads of types 3 and 4) is reported as `Unported` with the state as its sub.
MenuResult stepController1Setup(MenuKit& kit, std::size_t row) {
  options::slidingList(kit, 0, 0x24F5E4);
  const controller_page::Outcome outcome = controller_page::step(kit, kit.state().screen[row].data(), 0);
  if (outcome.kind != controller_page::Outcome::Kind::Running) return unportedScreen(2, 6, outcome.state);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
