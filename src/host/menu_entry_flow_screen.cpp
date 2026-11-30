#include "host/menu_entry_flow_screen.h"

#include <cstdio>
#include <string>

#include "flow/flow.h"
#include "host/loading_constants.h"
#include "ui/loading/loading_look.h"

namespace kamata::host {

flow::ScreenStatus MenuEntryFlowScreen::step(const flow::ScreenInput& input, flow::ScreenContext& context) {
  // A new stay is a tick that does not follow the screen's last one (the flow keeps `entered` for the whole stay). From the title, or the run's first entry, the entry's ticks run; from anything else the menus
  // go on at once (they were attached on the way there).
  const bool entry = !stepped_ || context.tick != lastTick_ + 1;
  stepped_ = true;
  lastTick_ = context.tick;
  if (entry && (menus_.screen == nullptr || context.entered == flow::ScreenExit::Menus)) {
    entering_ = true;
    forwarded_ = false;
    entryTick_ = 0;
    counter_ = 0;
    if (menus_.screen == nullptr) parts_.arrival.begin();   // the game's loader `0x24C838` starts with the entry's first tick (owner 2026-11-24: load when the original game does it)
  }
  if (entering_) {
    if (parts_.sound != nullptr) parts_.sound->beginTick();
    const bool ran = stepEntry(context);
    if (parts_.sound != nullptr) parts_.sound->endTick();
    if (ran && ++entryTick_ == kMenuEntryTicks) entering_ = false;   // the next tick is the menus' first (`0x24D290`)
    return flow::ScreenStatus::Running;
  }
  forwarded_ = true;
  return menus_.screen->step(input, context);
}

bool MenuEntryFlowScreen::stepEntry(flow::ScreenContext& context) {
  if (entryTick_ == kMenuEntryReseedTick) context.random.state = static_cast<std::uint32_t>(context.tick) + kGameTicksBeforeFlow;   // `0x299718`'s `srand(0x334DE0 + 1)`
  if (entryTick_ == kMenuEntryDrawnTicks && menus_.screen == nullptr) {   // the loader's last state: the menus are needed from here on
    if (failed_) {
      draw(false);
      return false;
    }
    const core::Outcome<const MenuParts*> arrived = parts_.holdLateLoad ? parts_.arrival.poll() : parts_.arrival.finish();
    std::string problem = arrived.ok() ? std::string() : arrived.error;
    if (problem.empty() && arrived.value == nullptr) {   // still loading: the loader's wait goes on drawing
      draw(true);
      return false;
    }
    if (problem.empty()) {
      const core::Outcome<Menus> attached = parts_.attach(*arrived.value);
      if (attached.ok() && attached.value.screen != nullptr && attached.value.picture != nullptr) menus_ = attached.value;
      else problem = attached.ok() ? "the menus' screen was not made" : attached.error;
    }
    if (!problem.empty()) {
      failed_ = true;
      if (parts_.failure != nullptr) parts_.failure->set("the menus cannot be loaded: " + problem);   // ends the run with the cause
      else std::fprintf(stderr, "kamata: the menus cannot be loaded: %s\n", problem.c_str());
      draw(false);
      return false;
    }
  }
  draw(entryTick_ < kMenuEntryDrawnTicks);
  return true;
}

void MenuEntryFlowScreen::draw(bool drawn) {
  frame_ = view::LoadingFrame{};
  frame_.tick = entryTick_;
  if (!drawn) return;   // the loader's last state and the handler's state 2 draw nothing
  ++counter_;
  if (parts_.loading != nullptr) ui::fillLoadingPicture(frame_, *parts_.loading, counter_);
}

}  // namespace kamata::host
