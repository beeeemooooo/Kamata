#pragma once
// What the save step's files share (docs/behaviour/menus/memory_card.md): the game's globals of `0x2ADFD8` and its sub-steps, kept in the memory card screen's pool (screen 0x19 and the name entry's state 6 run the
// same machine and share these words, as the game's globals are shared), and the sub-steps' entry points.
#include <cstdint>

#include "ui/menu/kit/ext/card_library.h"
#include "ui/menu/kit/ext/card_menu.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::memory_card {

namespace card = kit::ext::card;

// The game's globals of the save step (RAM addresses, gp = 0x33A670), as the screen's pool. Only the first port is modelled (the port word `0x3344D4` is 0, the mode word `0x3344D0` is 1: the save mode, so the
// chosen file is `0x3141C8`). The globals the load screen also uses (the card record and the buffer, the wrappers' step words, the file choice's words, the line counter `0x335060`, the scene's turn) are the
// save step's own copies here: the two machines never run in the same visit.
struct Local {
  std::uint32_t initialised = 0;   // 1 once the globals that start nonzero in the data section (`busy` 3, `ticks` -1) are set, and the folder bit taken from the store
  std::uint32_t state = 0;         // 0x334560: the machine's state (docs/behaviour/menus/memory_card.md)
  std::uint32_t busy = 0;          // 0x334564: 0 the card is idle, 1 it is being polled, 2 a command is running, 3 it is no longer polled, 4 polled without changing this word
  std::int32_t ticks = 0;          // 0x334568: the tick counter (the list's easing, the spinner)
  std::int32_t remembered = 0;     // 0x33456C: the file the step starts from
  std::uint32_t step = 0;          // 0x334570: the sub-steps' step word
  std::uint32_t body = 0;          // 0x334574: 1 when the file list and the slots' scene are drawn
  std::uint32_t pollRetries = 0;   // 0x334578: the card poll `0x2AB268`
  std::uint32_t pollPhase = 0;     // 0x33457C
  std::uint32_t listRetries = 0;   // 0x334584: the listing `0x2AB420`
  std::uint32_t readRetries = 0;   // 0x334588: the read `0x2AB750`
  std::uint32_t readFlag = 0;      // 0x33458C
  std::uint32_t slotRetries = 0;   // 0x334594 (gp - 0x60DC): the slot save `0x2ABC18`
  std::uint32_t iconFile = 0;      // 0x334598 (gp - 0x60D8): the icon file being rewritten when the icon set changes
  std::uint32_t createAsked = 0;   // 0x3345C8: the create question's information-line counter
  std::uint32_t overwriteAsked = 0;   // 0x3345E0 (gp - 0x6090): the overwrite question's (state 6)
  std::uint32_t exitAsked = 0;     // 0x3345E4 (gp - 0x608C): "EXIT WITHOUT SAVING?"'s (state 0x11)
  std::uint32_t anotherConfirmed = 0;   // 0x3345D0 (gp - 0x60A0): state 0x10, the decision button was pressed
  std::uint32_t anotherRemoved = 0;     // 0x3345D4 (gp - 0x609C): state 0x10, the card answered "no card" once (a card put in after it is listed)
  std::int32_t answer = 0;         // 0x3345DC (gp - 0x6094): the card poll's last answer
  std::uint32_t createRetries = 0; // 0x334D00: the folder's creation
  std::int32_t memory = 0;         // 0x3344CC (a halfword): the chosen file at the last tick (a change restarts the tick counter)
  std::uint32_t dialogStep = 0;    // 0x3344D8: the YES / NO question `0x2AA908`
  std::int32_t dialogAnswer = 0;   // 0x334CF8 (gp - 0x5978)
  std::int32_t line = 0;           // 0x335060: the message's sweeping line counter
  std::int32_t selected = 0;       // 0x3141C8: the file the cursor is on (the save mode's)
  std::uint32_t angle = 0;         // the save slots' turn, bits of a float (gp - 0x6130)
  std::uint32_t folder = 0;        // the model's: the card has the game's folder (an empty folder is not something the store can say: D1642)
  card::Header header;             // 0x1E40840 (port 0)
  card::InfoState info;            // the info wrapper's words
  card::ReadState read;            // the read wrapper's words (`0x2A94B8`, `0x2A8BF8`)
  card::WriteState write;          // `0x2A9030`
  card::FolderState folderMaking;  // `0x2A9838`
  card::FileWriteState fileWrite;  // `0x2A95A0`
  card::UiState ui;                // `0x2A9AF8`
  card::PickState pick;            // `0x2AA668`
  card::Directory directory;       // the data file in the buffer `0x1E40E40`, as the screens read it
};

// One tick of `0x2ADFD8`: the game's return value (0 stay, 1 saved and done, 2 left without saving), or -1 when a branch that is not ported was reached (`unported` is set).
int machine(MenuKit& kit, Local& local, std::uint32_t stackRect, bool& unported);

// The sub-steps (memory_card_steps.cpp), each one of the game's functions; `unported` is set by a branch that is not ported.
void poll(MenuKit& kit, Local& local, bool& unported);         // `0x2AB268`, its answer in `local.answer`
void listing(MenuKit& kit, Local& local, bool& unported);      // `0x2AB420`, state 3
void createQuestion(MenuKit& kit, Local& local, bool& unported);   // `0x2AD388`, state 9
void creating(MenuKit& kit, Local& local, bool& unported);     // `0x2AD6A8`, state 10
void reading(MenuKit& kit, Local& local, bool& unported);      // `0x2AB750`, state 4
void choosing(MenuKit& kit, Local& local, bool& unported);     // `0x2ABB50`, state 5
void anotherCard(MenuKit& kit, Local& local, bool& unported);  // `0x2ADD58`, state 0x10
void saving(MenuKit& kit, Local& local, bool& unported);       // `0x2ABC18`, state 7

}  // namespace kamata::ui::menu::memory_card
