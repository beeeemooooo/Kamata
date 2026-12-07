// What the pause's states share (pause_game_parts.h): the items of the mode, the library's table of tracks.
#include "ui/menu/screens/pause_game/pause_game_parts.h"

namespace kamata::ui::menu::pause_game {

void readItems(Pause& p) {
  for (std::uint32_t k = 0; k < 5; ++k) {
    const std::uint32_t at = kItemTable + k * kItemStride;
    p.items[k] = Item{p.kit.exeHalf(at), static_cast<int>(static_cast<std::int16_t>(p.kit.exeHalf(at + 2))), at + 4, asInt(p.kit.exeWord(at + 0x14))};
  }
  if (p.is(RaceMode::TimeAttack)) {   // two more items: restart and exit
    p.lastItem = 3;
    p.spacing = 0x1E;
    p.items[3] = Item{4, 0xE6, kLabelRestart, 7};
    p.items[4] = Item{5, 0x104, kLabelExit, 4};
    p.items[1].y = 0xAA;
    p.items[2].y = 200;
  } else if (p.is(RaceMode::FreeRun)) {   // the last item becomes EXIT
    p.items[3].id = 5;
    p.items[3].label = kLabelExit;
    p.items[3].length = 4;
  }
}

// ---- The library's table of tracks (the executable's, 0x2A5E20 and its neighbours) ---------------------------------------------------------------------------------------------------------------------------------------
// Each is a helper the oracle logs as kind V, so the port makes the helper's call and answers from the table.
std::int32_t trackIndex(MenuKit& kit, Site site, std::int32_t id) {   // 0x2A5E20: the 1-based index of the entry with this id, or -1
  race::helper(kit, site, kHelperTrackIndex, {asWord(id)});
  for (std::int32_t i = 0; i < 0x14; ++i)
    if (asInt(kit.exeWord(kTrackTable + static_cast<std::uint32_t>(i) * kTrackStride)) == id) return i + 1;
  return -1;
}
std::int32_t trackId(MenuKit& kit, Site site, std::int32_t index) {   // 0x2A5E90: the id of the entry (1-based), or -1
  race::helper(kit, site, kHelperTrackId, {asWord(index)});
  return index > 0x14 ? -1 : asInt(kit.exeWord(kTrackTable + static_cast<std::uint32_t>(index - 1) * kTrackStride));
}
std::uint32_t trackText(MenuKit& kit, Site site, std::uint32_t helper, std::uint32_t base, std::int32_t id) {   // 0x2A5FB8 (the title) and 0x2A5F90 (the artist): the text of the entry with this id; 0 beyond the table
  race::helper(kit, site, helper, {asWord(id)});
  const std::int32_t index = trackIndex(kit, helper == kHelperTrackTitle ? 0x2A5FC8 : 0x2A5FA0, id);
  return index > 0x14 ? 0u : static_cast<std::uint32_t>(index) * kTrackStride + base;
}

int exeLength(MenuKit& kit, std::uint32_t address) {   // the length of a text of the executable (0x2D6844 on the buffer the game formatted it into)
  int n = 0;
  while (kit.exeByte(address + static_cast<std::uint32_t>(n)) != 0 && n < 0x100) ++n;
  return n;
}

}  // namespace kamata::ui::menu::pause_game
