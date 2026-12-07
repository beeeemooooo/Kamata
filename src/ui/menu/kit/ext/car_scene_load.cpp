#include "ui/menu/kit/ext/car_scene_load.h"

#include "ui/menu/kit/ext/resource_load.h"

namespace kamata::ui::menu {

namespace {

// The sites of the two loads inside 0x28BED8 (the jal's address plus 8) and the scene's entries.
constexpr Site kSceneEntryA = 0x28BF10, kSceneEntryB = 0x28BF60;
constexpr int kSceneFirstEntry = kCarSceneEntry, kSceneSecondEntry = kCarSceneSecondEntry, kSceneEntries = 1, kSceneHeap = 2;

}  // namespace

int carSceneLoad(MenuKit& kit, std::uint32_t& step) {
  if (step == 0) {
    if (resourceLoad(kit, kSceneEntryA, kSceneFirstEntry, kSceneEntries, kSceneHeap) != 1) return 0;
    ++step;   // 0x22C430: the entry's texture sent (not logged)
    return 0;
  }
  if (step != 1) return 0;
  if (resourceLoad(kit, kSceneEntryB, kSceneSecondEntry, kSceneEntries, kSceneHeap) != 1) return 0;   // on 2 the game keeps the loader's address at 0x1E306C0 (a host value)
  step = 0;   // 0x25A950 and 0x220ED0: the scene's set-up (not logged)
  return 1;
}

}  // namespace kamata::ui::menu
