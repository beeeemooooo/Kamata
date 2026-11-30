#pragma once
// Screen S-DUEL, the duel pairing page (docs/behaviour/menus/duel_pairing.md): the Duel runner's state 1, `0x27FEC8` (the choice) then `0x2801E0` (the drawing). It picks the opponent among the rivals the record
// has made available, and hands the runner the race words `0x1DBFCEC` (the opponent), `0x1DBFCF8` (the course) and `0x1DBFCFC` (the time of day).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepDuelPairing(MenuKit& kit, std::size_t row);

// What the page chose, as the game's words (written when the choice is confirmed, read by the runner's states 5 and 6).
struct DuelChoice {
  std::uint32_t opponent = 0;    // 0x1DBFCEC
  std::uint32_t course = 0;      // 0x1DBFCF8
  std::uint32_t timeOfDay = 0;   // 0x1DBFCFC
  std::uint32_t reverse = 0;     // 0x1DBFCF0
};
DuelChoice duelChoice(const MenuState& state, std::size_t row);

}  // namespace kamata::ui::menu
