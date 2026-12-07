#pragma once
// What the player pages' files share (vs_player_profile.cpp, vs_player_car*.cpp, vs_player_engine.cpp, vs_player_gearbox.cpp, vs_player_panels.cpp): the player's area of the VS block, the block's bytes the pages
// name, the pool's words and the drawing pieces the pages repeat. Private to the kit's VS player files (docs/behaviour/menus/vs_state_04.md section 2).
#include <cstdint>

#include "core/contract.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/vs_machine.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::vs {

// ---- The player's area: 0x1E49850 + 0x110 * player (its bytes are named in `vs_names.h`: `player_byte`, `area`) ----------------------------------------------------------------------------------------------
inline constexpr std::uint32_t kCarRows = 27;          // the car table's rows
inline constexpr std::uint32_t kClassCars = 0x12;      // the rows 0 to 17 are three cars of six classes, the rows 18 on the special cars

inline bool classCar(std::int32_t row) { return row < static_cast<std::int32_t>(kClassCars); }   // three cars of a class (painted, a colour set, two engines)

constexpr std::uint32_t areaAddress(std::uint32_t player, std::uint32_t offset) { return kPlayerBytes + kPlayerStride * player + offset; }
inline std::int8_t areaByte(const Pool& pool, std::uint32_t player, std::uint32_t offset) { return static_cast<std::int8_t>(byteAt(pool, areaAddress(player, offset))); }
inline void setAreaByte(Pool& pool, std::uint32_t player, std::uint32_t offset, std::int32_t value) { setByte(pool, areaAddress(player, offset), static_cast<std::uint8_t>(value)); }
// Whether the profile owns the car table's `row` (its state byte above 1).
inline bool ownsCar(const Pool& pool, std::uint32_t player, std::int32_t row) { return areaByte(pool, player, area::kCars + static_cast<std::uint32_t>(row)) > 1; }

// ---- The page counter (`vs_names.h`'s `kPageCounter`) -----------------------------------------------------------------------------------------------------------------------------------------------------------
inline std::int16_t counter(const Pool& pool) { return signedHalfAt(pool, kPageCounter); }
inline void setCounter(Pool& pool, std::int32_t value) { setHalf(pool, kPageCounter, static_cast<std::uint16_t>(value)); }
// The tail of every page: the counter counts up to `limit` (`limit` < 0: no limit, the gearbox page's).
inline void stepCounter(Pool& pool, std::int32_t limit) {
  std::int32_t next = counter(pool) + 1;
  if (limit >= 0 && next > limit) next = limit;
  setCounter(pool, next);
}
inline void setBlockByte(Pool& pool, std::uint32_t address, std::int32_t value) { setByte(pool, address, static_cast<std::uint8_t>(value)); }
inline std::int32_t signedWord(Pool& pool, std::size_t index) { return static_cast<std::int32_t>(playerWord(pool, index)); }

// A car the pages hold, a row of the car table (0 to 26): the game indexes its tables with it unchecked, so any other value is a broken contract (the pages and the profile write only rows).
inline std::int32_t checkedCarRow(std::int32_t row) {
  if (row < 0 || row >= static_cast<std::int32_t>(kCarRows)) core::contractViolation("a VS player page holds a car outside the car table's 27 rows");
  return row;
}
// The player's chosen car (the area's byte) and the car page's carousel car (`player_word::kCar`).
inline std::int32_t checkedCar(const Pool& pool, std::uint32_t player) { return checkedCarRow(areaByte(pool, player, player_byte::kCar)); }
inline std::int32_t carouselCar(Pool& pool) { return checkedCarRow(signedWord(pool, player_word::kCar)); }

// The handler's return with the next state (`kNextState`), the player's own (player 0) or player 1's.
inline Handler nextState(Pool& pool, std::uint32_t player, std::int32_t first, std::int32_t second) {
  setBlockByte(pool, kNextState, player == 0 ? first : second);
  return kNext;
}

// ---- Drawing pieces the pages repeat ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// `0x2D2C40`: the float's integer part.
inline int truncated(float v) { return static_cast<int>(v); }

// (A colour entry's fade-in, `FadeSites` and `fadeIn`, is draw_primitives.h's: the card panel draws the same.)

// The arrows' colour: 0xF0 while the arrow's timer runs (its byte above 0), else 0xF5.
inline int arrowColour(const Pool& pool, std::uint32_t timer) { return signedByteAt(pool, timer) > 0 ? 0xF0 : 0xF5; }

// A text the game copies into its shared buffer from an instruction's 16-bit immediate (`addiu v0, zero, c` then `sb v0, buffer`): the character read from the executable at the instruction's address.
std::uint32_t immediateCharacter(MenuKit& kit, std::uint32_t instruction);
// A number the game writes into its shared buffer as one digit (`'0' + n`, `'1' + player`), as a text of the frame.
std::uint32_t digitText(MenuKit& kit, std::int32_t digit);

// `0x2B15D0(player)` / `0x2B15F0(car)`: the car's heading, "<name> (<kind>)", in font 2 at the top left, and the line under it, both timed from the page's counter.
void drawCarHeading(MenuKit& kit, const Pool& pool, std::int32_t car);
// `0x2B1790(car)`: the car's three bars (the executable's three ratings of the car, ten pixels a point) beside the panel's sprite 0x1D. Each bar is a fill of a rectangle on 0x2B1790's stack frame, whose
// address the caller names (`kBarsFrame*`: the fill's first argument is compared).
void drawCarBars(MenuKit& kit, std::int32_t car, std::uint32_t frame);
// 0x2B1790's stack pointer under each page: the dispatcher `0x24EF48` runs at 0x1FFFF30 (the load screen's panel `0x2AFEE0` at 0x1FFFE40 under `0x2B03A8`'s frame of 0x80 and its own of 0x70, observed), then
// `0x2B2088` (0x70), the state's trampoline (0x10), the page (car 0xD0, engine 0xE0, gearbox 0xF0) and 0x2B1790 (0x60). [derived from the frame sizes; a VS trace confirms them]
inline constexpr std::uint32_t kBarsFrameCar = 0x1FFFD80, kBarsFrameEngine = 0x1FFFD70, kBarsFrameGearbox = 0x1FFFD60;

}  // namespace kamata::ui::menu::kit::ext::vs
