#include "host/game_ending.h"

#include <cstdio>

#include "host/menu_flow_screen.h"
#include "host/menu_layers.h"
#include "host/menu_sound.h"
#include "ui/menu/kit/menu_state.h"
#include "ui/menu/machine/menu_screen.h"
#include "view/ending_helpers.h"

namespace kamata::host {

namespace {

namespace out = ui::menu::outside_word;

std::optional<std::size_t> rowOf(const char* name) {
  const int row = ui::menu::findScreenByName(name);
  return row < 0 ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(row));
}

}  // namespace

GameEnding::GameEnding(bool quiet) : quiet_(quiet), setupRow_(rowOf("ending_setup")), creditsRow_(rowOf("ending_credits")) { picture_.overlay = false; }

void GameEnding::attach(MenuFlowScreen* menus, MenuLayers* layers) {
  menus_ = menus;
  layers_ = layers;
  picture_.layers = layers;
}

void GameEnding::note(const std::string& line) {
  if (!quiet_) std::fprintf(stderr, "ending: %s\n", line.c_str());
}

ScreenPicture GameEnding::picture() const { return &picture_; }   // before the first tick its frame is null: nothing is drawn (as the results)

// The ending ends, saying why once: the flow leads back to the menus.
flow::ScreenStatus GameEnding::abandon(const std::string& why) {
  if (noted_.insert(why).second) note(why + "; back to the menus");
  return flow::ScreenStatus::Done;
}

flow::ScreenStatus GameEnding::step(const flow::ScreenInput& input, flow::ScreenContext& context) {
  if (menus_ == nullptr) return flow::ScreenStatus::Done;   // no menus to step over: the edge leads back to them
  if (!setupRow_ || !creditsRow_) return abandon("the registry does not list the ending's handlers");
  const bool entry = !started_ || context.tick != lastTick_ + 1;
  started_ = true;
  lastTick_ = context.tick;
  if (entry) {
    handler_ = out::kHandlerEndingSetup;   // the runner's state 0x11 wrote 0x60003
    menus_->loadMusic(view::ending_helpers::kEndingTrack);        // its set-up starts the track: read on the way in, as the game's entry read does
  }
  const std::size_t row = handler_ == out::kHandlerEndingSetup ? *setupRow_ : *creditsRow_;
  const ui::menu::MenuResult result = menus_->stepHandler(row, input.pads, handler_, context);
  picture_.frame = &menus_->frame();
  if (layers_ != nullptr) layers_->observe(menus_->frame(), kLayerKeyEnding);
  switch (result.kind) {
    case ui::menu::MenuResultKind::Exit:
      if (result.code == out::kHandlerStaffRoll) {
        handler_ = out::kHandlerStaffRoll;
        return flow::ScreenStatus::Running;
      }
      if (result.code == out::kHandlerMenus) {
        menus_->reloadMenusAfterEnding();
        return flow::ScreenStatus::Done;
      }
      return abandon("a handler ended with a word the host does not know (" + std::to_string(result.code) + ")");
    case ui::menu::MenuResultKind::Unported: return abandon("the ending reached a part that is not ported (state " + std::to_string(result.payload[2]) + ")");
    case ui::menu::MenuResultKind::Stay:
    case ui::menu::MenuResultKind::RaceStart: return flow::ScreenStatus::Running;
  }
  return flow::ScreenStatus::Running;
}

}  // namespace kamata::host
