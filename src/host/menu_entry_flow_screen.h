#pragma once
// The menus' entry from the title (fast boot, docs/status/k8/fast-boot.md; docs/behaviour/menus.md 1): the game's handler `0x24D1D8` (word `0x50000`), which runs the menus' loader `0x24C838` once a tick until it
// answers, behind the "Now Loading" animation (`0x245A88`, the loader's tick), then hands over to the menus' tick (`0x50001`). It is the flow's `Mode::Menus` screen: an entry from the title runs the entry's
// ticks, then every tick goes to the menus' own screen (`MenuFlowScreen`); an entry from anything else (a race, the ending, a failed load) goes to the menus at once, as the game's `0x50001` does.
//
// The timeline is the game's, measured on the oracle's walk W1 (`k8-w1-pre`, the owner's recording r2b: the title's last tick 919, the handler `0x50000` from 920 to 1013, the menus' first tick 1014):
// 94 ticks, the first 92 drawing the animation with the counter 1 to 92 (the handler's first tick falls through into the loader, which draws), then the loader's last state and the handler's state 2, which
// draw nothing (a black picture). The counter steps by `1 + iGpffffa784` (the extra fields a slow frame took): 0 on the oracle's trace, so by 1 here, as the demo's wait does (loading-screen.md 2). At the
// entry's tick 31 the loader's sound bank set (`0x299718`) seeds the library with the game's tick number (`srand(0x334DE0 + 1)`: the state is the tick, 951 in W1). Its state 0 seeds again on every tick until
// its load answers; the trace shows one such tick (the state stays 951 at the ticks after it), so it is seeded once here.
//
// The menus themselves arrive through `MenuArrival` (the run builds them on a worker, `host/menu_loader.h`, which the entry starts at its first tick: the game's loader `0x24C838` runs behind the animation, owner
// 2026-11-24, "load when the original game does it"). They are asked for at the entry's tick 92, the loader's last state: a run played by hand that does
// not have them yet goes on drawing the animation (the loader's waits do: the counter goes on) until they are there; any other run waits for them there, so its ticks never depend on the menus' load (nor
// on the garage's car sets: such a run has no car gate, its pictures wait for them). When they are there, `attach` makes the menus' screens over them (once: a later entry from the title only runs the ticks); the entry then forwards to
// them, knowing them only as a screen and a picture. A setup that failed is a failure of the run (`failure`).
//
// Not ported (D1958): the loader's state 4 stops the title's music (`0x2A13A0`) at the entry's tick 7, where the flow's music stops at the entry's first tick (the menus' mode renders its own sound); the
// banks the loader's state 0xD sets and releases are the menus' sound's from the start.
//
// The sound: the menus' mode renders its own block each tick (`LeadSounds`), so each entry tick renders one on `sound` with no call in it (a cue of the title plays out).
#include <cstdint>
#include <functional>

#include "core/outcome.h"
#include "flow/screen.h"
#include "host/menu_arrival.h"
#include "host/race_failure.h"
#include "host/screen_picture.h"
#include "host/screen_sound.h"
#include "ui/loading/loading_constants.h"
#include "view/loading_frame.h"

namespace kamata::host {

// The entry's timeline (measured, above).
inline constexpr std::uint32_t kMenuEntryTicks = 94, kMenuEntryDrawnTicks = 92, kMenuEntryReseedTick = 31;

class MenuEntryFlowScreen final : public flow::Screen, public ScreenPictureSource {
 public:
  // The menus' own screen (`MenuFlowScreen`), as the entry forwards to it: its steps and its picture.
  struct Menus {
    flow::Screen* screen = nullptr;
    const ScreenPictureSource* picture = nullptr;
  };
  // Makes the menus' screens over the parts the arrival gave and returns the menus' own, or why it cannot (`FlowLead::attachMenus`).
  using Attach = std::function<core::Outcome<Menus>(const MenuParts&)>;
  struct Parts {
    MenuArrival& arrival;
    Attach attach;
    const ui::LoadingConstants* loading = nullptr;   // the animation's constants; null: the entry's ticks draw nothing (a run with no loading art)
    ScreenSound* sound = nullptr;                    // null: no block is rendered (a silent run)
    bool holdLateLoad = false;                       // played by hand: menus not there yet hold the entry (else the entry waits for them)
    RaceFailure* failure = nullptr;                  // where a failed setup is said (null: standard error, and the entry holds)
  };
  explicit MenuEntryFlowScreen(Parts parts) : parts_(std::move(parts)) {}

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override { return forwarded_ ? menus_.screen->exit() : flow::ScreenExit::Next; }
  ScreenPicture picture() const override { return forwarded_ ? menus_.picture->picture() : ScreenPicture(&frame_); }   // the tick that just ran: an entry tick (its last, black, included) or the menus'

  // Whether the menus are attached.
  bool attached() const { return menus_.screen != nullptr; }
  // Whether the entry's ticks are running (the tests).
  bool entering() const { return entering_; }

 private:
  // The entry's tick: false while the menus are awaited (the tick is held).
  bool stepEntry(flow::ScreenContext& context);
  void draw(bool drawn);

  Parts parts_;
  Menus menus_;
  bool stepped_ = false;
  std::uint64_t lastTick_ = 0;
  bool entering_ = false;
  bool forwarded_ = false;   // the last tick went to the menus (their picture and exit are the screen's)
  std::uint32_t entryTick_ = 0;   // the entry's ticks run, held ticks not counted
  std::uint32_t counter_ = 0;     // the animation's counter (`0x1E30854`)
  bool failed_ = false;
  view::LoadingFrame frame_;
};

}  // namespace kamata::host
