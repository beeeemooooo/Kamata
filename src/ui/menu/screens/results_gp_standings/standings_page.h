#pragma once
// The Grand Prix standings' points page (`0x26B030`, K8 U6), drawn by R2 (results_gp_standings.cpp) in its state 0xF, and the class's trophy model the state 0xE loads. Private to the screen's folder.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::gp_standings {

inline constexpr std::int32_t kClasses = 6;   // the class word's range, 0 to 5 (the caller checks it)

// The award model of a class's trophy, in the garage's numbering (resource entry 0x280 plus twice the number): 0xA plus the class's index in the game's table 4, 0, 1, 2, 3, 5.
std::int32_t trophyModel(std::int32_t classWord);
inline constexpr std::int32_t kAwardModelFirst = 0x280;

// One tick of the page: the fade from black over its first 90 ticks, the hint strip's set, the class line, an OK list, the information line (0x3E) and the picture; the points box (`0x252CC0`, an inline packet;
// the common file's packet 0) through a fading colour; then the trophy (`0x266E00`) turning under a camera that rises over the first 120 ticks (the scene: `ResultsTrophy` and `CarCamera`).
void drawPointsPage(MenuKit& kit, std::int32_t classWord);

}  // namespace kamata::ui::menu::gp_standings
