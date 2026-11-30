#pragma once
// The screen browser (K8 H0, docs/K8_PLAN.md 3.6; `kamata --menus --browse`): a developer's tool of ours, small on purpose. It keeps the list of the screens the dispatcher reaches (the registry's rows with a group and a
// screen word), which of them is chosen, and whether the menu's ticks are held; it reads the browser's keys as edges. Entering a screen is the menu flow screen's work (it sets the group, screen and state words to the
// entry values, state 0, over the chosen record); this class says which screen and when.
//   F1 / F2  the screen before / after in the registry (enters it)
//   F3       hold / release the menu's ticks
//   F4       one tick for each press, while the ticks are held
//   F5       enter the chosen screen again from its entry values
// A tick of the menu's overlay says the group, screen and state words and the counts of calls, sounds and scene requests (`MenuFlowScreen`).
#include <cstddef>
#include <string_view>
#include <vector>

#include "host/control_state.h"

namespace kamata::host {

class MenuBrowser {
 public:
  MenuBrowser();

  // The chosen screen by its registry name (the folder in `src/ui/menu/screens`); false for a name the registry does not have or the dispatcher does not reach (a VS state, a page of a runner, the race's menus, the
  // ending).
  bool choose(std::string_view name);

  struct Decision {
    bool enter = false;   // enter the chosen screen now (a key moved the choice, or asked again)
    bool run = true;      // make this tick of the machine
  };
  // One tick of keys: the edges since the last tick.
  Decision update(const BrowserKeys& keys);

  // The registry row of the chosen screen, or -1 when none is chosen yet.
  int row() const { return chosen_ < 0 ? -1 : rows_[static_cast<std::size_t>(chosen_)]; }
  bool chosenAny() const { return chosen_ >= 0; }
  bool paused() const { return paused_; }
  std::size_t count() const { return rows_.size(); }
  std::size_t position() const { return chosen_ < 0 ? 0 : static_cast<std::size_t>(chosen_); }

 private:
  std::vector<int> rows_;   // registry rows reachable by the dispatcher, in the registry's order
  int chosen_ = -1;
  bool paused_ = false;
  BrowserKeys last_;
};

}  // namespace kamata::host
