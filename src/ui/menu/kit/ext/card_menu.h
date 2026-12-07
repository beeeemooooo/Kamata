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

// `0x2A9AF8`: the card UI's two resource loads (the file icons' pack and the model's textures), the section reader's wait, then the card records set up (`0x2A93D8`: the records of ports 0 and 1, the data buffer
// cleared). 1 when it is done. In the other mode (`0x335064` set, the VS players' load) the resources are the VS menu's, already loaded: the records are set up and it is done at once. The save step keeps port 0's
// record only (it never reads port 1): its form takes the one header.
int cardUi(MenuKit& kit, UiState& state, Header& port0, Header& port1, Directory& directory, bool otherMode);
int cardUi(MenuKit& kit, UiState& state, Header& header, Directory& directory);

// The file choice's call: `ticks` and `mode` (0 load, 1 save) are `0x2AA668`'s arguments; `port` is the card's port (`0x3344D4`), whose pad drives the choice; `otherMode` is the VS players' load (`0x335064` set):
// LOAD and CANCEL drawn under the list and chosen left and right, LOAD taking the file, CANCEL leaving as the cancel button does.
struct PickCall {
  int ticks = 0;
  int mode = 0;
  int port = 0;
  bool otherMode = false;
};
// `0x2AA668(ticks, mode)`: the choice among the three files. -1 the file is taken, -2 the cancel button was pressed, 0 otherwise (after 16 ticks the cursor moves, the information line follows it and the chosen file is
// written to `selected`).
int pickFile(MenuKit& kit, PickState& state, const Header& header, const PickCall& call, std::int32_t& selected);

// `0x2A9E50(ticks)`: the list of the three files with the cursor, the easing bar and the chosen file's details (the load and save layout); in the other mode (the VS players' load) three rows of the file's
// number, its name and its distance, the chosen one with its bar and cursor.
void drawFileList(MenuKit& kit, const Header& header, const Directory& directory, std::int32_t selected, std::int32_t ticks, bool otherMode);

// `0x2AAA60`: the three save slots turning, a scene request (kind SaveSlots) with the words that say which is chosen, which hold a career, the turn and `ticks`. `site` is the caller's; `angle` is the turn
// (`gp - 0x6130`, the bits of a float the game shares between its callers).
void saveSlotsScene(MenuKit& kit, Site site, const Header& header, const Directory& directory, std::int32_t selected, std::int32_t ticks, std::uint32_t& angle);

// The YES / NO question `0x2AA908(0, port)` and the three pieces of text the card screens draw round it (shared by the save step's questions and the load screen's). The game keeps one copy of the function's two
// words, `step` (`0x3344D8`) and `answer` (`0x334CF8`), for both callers; the port keeps one copy per screen's pool, which is harmless because the step goes back to 0 on every decision. `port` is the game's second
// argument, the pad port (`0x3344D4`: 0 for the save step and the load screen, the card's port for the VS players). `yesNo` draws the question in 3D letters, NO first (the cursor word 1, the answer NO) and
// answers 1 YES, 0 NO when the decision is made, else -1.
int yesNo(MenuKit& kit, std::uint32_t& step, std::int32_t& answer, int port);

// A message centred at `y` in font 8 (`0x250788`, `0x258048(0xFB)`, `0x250458`), with the caller's three sites.
void centredText(MenuKit& kit, std::uint32_t text, int y, Site width, Site colour, Site draw);

// The sweeping line under a message (`0x2583F0`, two `0x258048(0xF3)`, `0x259920` drawn from `counter`, counted up a call), with the caller's four sites.
void sweepingLine(MenuKit& kit, std::int32_t& counter, Site gauge, Site colourA, Site colourB, Site line);

// The information line of an undecided YES / NO question: while the question's counter `asked` is below 0x79 and the cursor is on NO, the question's text `firstText` (the counter counts up); else the counter is
// set to 0x96 and the text is the cursor plus `cursorBase` (0 YES, 1 NO). The two sites are the two `0x251230` calls.
void questionLine(MenuKit& kit, std::uint32_t& asked, Site firstSite, std::uint32_t firstText, Site cursorSite, std::uint32_t cursorBase);

}  // namespace kamata::ui::menu::kit::ext::card
