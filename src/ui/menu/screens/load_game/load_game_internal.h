#pragma once
// What the load screen's files share: the game's globals of the card menu (kept in the screen's pool), and the panel's entry points (docs/behaviour/menus/load_game.md).
#include <cstdint>

#include "ui/menu/kit/ext/card_library.h"
#include "ui/menu/kit/ext/card_menu.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::load_game {

namespace card = kit::ext::card;

// The game's globals of this screen (RAM addresses in the comments, gp = 0x33A670), as the screen's pool. The card record's header and the wrappers' step words are in `card::`'s structs. Only the first port
// is modelled: the game's port word `0x3344D4` and the player index `0x3344D0` are 0 in the load mode.
struct Local {
  std::uint32_t initialised = 0;     // 1 once the globals below that start nonzero in the game's data section (`busy` 3, `ticks` -1) have been set: the pool starts as zeros
  std::uint32_t state = 0;         // 0x3345F0: the machine's state (0 set-up, 1 first card query, 2 the listing, 3 the read, 4 the file choice, 0xC load complete; 5 to 0xB and 0xD are the questions and errors)
  std::uint32_t busy = 0;            // 0x3345F4: 0 the card is idle, 1 it is being polled (info), 2 a command is running, 3 it is no longer polled
  std::int32_t ticks = 0;            // 0x3345F8: the panel's tick counter (the fade-ins and the cursor's easing)
  std::uint32_t body = 0;            // 0x334608: 1 when the panel draws the file list
  std::uint32_t shown = 0;           // 0x334609: the panel's first-read flag
  std::uint32_t listStep = 0;        // 0x33460C: the step word of the listing (`0x2AED90`) and the read (`0x2AF158`)
  std::int32_t answer = 0;           // 0x334650: the last answer of the card poll `0x2AEC30`
  std::int32_t line = 0;             // 0x335060: the message's line counter (the sweeping line of "LOAD COMPLETE")
  std::uint32_t panelA = 0;          // 0x1E49832: the panel's counter, 0 to 0x24
  std::uint32_t panelB = 0;          // 0x1E49834
  std::int32_t remembered = 0;       // 0x334600: the choice the screen starts from
  std::int32_t memory = 0;           // 0x3344C8: the choice at the last tick (a change restarts the tick counter)
  std::int32_t selected = 0;         // 0x3141C0: the file the cursor is on
  std::uint32_t cardPhase = 0;       // 0x334614: the card poll's phase
  std::uint32_t cardRetries = 0;     // 0x334610
  card::UiState ui;                  // 0x3344DC: the card UI's resource loader `0x2A9AF8` (and the section reader's recorded wait)
  card::PickState pick;              // 0x334518, 0x33451C: the file choice `0x2AA668`
  std::uint32_t dialogStep = 0;      // 0x3344D8: the YES / NO question `0x2AA908` (state 10)
  std::int32_t dialogAnswer = 0;     // 0x334CF8
  std::uint32_t exitAsked = 0;       // 0x334654: state 10's information-line counter
  std::uint32_t listPolls = 0;       // 0x334618
  std::uint32_t readRetries = 0;     // 0x334620
  std::uint32_t readFlag = 0;        // 0x334624
  std::uint32_t angle = 0;           // the save-slot scene's turn, bits of a float (gp - 0x6130)
  card::Header header;               // 0x1E40840 (port 0)
  card::InfoState info;              // the info wrapper
  card::ReadState read;              // the read wrapper
  card::Directory directory;         // the data file in the buffer `0x1E40E40`, as the screens read it
};

// The two ways the panel can be filled in (`0x2AFEE0`'s parameter): the full-screen fill is drawn when the state asks for it.
void drawPanel(MenuKit& kit, Local& local, bool fill);

}  // namespace kamata::ui::menu::load_game
