#pragma once
// Screen S-COURSE, the course card of the Grand Prix runner (docs/behaviour/menus/select_course.md): the runner's states 3 and 4, `0x266490` (the card's control) and `0x265CA0` (its drawing), with the course's
// information `0x27DCC8`, the camera `0x27E0B8`, the music choice `0x24EA68` and its caption `0x24E5C0`. The runner (screens/runner_grand_prix) owns the state word and calls `enterSelectCourse` once, then
// `stepSelectCourse` each tick; the card says it is finished through `selectCourseFinished`, and the runner moves its state word on.
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// What the runner hands over when it enters the card (the loading block's words `0x1DBFCE0` to `0x1DBFD14` the runner computed from the record's class and round).
struct SelectCourseArgs {
  std::uint32_t mode = 0;           // 0x1DBFCE0: 0 for the Grand Prix; the caption row and the card's variants follow it (1 to 6 belong to the other runners)
  std::uint32_t course = 0;         // 0x1DBFCF8: the course's index
  std::uint32_t timeOfDay = 0;      // 0x1DBFCFC: 0 day, 1 evening, 2 night
  std::uint32_t classId = 0;        // 0x1DBFCEC
  std::uint32_t reverse = 0;        // 0x1DBFCF0: 1 when the class is 3 (the course runs backwards)
  std::uint32_t skipSite = 0x282714;  // the runner's call of `0x266490` plus 8 (the skip cue is a tail call that keeps it): the Grand Prix runner's by default
};

// Writes the hand-over into the sub-screen's pool and clears its own state.
void enterSelectCourse(MenuKit& kit, std::size_t row, const SelectCourseArgs& args);

// True from the tick the card's fade out ends and the card has stopped the music: the runner then moves to state 5. Cleared by the next step.
bool selectCourseFinished(const MenuState& state, std::size_t row);

// The music the card chose (the sound library's entry of the track less 6, the race's `trackChoice`; -1 for none, ALL or no choice made yet), as its last tick left it: the card's output to `RaceStart`, not the game's word `0x1DC0040` (`host::MusicWord`, which a load puts it in).
std::int32_t selectCourseTrack(const MenuState& state, std::size_t row);

// The registry's step: one tick of the card (control, then drawing).
MenuResult stepSelectCourse(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
