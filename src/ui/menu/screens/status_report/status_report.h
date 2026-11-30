#pragma once
// Screen 14, status report (and the new-entry letter) (docs/behaviour/menus/status_report.md): a stub until its function is ported (K8 U0d).
#include <cstddef>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// (The turntable it runs, its car model's load site and the count the host gives it are the kit's: `kit/ext/turntable.h`.)
MenuResult stepStatusReport(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
