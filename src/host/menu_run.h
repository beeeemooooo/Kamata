#pragma once
// The game's menus run by themselves, one tick at a time over the player's controls (K8 H0): the pad driver, the library's random stream and the menu screen, with no flow, no window and no device. The menus' shot
// (`kamata --menus --shot T`) and the tests step it; the windowed run has the same pieces inside its flow (the lead-in runs the pad driver, the flow lends the stream). Its tick 0 is the menus' first tick, entered as
// the title's Start enters them. K8: the menus' exit to the ending follows the flow's edge here too: the ending (`GameEnding`) runs over the menus and leads back to them, so a shot can show it.
#include <cstdint>
#include <optional>

#include "core/library_random.h"
#include "host/control_state.h"
#include "host/game_ending.h"
#include "host/menu_flow_screen.h"
#include "host/menu_pad_driver.h"

namespace kamata::host {

class MenuRun {
 public:
  // `libraryRandom` is the C library's random state when the menus start (the flow's own at the title's end; the game's value at that moment is not captured: docs/status/frontend-flow.md, capture C4).
  explicit MenuRun(MenuFlowScreen::Parts parts, std::uint32_t libraryRandom = 0) : random_{libraryRandom}, layers_(parts.layers), ending_(parts.quiet), screen_(std::move(parts)) { ending_.attach(&screen_, layers_); }

  // One tick: `controls` empty is a pad with nothing pressed. Returns whether the menus ended (the exit is `screen().exit()`); their exit to the ending does not end them: the ending's ticks follow, then the menus'.
  bool step(const std::optional<ControlState>& controls) {
    flow::ScreenInput input;
    input.start = controls && controls->start;
    input.pads = pads_.step(controls);
    if (inEnding_) {
      flow::ScreenContext context{random_, flow::ScreenExit::Ending, ticks_};
      if (ending_.step(input, context) == flow::ScreenStatus::Done) {
        inEnding_ = false;
        afterEnding_ = true;
      }
      ++ticks_;
      return false;
    }
    flow::ScreenContext context{random_, ticks_ == 0 ? flow::ScreenExit::Menus : (afterEnding_ ? flow::ScreenExit::Ending : flow::ScreenExit::Next), ticks_};
    afterEnding_ = false;
    const flow::ScreenStatus status = screen_.step(input, context);
    ++ticks_;
    if (status == flow::ScreenStatus::Done && screen_.exit() == flow::ScreenExit::Ending) {
      inEnding_ = true;
      return false;
    }
    return status == flow::ScreenStatus::Done;
  }

  MenuFlowScreen& screen() { return screen_; }
  // The picture of the tick just stepped: the ending's while it runs, else the menus'.
  ScreenPicture picture() const { return inEnding_ ? ending_.picture() : screen_.picture(); }
  const MenuPadDriver& pads() const { return pads_; }
  std::uint64_t ticks() const { return ticks_; }

 private:
  MenuPadDriver pads_;
  core::LibraryRandomStream random_;
  MenuLayers* layers_ = nullptr;   // the menus' conversion, which the ending draws through (taken before the parts move into the screen)
  GameEnding ending_;              // before the screen it is attached to: destroyed after it is no longer stepped
  MenuFlowScreen screen_;
  bool inEnding_ = false, afterEnding_ = false;
  std::uint64_t ticks_ = 0;
};

}  // namespace kamata::host
