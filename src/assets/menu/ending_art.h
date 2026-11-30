#pragma once
// What the ending reads of the user's game, once (K8, docs/status/k8/ending.md): the archive entry `EndingRelease::packEntry` unpacked a single time (its pictures are decoded later, one at a time, from `pack`),
// the picture table's sections, the pack's two textures and the card tables of the executable. Plain data from the user's disc.
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/menu/ending_cards.h"
#include "assets/menu/ending_pictures.h"
#include "assets/menu/ending_textures.h"
#include "core/outcome.h"

namespace kamata::assets {

struct EndingArt {
  std::vector<std::uint8_t> pack;   // entry 900, unpacked
  EndingPictureTable pictures;
  EndingTextures textures;
  EndingCardTables cards;
};

// Fails, saying which part, for an entry that does not read or a table that does not.
core::Outcome<EndingArt> readEndingArt(GameFiles& game, const ExecutableImage& image);

}  // namespace kamata::assets
