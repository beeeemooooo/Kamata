#pragma once
// The Time Attack results' page (`0x26E0C8`, called at the end of every tick of the handler `0x26F6E0`): the class line, the choice lists (the results' RESULT / SECTION / REPLAY / NEXT of states 0xB, the RETRY / TA MENU / EXIT
// of 0xD, the confirm of 0xF), the run's page (total, speed and the lap rows; or the sector page), the name entry's page (0xC) and the two tables of the five best (0xD). The handler owns the state machine.
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::time_attack_results {

inline constexpr std::uint32_t kStateList = 0xB, kStateName = 0xC, kStateChoice = 0xD, kStateLeave = 0xE, kStateConfirm = 0xF;

// The handler's globals the page reads too: the places the run took in the total and the lap table (-1 for none), and the leave word (2 for YES at the confirm, 0 for NO).
inline constexpr std::uint32_t kPlaceWordTotal = 0x1E30854, kPlaceWordLap = 0x1E30858, kLeaveWord = 0x1E30870;

inline std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// What the handler and the page ask of the run: the class word (`0x1E2D14C`, the Time Attack class block), the course kind (course + 7 * direction) and whether all three laps were run (the lap word is 4).
struct Run {
  int timeClass = 0;
  std::size_t kind = 0;
  bool finished = false;
};

Run runOf(MenuKit& kit);

void drawPage(MenuKit& kit);

}  // namespace kamata::ui::menu::time_attack_results
