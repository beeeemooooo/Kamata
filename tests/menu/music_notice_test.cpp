// The options' MUSIC PLAYER item in the first version (D2014): the decision on the item shows the coming-soon notice over the options list at once (no time of day, no screen 0x0B, no hand-off, no sound or loader
// call, no exit to the host); the decision, the cancel button or the timeout close it and the options are exactly where the item left them (list state, cursor on MUSIC PLAYER). The notice is VS's code
// (menu_vs_notice_unit pins its look).
#include <cstdio>

#include "check.h"
#include "ui/menu/kit/ext/coming_soon_notice.h"
#include "ui/menu/machine/menu_machine.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
using kamata::view::MenuPrimitive;

class Services : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn, std::span<const std::int32_t>) override {
    ++sounds;
    return 0;
  }
  std::uint32_t random(Site) override { return 0; }
  std::int32_t loader(Site, LoaderFn, std::span<const std::int32_t>) override {
    ++loads;
    return 1;
  }
  int sounds = 0, loads = 0;
};

struct Rig {
  Services services;
  kamata::view::MenuCallFrame frame;
  MenuState state = makeMenuStart();
  CallRecorder calls;
  KitTables tables;
  kamata::career::Record record{};
  MenuPads pads;
  MenuContext context{frame, services, tables, calls, record};
  const std::size_t row = static_cast<std::size_t>(findScreenByName("options_menu"));

  MenuResult tick(bool decision, bool cancel) {
    frame = {};
    calls.reset();
    pads.pad[0].decision = decision ? 0x40 : 0;
    pads.pad[0].cancel = cancel ? 0x10 : 0;
    return stepMenu(state, pads, context);
  }
  bool noticeUp() const { return state.screen[row][1] != 0; }   // the pool: the opening's steps, then the notice's `open`
  int noticeLines() const {
    int n = 0;
    for (const auto& call : frame.calls)
      if (call.primitive == MenuPrimitive::Text && (call.site == 0x7F000003 || call.site == 0x7F000005)) ++n;
    return n;
  }
  bool enteredScreen() const {
    for (const auto& call : frame.calls)
      if (call.primitive == MenuPrimitive::EnterScreen) return true;
    return false;
  }
  // The options' list waiting on `item`.
  void waiting(std::uint32_t item) {
    state.block[word::kGroup] = 2;
    state.block[word::kScreen] = 5;
    state.block[word::kState] = 2;
    state.block[word::kSubMode] = 1;
    state.block[word::kSelV] = item;
  }
  bool onTheItem() const { return state.block[word::kScreen] == 5 && state.block[word::kState] == 2 && state.block[word::kSubMode] == 1 && state.block[word::kSelV] == 5; }
};

}  // namespace

int main() {
  CHECK(findScreenByName("options_menu") >= 0);

  // The decision on MUSIC PLAYER: the notice opens in that tick (two lines), nothing is entered or started; it ignores the buttons on that tick and the next ones with the buttons up; the decision closes it.
  Rig a;
  a.waiting(5);
  CHECK(a.tick(true, false).kind == MenuResultKind::Stay);
  CHECK(a.noticeUp() && !a.enteredScreen() && a.onTheItem());   // (opened; it is drawn from the next tick, in place of the list)
  CHECK(a.services.loads == 0);   // (the decision's own cue may sound)
  const int cues = a.services.sounds;
  CHECK(a.tick(true, false).kind == MenuResultKind::Stay && a.noticeUp() && a.noticeLines() == 2 && a.onTheItem());   // the first drawn tick does not poll the buttons (the decision still set)
  CHECK(a.tick(false, false).kind == MenuResultKind::Stay && a.noticeUp() && a.noticeLines() == 2 && a.onTheItem());
  CHECK(a.services.sounds == cues && a.services.loads == 0);
  CHECK(a.tick(true, false).kind == MenuResultKind::Stay);
  CHECK(!a.noticeUp() && a.onTheItem() && !a.enteredScreen());
  // Back in the list: the next tick draws no notice and a decision opens it again.
  a.tick(false, false);
  CHECK(!a.noticeUp() && a.noticeLines() == 0 && a.onTheItem());
  a.tick(true, false);
  CHECK(a.noticeUp());

  // The cancel button closes it and does not leave the options (the list's cancel would move the cursor to EXIT).
  Rig b;
  b.waiting(5);
  b.tick(true, false);
  b.tick(false, false);
  b.tick(false, true);
  CHECK(!b.noticeUp() && b.onTheItem());
  b.tick(false, false);
  CHECK(b.onTheItem());

  // Nobody presses: it ends by itself, after VS's timeout.
  Rig c;
  c.waiting(5);
  c.tick(true, false);
  for (std::uint32_t i = 0; i < kComingSoonTimeout + 2 && c.noticeUp(); ++i) c.tick(false, false);
  CHECK(!c.noticeUp() && c.onTheItem());

  // The other items are untouched: the sound item (2) still enters its page and shows no notice.
  Rig d;
  d.waiting(2);
  d.tick(true, false);
  CHECK(!d.noticeUp() && d.enteredScreen() && d.state.block[word::kScreen] == 8);

  if (g_failures == 0) std::printf("music notice: ok\n");
  return g_failures == 0 ? 0 : 1;
}
