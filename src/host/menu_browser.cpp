#include "host/menu_browser.h"

#include "ui/menu/machine/menu_screen.h"

namespace kamata::host {

MenuBrowser::MenuBrowser() {
  const auto registry = ui::menu::screenRegistry();
  for (std::size_t i = 0; i < registry.size(); ++i) {
    const ui::menu::ScreenEntry& entry = registry[i];
    if (entry.kind == ui::menu::ScreenKind::Dispatcher && entry.group != 255 && entry.screen != 255) rows_.push_back(static_cast<int>(i));
  }
}

bool MenuBrowser::choose(std::string_view name) {
  const auto registry = ui::menu::screenRegistry();
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    if (name == registry[static_cast<std::size_t>(rows_[i])].name) {
      chosen_ = static_cast<int>(i);
      return true;
    }
  }
  return false;
}

MenuBrowser::Decision MenuBrowser::update(const BrowserKeys& keys) {
  Decision decision;
  const auto edge = [&](bool now, bool before) { return now && !before; };
  const int count = static_cast<int>(rows_.size());
  if (count > 0 && edge(keys.next, last_.next)) {
    chosen_ = chosen_ < 0 ? 0 : (chosen_ + 1) % count;
    decision.enter = true;
  } else if (count > 0 && edge(keys.previous, last_.previous)) {
    chosen_ = chosen_ < 0 ? count - 1 : (chosen_ + count - 1) % count;
    decision.enter = true;
  } else if (chosen_ >= 0 && edge(keys.restart, last_.restart)) {
    decision.enter = true;
  }
  if (edge(keys.pause, last_.pause)) paused_ = !paused_;
  decision.run = !paused_ || keys.step;   // a held tick is made while F4 is down; the flow ticks sixty times a second, so a tap is a few: a press is the edge
  if (paused_ && keys.step && !edge(keys.step, last_.step)) decision.run = false;   // one tick for each press of F4
  if (decision.enter) decision.run = true;
  last_ = keys;
  return decision;
}

}  // namespace kamata::host
