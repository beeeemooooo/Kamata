#pragma once
// The runner's lookups of the game's own tables (docs/status/k8/requests/u1b-runner-exe-tables.md): thin names over the kit's reader of the executable's image (`MenuKit::exeWord` and its siblings, backed by
// `kit::ext::exe::ExeReader`). A table of the game is never written in the source. Zero where no reader is wired: a row that needs the tables is then not proved.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::runner {

std::uint32_t tableWord(MenuKit& kit, std::uint32_t address);
std::int32_t tableHalf(MenuKit& kit, std::uint32_t address);   // signed, as the game's `lh`
float tableReal(MenuKit& kit, std::uint32_t address);

// The Grand Prix's tables (D1949 8, one home for the runner, the car select and the class and round list): the course of (class row, round), its time of day (four words a class row, class rows of 0x10 bytes),
// and the class's laps (a word a class). The class row is the class, except past the fourth milestone where the classes 1 to 3 share row 6 (`runner_grand_prix.cpp`).
inline constexpr std::uint32_t kCourseByRound = 0x305368, kTimeByRound = 0x3053D8, kLapsByClass = 0x305518;

}  // namespace kamata::ui::menu::kit::ext::runner
