#pragma once
// Screen 1B, the mode runner of the Grand Prix (docs/behaviour/menus/runner_grand_prix.md): `0x2824B0`. Its state word `0x1E30804` picks the sub-screen: 0 and 1 the class and round, 2 the car select, 3 and
// 4 the course card; from 5 the game's Now Loading, which in Kamata is the flow's loading screen: the runner ends there with a typed `RaceStart` result.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// The words of `MenuResult::payload` of the `RaceStart` result this runner returns on the tick its state word becomes 5 (and on every later tick it is asked to step, which the flow does not do).
// `code` is 5 (the Grand Prix runner's group).
namespace race_start {
inline constexpr std::size_t kCourse = 0;       // 0x1DBFCF8: the course's index (the course letter is 'A' + it)
inline constexpr std::size_t kTimeOfDay = 1;    // 0x1DBFCFC: 0 day, 1 evening, 2 night
inline constexpr std::size_t kClass = 2;        // 0x1DBFCEC = the record's class `0x1E2D14A` (the game's "GP level")
inline constexpr std::size_t kRound = 3;        // the record's round `0x1E2D14E` (the game's "gp_no" is set by the loader from it)
inline constexpr std::size_t kLaps = 4;         // 0x1DBFD0C: the class's lap count, from the table at 0x305518
inline constexpr std::size_t kReverse = 5;      // 0x1DBFCF0: 1 when the class is 3 (the course is run backwards)
inline constexpr std::size_t kCar = 6;          // the record's selected car (`selected_car`), chosen by the car select
inline constexpr std::size_t kPoints = 7;       // 0x1E2D1E3, the record's `points_to_unlock` (slot offset 0x83), which state 6 copies into 0x1DBFDBC for the race's set-up
// K8 U6 (additive): what the other runners add. The Grand Prix leaves both at 0.
inline constexpr std::size_t kMode = 8;      // 0x1DBFCE0: the mode (0 Grand Prix, 1 Duel, 2 Time Attack ... the runner's row)
inline constexpr std::size_t kVariant = 9;   // the mode's variant: the record's mode half `0x1E2D14C` (Duel: 2 is the royal; Time Attack: the class)
// Playtest 3 (docs/status/k8/playtest-3-loading.md): the course card's music choice, `0x1DC0040` (the track's index, a signed word: -1 none), which the race's set-up `0x213D58` copies to `0x1DC0B74` (the
// race's `trackChoice`: stream id 6 + it). The Grand Prix's card writes it; a runner without the card leaves 0.
inline constexpr std::size_t kTrack = 10;
}  // namespace race_start

MenuResult stepRunnerGrandPrix(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
