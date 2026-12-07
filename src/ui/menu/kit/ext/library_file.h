#pragma once
// The library's file loader as the machines use it (`0x222258(file)` and its poll `0x222430`): the car pages, the course data and the VS menu's course loader read their files through it, one poll a call.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext {

// One call of `0x222258(file)`: the first call of a read notes the file (in `pendingFile`, the word 0x334E1C, for the machines that keep it; null for the ones that never ask `0x222430` about it) and polls it; a later
// call polls it again. The poll is the services' (`LoaderFn::FileLoad`): done when it answers 1. True while the file is still being read; `pending` counts the calls of the read (the word 0x333B78).
bool libraryFile(MenuKit& kit, std::uint32_t& pending, std::uint32_t* pendingFile, std::uint32_t file);

}  // namespace kamata::ui::menu::kit::ext
