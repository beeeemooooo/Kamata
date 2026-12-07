#pragma once
// The parts of the class and round screen: its pool, the helpers the three sub-screens share and the sub-screens themselves (the class list, the round list with the EXTRA rows, the course roll). The dispatcher
// `stepSelectClassRound` (select_class_round.cpp) picks one by the flag word, as the game's `0x262558` does.
#include "ui/menu/screens/select_class_round/select_class_round_tables.h"

namespace kamata::ui::menu::class_round {

using kit::ext::cast::asInt;
using kit::ext::cast::asWord;
using Arg = u1b::FormatArg;

// The screen's pool: the two game globals the round list keeps (`0x333EB0`, `0x333EB4`) and what it hands to the runner. Padding free.
struct ClassRound {
  std::uint32_t cursorBack = 0;      // 0x333EB0
  std::uint32_t pending = 0;         // 0x333EB4
  std::uint32_t finished = 0;
  std::uint32_t course = 0;
  std::uint32_t timeOfDay = 0;
  std::uint32_t reverse = 0;
};

inline int toInt(float v) { return static_cast<int>(v); }
std::uint32_t bitsOf(float v);
// A text the game formats with "%s" from a pointer of a table: the pointer's string, in the pool as a format record.
std::uint32_t pointedText(MenuKit& kit, std::uint32_t format, std::uint32_t tableAddress);
int recordClass(MenuKit& kit);
// The 3D letters the game draws through `0x258CD8` are scene requests: their cursor (x, y, z) says where.
void letters(MenuKit& kit, Site site, std::uint32_t which, float x, float y, float z);
// The class's name plate, `0x24C208(0x20, x, y, 0, selection, 0x40, colour)`.
void classPlate(MenuKit& kit, Site colourSite, int colourId, int x, int y, std::uint32_t row);
// The fade of an entry that the case 2 and 3 text lines use: `127 - ease`.
int easeAlpha(MenuKit& kit, Site site, int counter);
// `0x265A20`: the random course order of a class of four rounds and each course's variant.
void shuffleCourses(MenuKit& kit);

// The sub-screens: the flag word 0 and 1 (the class list), 2 and 3 (the round list) and 4 and 5 (the course roll).
MenuResult classList(MenuKit& kit, ClassRound& s);
MenuResult roundList(MenuKit& kit, ClassRound& s, int classRow);
MenuResult courseRoll(MenuKit& kit, ClassRound& s, int classRow);

}  // namespace kamata::ui::menu::class_round
