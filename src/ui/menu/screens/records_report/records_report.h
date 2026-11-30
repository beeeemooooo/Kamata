#pragma once
// Screen 18, records and report (docs/behaviour/menus/records_report.md): `0x28B440`, the category ring over ten pages (the machine's stack table, in the order of the titles at 0x32E750: 0x287220 REPORT SUMMARY,
// 0x287AB0 HISTORY, 0x2896E8 GRAND PRIX, 0x289C40 DUEL, 0x28AD70 to 0x28AD80 TA:STANDARD, TA:EXTRA, TA:DUEL, 99 TRIAL and PAC-MAN, 0x28B338 EXIT). Ported (K8 U5, walks W17 to W20): the machine, the ring's drawing
// (`0x2861D8`) and every page but 99 TRIAL and PAC-MAN, which return `Unported` when the selection reaches them. The screen's own types are in records_report_internal.h.
#include <cstddef>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepRecordsReport(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
