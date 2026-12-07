#pragma once
// What a race's results push into the career when the player decides: the history entry (`0x28B990(kind, code, result, detail)`) and the award (`0x251240(kind, a, b, c)`). Each makes the call the oracle logs
// (a `race::helper` at the caller's site) and does what the game's function does to the record. A free function over `MenuKit&`, in the kit's `ext/` with the other race-side helpers.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::race {

// The history entry's kinds, the race mode's word: the Grand Prix, the Duel, the Time Attack, the Free Run, the 99 Trial and Eat It.
inline constexpr std::uint32_t kHistoryKindGrandPrix = 0, kHistoryKindDuel = 1, kHistoryKindTimeAttack = 2, kHistoryKindFreeRun = 3, kHistoryKindTrial99 = 4, kHistoryKindEatIt = 5;

// 0x27FC88: the best lap of the race (the smallest of its laps' times, 599999 at most); the host lends the lap times.
std::int32_t bestLap(const RaceFacts& race);

// The call as the game makes it from `site`: the helper call the oracle logs, then the best lap.
std::int32_t bestLapCall(MenuKit& kit, Site site);

// 0x28B990: the history entry. The car byte is the game's table's by the record's selected car; the time word depends on the race's kind (`career::history_time_word`). The 99 trial (kind 4) stores the best lap, which
// the game's routine asks `0x27FC88` for at 0x28BA1C: that nested call is made here too.
void pushHistory(MenuKit& kit, Site site, std::uint32_t kind, std::uint32_t code, std::uint32_t result, std::uint32_t detail);

// The same with the race mode word named by the caller (the pause's retire page holds its own copy of the word: `raceMode` is what `career::history_time_word` is given).
void pushHistoryOfMode(MenuKit& kit, Site site, std::uint32_t raceMode, std::uint32_t kind, std::uint32_t code, std::uint32_t result, std::uint32_t detail);

// 0x251240: an award, raised in the record's event log.
void raiseAward(MenuKit& kit, Site site, std::int32_t kind, std::int32_t a, std::int32_t b, std::int32_t c);

// 0x273FA8: the points (chances) a result takes off the countdown to the next unlock (`career::take_points_to_unlock`).
void takePoints(MenuKit& kit, Site site, std::int32_t taken);

}  // namespace kamata::ui::menu::kit::ext::race
