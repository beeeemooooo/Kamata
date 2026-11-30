#pragma once
// The menus' packed blocks, described, not decoded (docs/formats/MENU_ART.md 5): the layout and animation tables (entries 526, 763, 764), the 24 backdrops (681) and the 3D font (682). Each entry is an R5
// pack (a count, the sections' offsets, the sections); a layout block begins with a count and that many offsets the game's loader makes absolute (`0x250848`, `0x251680`). The description says what each
// section looks like (its size, whether it is a chain of picture uploads, whether it begins like a relocation table) and nothing about what it means: what the game's screens read from them is not decoded.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/r5_archive.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct MenuBlockSection {
  std::uint32_t bytes = 0;
  std::uint32_t relocationCount = 0;   // n when the section has the shape of `0x250848`'s block (a u16 n, a u16 of at most n, n offsets inside it that never fall), else 0: a shape test stricter than the game's, which checks nothing; meaningful for entry 526 only
  bool chain = false;                  // a chain of picture uploads (the same walker as the pictures use accepts it)
};

struct MenuBlockPack {
  std::uint32_t entry = 0;
  std::vector<MenuBlockSection> sections;
};

struct MenuBlocks {
  std::vector<MenuBlockPack> packs;   // 526, 763, 764, 681, 682 in this order
};

// Describes one entry's pack from its unpacked bytes. Fails, saying why, for bytes that are not a pack.
core::Outcome<MenuBlockPack> describeMenuPack(std::uint32_t entry, std::span<const std::uint8_t> bytes);

// The five entries of the release row, read from the archive.
core::Outcome<MenuBlocks> readMenuBlocks(R5Archive& archive, const MenuRelease& release);

}  // namespace kamata::assets
