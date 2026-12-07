#pragma once
// The pieces the race-side results pages share (K8 U6, D1947 2): `0x26A990(1, class)`, the class line in its box; `0x26AAC0(ids, texts)`, the choice list with its cursor; `0x26AE20(1)`, the YES / NO confirm; and
// `0x277860(course, -1, -1, -1, -1)`, the results' backdrop (the scan lines, the course's picture and the wash: the same function the mode pages' `coursePictures` ports, called with the other four arguments
// negative). Free functions over `MenuKit&`, in the kit's `ext/` with the other race-side helpers; the Grand Prix round's page, the standings, the Free Run's, the duel's, the Eat It's, the Time Attack's, the 99 trial's
// and the two-player results call them. Walks W9, W9c, W16, W25 and their siblings prove the calls.
#include <array>
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::results {

// `0x26A990(1, class)`: the class line in its box. The box's last line is drawn from the caller's code: `lineSite` is the call's site there (the Grand Prix round's is 0x26B684, the Free Run's 0x2707AC; every caller
// names its own).
void classBox(MenuKit& kit, std::int32_t classWord, Site lineSite);

// `0x26AAC0(ids, texts)`: the choice list with its cursor (ids: the selection values, -1 for an item that cannot be picked; texts: the text words).
void choiceList(MenuKit& kit, const std::array<std::int32_t, 4>& ids, const std::array<std::uint32_t, 4>& texts);

// `0x277860(course, -1, -1, -1, -1)`: the scan lines over the page, the course's picture and the wash (the results' backdrop). One port with the mode pages' `coursePictures` (course_pictures.h).
void resultsBackdrop(MenuKit& kit, std::int32_t course);

// `0x26AE20(1)`, the YES / NO confirm, shared by the race-side results: the question, YES and NO with the cursor on the choice (the selection word picks it), the scan lines and the wash over the page.
// `tailSite` is the return address of the caller's call (the function ends in a tail call).
void confirmBox(MenuKit& kit, Site tailSite);

}  // namespace kamata::ui::menu::kit::ext::results
