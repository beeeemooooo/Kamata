#pragma once
// What the card menu's two machines share (K8 U3a; docs/behaviour/menus/load_game.md and memory_card.md): the load screen's `0x2B03A8` and the save step's `0x2ADFD8` are two machines with globals of their own, and
// both call these functions of the game: the card UI's resource loader `0x2A9AF8`, the file choice `0x2AA668` (its second argument says the mode: 0 load, 1 save), the file list `0x2A9E50` and the save slots' scene
// `0x2AAA60`. Their call sites are inside the functions, so the trace's sites are the same for both callers; what differs is passed in (the chosen file is `0x3141C0` in the load mode, `0x3141C8` in the save mode).
// Free functions over `MenuKit&` in the card namespace, beside the card library's wrapper models (card_library.h).
#include <cstdint>

#include "ui/menu/kit/ext/card_library.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::card {

// `0x2A9AF8`'s step word (`0x3344DC`), and a recorded stand-in: the icon pack's section reader `0x293A78` answers on its second poll.
struct UiState {
  std::uint32_t step = 0;
  std::uint32_t sectionPolls = 0;
};

// `0x2AA668`'s two words (`0x334518`, `0x33451C`).
struct PickState {
  std::uint32_t step = 0;
  std::uint32_t answer = 0;
};

// `0x251230(id)`: the information line's text id (the call and the block word `0x1E3083C`), as the card screens make it.
void setTextId(MenuKit& kit, Site site, std::uint32_t id);

// `0x2A9AF8`: the card UI's two resource loads (the file icons' pack and the model's textures), the section reader's wait, then the card records set up (`0x2A93D8`: the header of port 0, the data buffer cleared).
// 1 when it is done.
int cardUi(MenuKit& kit, UiState& state, Header& header, Directory& directory);

// `0x2AA668(ticks, mode)`: the choice among the three files. -1 the file is taken, -2 the cancel button was pressed, 0 otherwise (after 16 ticks the cursor moves, the information line follows it and the chosen file is
// written to `selected`). The other mode's own choice (`0x335064` set: the player-two save's YES / NO) is not ported: neither caller reaches it.
int pickFile(MenuKit& kit, PickState& state, const Header& header, int ticks, int mode, std::int32_t& selected);

// `0x2A9E50(ticks)`: the list of the three files with the cursor, the easing bar and the chosen file's details (the load and save layout; the other mode's 3D panels are not ported).
void drawFileList(MenuKit& kit, const Header& header, const Directory& directory, std::int32_t selected, std::int32_t ticks);

// `0x2AAA60`: the three save slots turning, a scene request (kind SaveSlots) with the words that say which is chosen, which hold a career, the turn and `ticks`. `site` is the caller's; `angle` is the turn
// (`gp - 0x6130`, the bits of a float the game shares between its callers).
void saveSlotsScene(MenuKit& kit, Site site, const Header& header, const Directory& directory, std::int32_t selected, std::int32_t ticks, std::uint32_t& angle);

// The YES / NO question `0x2AA908(0, port)` and the three pieces of text the card screens draw round it (shared by the save step's questions and the load screen's). The game keeps one copy of the function's two
// words, `step` (`0x3344D8`) and `answer` (`0x334CF8`), for both callers; the port keeps one copy per screen's pool, which is harmless because the step goes back to 0 on every decision. The second argument of the
// game's call is the pad port (`0x3344D4`, 0 in both callers); the pad is port 0 here (`listNav`, `listConfirm`). `yesNo` draws the question in 3D letters, NO first (the cursor word 1, the answer NO) and answers
// 1 YES, 0 NO when the decision is made, else -1.
int yesNo(MenuKit& kit, std::uint32_t& step, std::int32_t& answer);

// A message centred at `y` in font 8 (`0x250788`, `0x258048(0xFB)`, `0x250458`), with the caller's three sites.
void centredText(MenuKit& kit, std::uint32_t text, int y, Site width, Site colour, Site draw);

// The sweeping line under a message (`0x2583F0`, two `0x258048(0xF3)`, `0x259920` drawn from `counter`, counted up a call), with the caller's four sites.
void sweepingLine(MenuKit& kit, std::int32_t& counter, Site gauge, Site colourA, Site colourB, Site line);

// The information line of an undecided YES / NO question: while the question's counter `asked` is below 0x79 and the cursor is on NO, the question's text `firstText` (the counter counts up); else the counter is
// set to 0x96 and the text is the cursor plus `cursorBase` (0 YES, 1 NO). The two sites are the two `0x251230` calls.
void questionLine(MenuKit& kit, std::uint32_t& asked, Site firstSite, std::uint32_t firstText, Site cursorSite, std::uint32_t cursorBase);

}  // namespace kamata::ui::menu::kit::ext::card
