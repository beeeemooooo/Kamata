#pragma once
// D2009, the VS menu: one name for each of the game's words and bytes that the frame's files share (the rule pages, the dispatcher, the race hand-off and the helpers). The frame lane owns this file; the player lane
// names its own in `vs_player_words.h` and the player pages. The pool's accessors (`byteAt` and the others) are in `vs_machine.h`; the block's own state bytes (`kState`, `kStep`, `kBackdrop`) are named there.
#include <cstdint>

#include "ui/menu/kit/ext/vs_machine.h"

namespace kamata::ui::menu::kit::ext::vs {

// ---- The block's bytes the rule pages use (the game's address; `0x1E49820` is the block's first word) -------------------------------------------------------------------------------------------------------
// The halfword counters `0x2B1BF0` clears with the state's step: 0x1E4982C to 0x1E49836 (`kCountersFirst` to `kCountersLast`).
inline constexpr std::uint32_t kCountersFirst = 0x1E4982C, kCountersLast = 0x1E49836;
inline constexpr std::uint32_t kStripCounter = 0x1E4982E;    // the slot panel's slide counter (`0x2B1368`): a signed halfword, up to 0x36
inline constexpr std::uint32_t kPageCounter = 0x1E49830;     // the page's own counter (the slide in, the fade)
inline constexpr std::uint32_t kPageCounter2 = 0x1E49832;    // the page's second counter (the rule list's choice fade, the course page's time slide)
// The four arrow timers `0x2B12C8` steps: a timer counts up from 1 while its arrow is lit and resets after 10.
inline constexpr std::uint32_t kCardPanel = 0x1E49834;       // the card flow's second panel counter (kit/ext/card_load.h `panelB`; the first is `kPageCounter2`)
inline constexpr std::uint32_t kArrowTimerRight = 0x1E49838, kArrowTimerLeft = 0x1E49839, kArrowTimerUp = 0x1E4983A, kArrowTimerDown = 0x1E4983B;   // up and down: the car page's colour arrows
inline constexpr std::uint32_t kArrowTimersFirst = kArrowTimerRight, kArrowTimersLast = kArrowTimerDown;
inline constexpr std::uint32_t kRules = 0x1E4983C;           // the rule set VS01 chose: 1 is the car race's (the class rules), 0 the plain race
inline constexpr std::uint32_t kAnswer = 0x1E49840;          // the rule list's answer (`0x2B18C8`)
inline constexpr std::uint32_t kRuleListFirst = 0x1E49840, kRuleListLast = 0x1E49844;   // VS00 clears these defaults
// The rules' bytes: the plain race's (course with its direction, time of day, laps, the second row's choice) and the car race's (course, time, the computer cars' choice, the second row's choice).
inline constexpr std::uint32_t kPlainCourse = 0x1E49848, kPlainTime = 0x1E49849, kPlainLaps = 0x1E4984A, kPlainChoice = 0x1E4984B;
inline constexpr std::uint32_t kClassCourse = 0x1E4984C, kClassTime = 0x1E4984D, kClassOpponent = 0x1E4984E, kClassChoice = 0x1E4984F;

// ---- The players' areas: `0x1E49850 + 0x110 * player` (the profile the player races with) ---------------------------------------------------------------------------------------------------------------------
inline constexpr std::uint32_t kPlayerBytes = 0x1E49850, kPlayerStride = kPlayerRecordBytes;
// The area's first eight bytes: kNumber the driver's number ("NO%02d"); kPlayerFlag1 the record's car select choice; kPaint and kEmblem the car model load's last two arguments; kCar the chosen car (a row of
// the car table); kColourGroup the chosen colour set 0 to 2; kVariant the chosen engine (0 standard, 1 extra, 2 oval); kGearbox 0 AT, 1 MT.
namespace player_byte {
inline constexpr std::uint32_t kNumber = 0, kPlayerFlag1 = 1, kPaint = 2, kEmblem = 3, kCar = 4, kColourGroup = 5, kVariant = 6, kGearbox = 7;
}
// The area's offsets past them.
namespace area {
inline constexpr std::uint32_t kColours = 0x10;      // three colour sets of 0x40 bytes: four swatches of 0x10, red, green and blue words
inline constexpr std::uint32_t kColourSetBytes = 0x40, kSwatchBytes = 0x10;
inline constexpr std::uint32_t kName = 0xD0;         // the profile's name (16 characters, then a zero)
inline constexpr std::uint32_t kNameBytes = 0x11;
inline constexpr std::uint32_t kCars = 0xE4;         // the profile's car states (27 bytes, a car is owned above 1)
inline constexpr std::uint32_t kCarBytes = 0x1B;
inline constexpr std::uint32_t kColourSlot = 0xFF;   // the colour set the profile keeps
inline constexpr std::uint32_t kProfile = 0x100;     // 1 the default profile, 0 a profile read from a card
}  // namespace area
inline constexpr std::uint32_t kPlayerColours = kPlayerBytes + area::kColours;
// The word of the player's colour: `group` 0 to 2, `line` 0 to 3, `k` 0 to 2 (red, green, blue).
constexpr std::uint32_t playerColourAt(std::uint32_t player, std::uint32_t group, std::uint32_t line, std::uint32_t k) {
  return kPlayerColours + kPlayerStride * player + group * 0x40 + line * 0x10 + k * 4;
}
// Player 0's profile bytes by the game's address (player p's are `kPlayerStride * p` further).
inline constexpr std::uint32_t kProfileName = kPlayerBytes + area::kName;              // 0x1E49920
inline constexpr std::uint32_t kProfileBodyStart = kPlayerBytes + area::kCars;         // 0x1E49934
inline constexpr std::uint32_t kProfileColourSlot = kPlayerBytes + area::kColourSlot;  // 0x1E4994F
inline constexpr std::uint32_t kProfileFlag = kPlayerBytes + area::kProfile;           // 0x1E49950

// ---- Values ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
inline constexpr std::uint8_t kBackdropRules = 0x71, kBackdropPlayers = 0x42;   // the argument of `0x251230` on the rule pages and on the players' pages
// The backdrop's other arguments: VS01 shows 2 + the list's cursor; VS02 the course (the base plus the course's index; 0x30 for the car race's courses, 8 for the plain race's) and the time's information line
// (0x17 until it has waited long enough, then 0x18 + the time of day); VS03 the choice's page (0x1D minus the choice), the laps' (0x1B), the confirm row's (0x1E) and the opponents' (0x42 + the opponent).
inline constexpr std::uint8_t kBackdropListFirst = 2, kBackdropCourseClass = 0x30, kBackdropCoursePlain = 8, kBackdropTimeInfo = 0x17, kBackdropTimeFirst = 0x18;
inline constexpr std::uint8_t kBackdropChoiceBase = 0x1D, kBackdropLaps = 0x1B, kBackdropConfirm = 0x1E, kBackdropOpponentFirst = 0x42;
// The profile record's bytes the default profile sets to 2 (`0x2B36D8`): the first three bytes of the 27 after the name (0x1E49934), then 0x1E49940, 0x1E49941 and 0x1E49942.
inline constexpr std::uint32_t kProfileTwos[] = {kProfileBodyStart, kProfileBodyStart + 1, kProfileBodyStart + 2, kProfileBodyStart + 0xC, kProfileBodyStart + 0xD, kProfileBodyStart + 0xE};
// The loader's heap mark: a word the entry's first state copies and the loader moves. The heap is the loader's: a page stores `pointer_word::kLoaderHandle` (the walks compare it as set).
inline constexpr std::uint32_t kLoaderHeapMark = 0x335004;

// Every address a VS file asks `wordByAddress` for must be a word of the pool (a removal from a word list fails here, at build time, not at the walk).
constexpr bool poolHolds(std::uint32_t address) {
  for (const std::uint32_t held : kPoolAddresses)
    if (held == address) return true;
  return false;
}
static_assert(poolHolds(kLoaderHeapMark) && kFrameWordAddresses[frame_word::kHeapMark] == kLoaderHeapMark, "the loader's heap mark must be a frame word of the pool");

// ---- Accessors the pages share --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
inline std::int8_t signedByteAt(const Pool& pool, std::uint32_t address) { return static_cast<std::int8_t>(byteAt(pool, address)); }
inline std::int16_t signedHalfAt(const Pool& pool, std::uint32_t address) { return static_cast<std::int16_t>(halfAt(pool, address)); }

// The car race's rules (VS01 chose the second set).
inline bool classRules(const Pool& pool) { return byteAt(pool, kRules) == 1; }

// The rule pages' two arrows light up by the direction the pad moved: the left timer starts and the right one stops, or the other way round (the game stores the step's start, 1, and `0x2B12C8` counts on).
inline void lightArrow(Pool& pool, bool left) {
  setByte(pool, kArrowTimerLeft, left ? 1 : 0);
  setByte(pool, kArrowTimerRight, left ? 0 : 1);
}

}  // namespace kamata::ui::menu::kit::ext::vs
