#pragma once
// The card menu's load machine `0x2B03A8(slot)` (docs/behaviour/menus/load_game.md, vs_state_04.md): the load screen (screen 0C, slot 0) and the VS players' LOAD (VS04 slot 1, VS08 slot 2) call it. The game keeps
// one set of globals for it whoever calls it, so the port keeps one state too: `Local`, in the load screen's registry row's pool (`kPoolScreen`); the two callers never run at the same time.
//
// Slot 0 is the load mode: card port 0, the chosen file becomes the career record. Slots 1 and 2 are the other mode (`0x335064` set): card port 0 or 1, the chosen file becomes that player's VS profile, and the
// panel is the VS slot panel. What the other mode does to the VS machine's own words is the caller's (`Caller`), so this machine knows nothing of the VS block.
#include <array>
#include <cstdint>

#include "career/record.h"
#include "ui/menu/kit/ext/card_library.h"
#include "ui/menu/kit/ext/card_menu.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::card_load {

namespace card = kit::ext::card;

// The registry row whose pool holds the machine's state.
inline constexpr const char* kPoolScreen = "load_game";

// The game's globals of the machine (RAM addresses in the comments, gp = 0x33A670), as the pool. The card record's header and the wrappers' step words are in `card::`'s structs. The globals the game indexes by
// the card's port (`0x3344D4`) are arrays of two; the player index `0x3344D0` that the game adds to some of them is always 0.
struct Local {
  std::uint32_t port = 0;            // 0x3344D4: the card's port (and the pad that drives the choice)
  std::uint32_t otherMode = 0;       // 0x335064: 1 for the VS players' load (the VS machine's frame word too: the caller copies it out)
  std::uint32_t initialised = 0;     // 1 once the globals below that start nonzero in the game's data section (`busy` 3, `ticks` -1) have been set: the pool starts as zeros
  std::uint32_t state = 0;           // 0x3345F0: the machine's state (0 set-up, 1 first card query, 2 the listing, 3 the read, 4 the file choice, 0xC load complete; 5 to 0xB and 0xD are the questions and errors)
  std::uint32_t busy = 0;            // 0x3345F4: 0 the card is idle, 1 it is being polled (info), 2 a command is running, 3 it is no longer polled
  std::int32_t ticks = 0;            // 0x3345F8: the panel's tick counter (the fade-ins and the cursor's easing)
  std::uint32_t body = 0;            // 0x334608: 1 when the panel draws the file list
  std::uint32_t shown = 0;           // 0x334609: the panel's first-read flag
  std::uint32_t listStep = 0;        // 0x33460C: the step word of the listing (`0x2AED90`) and the read (`0x2AF158`)
  std::int32_t answer = 0;           // 0x334650: the last answer of the card poll `0x2AEC30`
  std::int32_t line = 0;             // 0x335060: the message's line counter (the sweeping line of "LOAD COMPLETE")
  std::uint32_t panelA = 0;          // 0x1E49832: the panel's counter, 0 to 0x24 (a halfword of the VS block: the VS caller copies it in and out)
  std::uint32_t panelB = 0;          // 0x1E49834 (likewise)
  std::array<std::int32_t, 2> remembered{};   // 0x334600 + 4 port: the choice the screen starts from
  std::array<std::int32_t, 2> memory{};       // 0x3344C8 + 2 port (halfwords): the choice at the last tick (a change restarts the tick counter)
  std::array<std::int32_t, 2> selected{};     // 0x3141C0 + 4 port: the file the cursor is on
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
  std::array<card::Header, 2> header{};   // 0x1E40840 + 0x300 port: the card records
  card::InfoState info;              // the info wrapper
  card::ReadState read;              // the read wrapper
  card::Directory directory;         // the data file in the buffer `0x1E40E40` (one for both ports), as the screens read it
};

// Who calls the machine. `slot` is the game's argument. The other mode's two pieces that are the VS machine's (null for the load screen): the chosen file taken as the player's profile (`0x2B0F38(port, slot)`)
// and the VS slot panel's title strip at the top of the panel (`0x2B1368`).
struct Caller {
  std::uint32_t slot = 0;
  void (*takeProfile)(MenuKit& kit, std::uint32_t port, const career::Record& record) = nullptr;
  void (*titleStrip)(MenuKit& kit) = nullptr;
};

// One tick of the machine. The result is the game's return value (1: loaded, 2: cancelled, 0 otherwise); `unported` is set for a branch that is not ported (the card's errors, states 5 to 8 and 0xD).
int machine(MenuKit& kit, Local& local, const Caller& caller, bool& unported);

}  // namespace kamata::ui::menu::kit::ext::card_load
