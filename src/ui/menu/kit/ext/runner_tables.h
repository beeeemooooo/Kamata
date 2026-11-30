#pragma once
// The runner's lookups of the game's own tables (docs/status/k8/requests/u1b-runner-exe-tables.md): thin names over the kit's reader of the executable's image (`MenuKit::exeWord` and its siblings, backed by
// `kit::ext::exe::ExeReader`). A table of the game is never written in the source. Zero where no reader is wired: a row that needs the tables is then not proved.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::runner {

std::uint32_t tableWord(MenuKit& kit, std::uint32_t address);
std::int32_t tableHalf(MenuKit& kit, std::uint32_t address);   // signed, as the game's `lh`
float tableReal(MenuKit& kit, std::uint32_t address);

}  // namespace kamata::ui::menu::kit::ext::runner
