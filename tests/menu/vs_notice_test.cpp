// The main menu's VS item in the first version (D2009): selecting it shows Kamata's coming-soon notice over the menu, never enters screen 0x0D, and leaving returns to the menu with the cursor on VS.
#include <cstdio>

#include "check.h"
#include "ui/menu/kit/ext/coming_soon_notice.h"
#include "ui/menu/machine/menu_machine.h"
#include "ui/menu/screens/main_menu/main_menu.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
using kamata::view::MenuPrimitive;

class Cues : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn, std::span<const std::int32_t> args) override {
    if (!args.empty()) last = args[0];
    return 0;
  }
  std::uint32_t random(Site) override { return 0; }
  std::int32_t last = -1;
};

struct Rig {
  Cues services;
  kamata::view::MenuCallFrame frame;
  MenuState state = makeMenuStart();
  CallRecorder calls;
  KitTables tables;
  kamata::career::Record record{};
  MenuPads pads;
  MenuContext context{frame, services, tables, calls, record};
  MenuKit kit{state, pads, context};
  std::size_t row = static_cast<std::size_t>(findScreenByName("main_menu"));

  // One tick of the main menu with `decision` and `cancel` pressed (or not); the frame is the tick's.
  void tick(bool decision, bool cancel) {
    frame = {};
    calls.reset();
    pads.pad[0].decision = decision ? 0x40 : 0;
    pads.pad[0].cancel = cancel ? 0x10 : 0;
    stepMainMenu(kit, row);
  }
  bool noticeUp() const { return state.screen[row][3] != 0; }   // the pool: the silhouette's three words, then the notice's `open`
  bool drewNotice() const {
    for (const auto& call : frame.calls)
      if (call.primitive == MenuPrimitive::Text && call.site == 0x7F000003) return true;
    return false;
  }
  bool enteredScreen(std::uint32_t screen) const {
    for (const auto& call : frame.calls)
      if (call.primitive == MenuPrimitive::EnterScreen && call.ints[0] == screen) return true;
    return false;
  }
};

// A main menu waiting on the VS item (the rig holds references to itself, so it is set up in place).
void waiting(Rig& rig) {
  rig.state.block[word::kGroup] = 2;
  rig.state.block[word::kScreen] = 4;
  rig.state.block[word::kSubMode] = 1;
  rig.state.block[word::kSelV] = 2;
}

}  // namespace

int main() {
  CHECK(findScreenByName("main_menu") >= 0);

  // Decision on VS: the notice opens, screen 0x0D is not entered, the menu stays the main menu.
  Rig a;
  waiting(a);
  a.tick(true, false);
  CHECK(a.noticeUp() && a.drewNotice() && !a.enteredScreen(0xD));
  CHECK(a.state.block[word::kScreen] == 4 && a.state.block[word::kSubMode] == 1);

  // The tick that opened it does not poll the buttons (even with the decision word still set); with the buttons up it stays; the decision closes it back on VS (and does not select VS again on that tick).
  CHECK(a.state.screen[a.row][4] == 1);   // one tick counted
  a.tick(false, false);
  CHECK(a.noticeUp() && a.drewNotice());
  a.tick(true, false);
  CHECK(!a.noticeUp() && a.state.block[word::kScreen] == 4 && a.state.block[word::kSubMode] == 1 && a.state.block[word::kSelV] == 2);

  // The cancel button closes it too, with the game's cancel cue.
  Rig b;
  waiting(b);
  b.tick(true, false);
  b.tick(false, false);
  b.tick(false, true);
  CHECK(!b.noticeUp() && b.services.last == 1 && b.state.block[word::kSelV] == 2);
  b.tick(false, false);
  CHECK(!b.noticeUp() && !b.drewNotice());

  // Nobody presses: the notice ends by itself.
  Rig c;
  waiting(c);
  c.tick(true, false);
  for (std::uint32_t i = 0; i < kComingSoonTimeout + 2 && c.noticeUp(); ++i) c.tick(false, false);
  CHECK(!c.noticeUp() && c.state.block[word::kSelV] == 2 && c.state.block[word::kScreen] == 4);

  // The other items are untouched: Load (item 3) still enters its screen through the fade.
  Rig d;
  waiting(d);
  d.state.block[word::kSelV] = 3;
  d.tick(true, false);
  CHECK(!d.noticeUp() && d.state.block[word::kSubMode] == 2);

  if (g_failures == 0) std::printf("vs notice: ok\n");
  return g_failures == 0 ? 0 : 1;
}
