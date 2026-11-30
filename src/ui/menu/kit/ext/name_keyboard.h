#pragma once
// The name entry's keyboard (docs/behaviour/menus/new_entry_names.md, factory.md): one tick of the keyboard `0x285178` for the team name or the driver name, and the header over it `0x2843D8`. The New Entry screen
// (0x13, states 1 and 2) and the factory (0x16, states 1 and 2) run the same functions, so they are the kit's. Free functions over `MenuKit&` in the kit's `ext/`; the cursor is the caller's (the game keeps it in
// three globals, 0x3341E4 to 0x3341EC, which both screens leave at zero whenever a name is accepted or the page is left by Back).
#include <array>
#include <cstdint>

#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::name_entry {

// The keyboard's cursor: the column (14 is the control column BS / OK / EXIT), the row and the page offset (0 to 4).
struct Cursor {
  std::uint32_t column;   // 0x3341E4
  std::uint32_t row;      // 0x3341E8
  std::uint32_t page;     // 0x3341EC
};

// What a name page keeps outside the menu block: the keyboard's cursor and the two names as they were when the page was entered (restored on Back). Both screens' pools are this struct (the backups' addresses differ:
// 0x1D6ACA0 and 0x1D6ACB8 for the New Entry screen, 0x1D6ACD8 and 0x1D6ACF0 for the factory). Zero is the state the game starts in.
struct EntryPool {
  Cursor cursor;
  std::array<std::uint8_t, 24> teamBackup;
  std::array<std::uint8_t, 24> driverBackup;
};
static_assert(fitsPool<EntryPool>);

enum class NameKind { Team, Driver };
enum class KeyResult { Typing, Accepted, Back };   // what a tick of the keyboard returns

// The counter's value when the driver page starts (after the team name is accepted), and the texts of the two pages' labels (the confirm page of the New Entry screen reads them too).
inline constexpr std::uint32_t kDriverPageCounter = 0x14;
inline constexpr std::uint32_t kTeamLabel = 0x32E610, kDriverLabel = 0x32E620;

// 0x285178: one tick of the keyboard: the cursor, the keys, the cues, the name in the record and the keyboard's drawing `0x284090`. The block's word `0x1E30820` is the count of characters typed this visit: the caller
// sets it to 0 when the page starts. Needs the executable's tables (the key grid).
KeyResult runKeyboard(MenuKit& kit, Cursor& cursor, NameKind which, const exe::ExeTables& tables);

// 0x2843D8: the header over the keyboard: the page's title, the label, the name in 3D letters (and, for the driver page, the team name below), then the backdrop `0x284EE8`. `team` is the game's test of the block's
// state word at the call (the page is the team's when it is 1), which the caller reads then: the factory's state 1 calls it once more with the word at 0 after its fade out.
void drawHeader(MenuKit& kit, bool team);

}  // namespace kamata::ui::menu::kit::ext::name_entry
