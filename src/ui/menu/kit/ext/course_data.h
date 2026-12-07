#pragma once
// `0x27DA68(course)`, the course's data, as the machines that show a course (the car pages, the VS menu's state 4) call it: one step a call, true when it is done. The loader's steps read the course's file through
// the library's file loader `0x222258` (one poll a call) and set the loader's pointer words in the menu block; the last one reads the course's resource.
#include <cstdint>

#include "ui/menu/kit/ext/library_file.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext {

// The game's words the loader keeps: the step of `0x27DA68` (gp - 0x6550) and the library loader's pending count and file (0x333B78, 0x334E1C).
struct CourseDataWords {
  std::uint32_t& step;
  std::uint32_t& pending;
  std::uint32_t* pendingFile = nullptr;   // the library loader's pending file (0x334E1C): only the machines that ask `0x222430` about it keep it
  std::uint32_t* heapMark = nullptr;   // the loader's heap mark (0x335004), for a machine that keeps it as a word: step 4 moves it (stored as `kLoaderHandle`, the heap is the loader's)
};

// One call of `0x27DA68`. `mode` is the hub's mode word (0x1DBFCE0) and decides which resource the last step reads (the record's class for mode 0).
bool courseDataStep(MenuKit& kit, CourseDataWords words, std::uint32_t mode, std::uint32_t course, std::uint32_t reverse);

}  // namespace kamata::ui::menu::kit::ext
