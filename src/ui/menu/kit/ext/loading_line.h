#pragma once
// The "NOW LOADING..." line with its turning spinner that the screens draw at the foot of the page while a load runs (K8 U5: the garage's demo `0x27B138` states 0x14, 0x18 and 0x19, the factory's car page
// `0x28F580` sub-modes -2 and -1 and its car sub-page `0x28E148` page 5). Each screen has its own copy of the format ("NOW LOADING...%c") and of the spinner's four characters ("|\-/") in the executable; the
// code around them is the same: the spinner's character a quarter of the frame counter along (the signed division by 4 and the remainder of 4 as the compiler wrote them), formatted into the shared buffer,
// then the colour 0xFB fetched and the text drawn at (0x1AC, 0x13D) in font 0.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext {

// A screen's copy of the line's two executable addresses.
struct LoadingLine {
  std::uint32_t format = 0;    // "NOW LOADING...%c"
  std::uint32_t spinner = 0;   // the four characters
};

// One tick of the line: `colour` and `text` are the screen's sites of the colour fetch and of the text call.
void loadingLine(MenuKit& kit, const LoadingLine& line, Site colour, Site text);

}  // namespace kamata::ui::menu::kit::ext
