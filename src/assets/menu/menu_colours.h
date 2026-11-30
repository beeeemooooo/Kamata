#pragma once
// The menus' colour table (docs/formats/MENU_ART.md 3): the words `0x258048` returns by id, read from the archive entry the menus' loader keeps its address of in the word `0x334BBC`
// (the entry `MenuRelease::colourEntry`, from `colourOffset` to its end). A word is four bytes as the game reads them (byte 0 red, then green, blue, alpha with 0x80 opaque); the words are kept
// as the file holds them (`expandGameColour` makes them 0 to 255 when a pass draws).
#include <cstdint>
#include <span>
#include <vector>

#include "assets/r5_archive.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct MenuColours {
  std::vector<std::uint32_t> words;   // by the colour id the game's code passes

  // The word of colour `id`; 0 for an id past the table (the game would read past it).
  std::uint32_t at(std::uint32_t id) const { return id < words.size() ? words[id] : 0; }
};

// The table in the bytes of its entry. Fails, saying why, for an entry shorter than `colourOffset` plus one word or one whose table does not end on a whole word.
core::Outcome<MenuColours> readMenuColoursFrom(std::span<const std::uint8_t> entry, const MenuRelease& release);

// The table of the release's entry, read from the archive.
core::Outcome<MenuColours> readMenuColours(R5Archive& archive, const MenuRelease& release);

}  // namespace kamata::assets
