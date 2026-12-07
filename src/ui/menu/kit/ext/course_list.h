#pragma once
// K8 U6: the course and time-of-day pages of the free-run and time-attack runners (docs/behaviour/menus/course_list.md): the list of the courses the record has unlocked (`0x279D10` its control, `0x2796C8` the track
// length, `0x277D60` its drawing with the row drawer `0x276AB8` and the clip packet `0x277778`) and the time-of-day choice (`0x279FA0` control, `0x2797B0` drawing). Free functions over `MenuKit&`; the runner owns the
// state word (`0x1E30804`) and the race words these pages write, which it keeps in `CourseWords`. The row drawer's and the time page's call sites are the disassembly's in address order, taken along the path the code
// follows: not proved by a trace (the layout is laid out by the compiler, not by the source's order).
#include <array>
#include <cstdint>

#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::course_list {

// The race words the pages write (`0x1DBFCF0`, `0x1DBFCF8`, `0x1DBFCFC`).
struct CourseWords {
  std::uint32_t reverse = 0;
  std::uint32_t course = 0;
  std::uint32_t timeOfDay = 0;
};

// The courses the record has unlocked, in order (the game's stack list of 14 words, zero where unused): the course list's and the rankings' one list (the flags `0x1E2D1A8`, 14 bytes).
std::array<int, 16> unlockedCourses(const runner::SlotBytes& slot);

// 0x279D10(mode): the control of the course list. `mode` is the runner's mode word (`0x1DBFCE0`: 2 time attack, 3 free run).
void courseListControl(MenuKit& kit, std::uint32_t mode, CourseWords& words);
// 0x2796C8: the selected course's length as text.
void courseLengthText(MenuKit& kit);
// 0x277D60: the list and its pictures (calls 0x277778, 0x276AB8 seven times and 0x277860).
void courseListDraw(MenuKit& kit);
// 0x279FA0(mode): the control of the time-of-day choice.
void timeOfDayControl(MenuKit& kit, std::uint32_t mode, CourseWords& words);
// 0x2797B0: the time-of-day page.
void timeOfDayDraw(MenuKit& kit, const CourseWords& words);

}  // namespace kamata::ui::menu::kit::ext::course_list
